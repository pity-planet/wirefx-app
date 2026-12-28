// The later relatives of the RAT, the Tube Screamer and the BOSS drives: are they solved the way
// their values say, and how far is each from the block it descends from?
//
// Answers that do not come from the solver: transfer functions by hand, diode laws, the ranges
// published for the OD-3 and the DS-1W. With --csv <file> every block gets a row of numbers.
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"
#include "DriveTestFormulas.h"

using namespace drivetest;

namespace
{
// The relatives of the RAT have engines of their own since test14: DriveTestRats.cpp.
const std::vector<std::string> kNew { "drive.tansy", "drive.hazel", "drive.yarrow", "drive.rowan", "drive.agate" };

// --- by hand -----------------------------------------------------------------------
Cx rat (const Knobs& k, double diodes, double onLeg, double onGate)
{
    const Cx shunt = par (1.0e6, 1.0e3 + cap (1.0e-9)), in = shunt / (shunt + cap (22.0e-9)) * cap (1.0e-9) / (1.0e3 + cap (1.0e-9));
    const Cx gain = plusStage (par (cap (100.0e-12), pot (100.0e3, audio (k[0]))), par (47.0 + cap (2.2e-6 + onLeg), 560.0 + cap (4.7e-6)), open (3.0e5, 1.0e6));
    const Cx leak = onGate > 0.0 ? par (Cx (1.0e6), cap (onGate)) : Cx (1.0e6), gate = leak + cap (22.0e-9), filter = par (cap (3.3e-9), gate), path = pot (100.0e3, audio (k[1])) + 1.5e3;
    const Cx clip = par (diodes, path + filter), mid = clip / (clip + 1.0e3 + cap (4.7e-6)) * filter / (filter + path) * leak / gate;
    const double low = pot (100.0e3, audio (k[2])), high = pot (100.0e3, 1.0 - audio (k[2]));
    Cx follower; jfetFollower (6.0e-3, -2.9, 10.0e3, low + high + cap (1.0e-6), follower);
    return in * gain * mid * follower * low / (low + high + cap (1.0e-6));
}


// Tone stage of the Tube Screamer: the wiper's shunt sits between the op-amp's inputs.
// An emitter follower: what it leaves of the signal into a load, and what its base takes.
Cx follower (Cx load, double beta, Cx& base) { const double r = kVt / (3.8 / 10.0e3); const Cx z = par (Cx (10.0e3), load); base = (beta + 1.0) * (r + z); return z / (z + r); }

Cx screamer (const Knobs& k, double leg, double diodes)
{
    Cx base, next2;
    const Cx one = follower (10.0e3 + cap (1.0e-6), 500.0, base), two = follower (100.0e3 + 470.0, 500.0, next2);
    const Cx a = open (1.0e5, 3.0e6), bias = par (Cx (510.0e3), base), in = bias / (bias + 1.0e3 + cap (20.0e-9)) * one * 10.0e3 / (10.0e3 + cap (1.0e-6));
    const Cx clip = plusStage (par (cap (51.0e-12), 51.0e3 + pot (500.0e3, audio (k[0])), diodes), 4.7e3 + cap (leg), a);
    const double x = k[1] < 0.5 ? 0.5 * audio (2.0 * k[1]) : 1.0 - 0.5 * audio (2.0 * (1.0 - k[1])), plus = pot (20.0e3, x), minus = pot (20.0e3, 1.0 - x);
    const Cx shunt = 220.0 + cap (220.0e-9), ground = par (cap (220.0e-9), Cx (10.0e3));
    const double both = plus * minus / (plus + minus);
    const Cx taken = 1.0 / (shunt + both), fromPlus = taken * both / plus, fromMinus = taken * both / minus;
    const Cx tone = 1.0 / (1.0 + 1.0e3 * (1.0 / ground + fromPlus)) * (1.0 + 1.0e3 * fromMinus);
    const Cx grid = par (Cx (510.0e3), next2), next = grid + cap (100.0e-9), foot = par (Cx (pot (100.0e3, k[2])), next), top = 1.0e3 + cap (1.0e-6) + pot (100.0e3, 1.0 - k[2]); // Level: 100 k, straight
    return in * clip * tone * foot / (foot + top) * grid / next * two * 100.0e3 / (100.47e3 + cap (10.0e-6));
}
Cx tansy (const Knobs& k) { return screamer (k, 47.0e-9, silicon() / 2.0); }

double level (const Samples& x) { double s = 0.0; for (float v : x) s += (double) v * v; return 10.0 * std::log10 (s / (double) x.size() + 1.0e-30); }

// Highest and lowest voltage of a node from its rest while a sine plays.
std::pair<double, double> swing (Subject& s, const std::string& node, double volts, double hz)
{
    auto& p = s.pedal();
    p.observe ({ node }); p.prepare (kFs, 1); p.reset();
    const double rest = p.net().voltage (p.state(), node);
    double high = 0.0, low = 0.0;
    for (int i = 0; i < 24000; ++i)
    {
        float l = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * i / kFs)), r = l;
        Block b; b.left = &l; b.right = &r; b.numSamples = 1; s.fx().process (b);
        if (i < 14400) continue;
        const double v = p.net().voltage (p.state(), node) - rest;
        high = std::max (high, v); low = std::min (low, v);
    }
    return { high, low };
}

struct Tone { double h[6]; double high, low; };
Tone sine (Subject& s, double dbfs, double hz = 1000.0)
{
    Samples x (36000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10.0, dbfs / 20.0) * std::sin (2.0 * kPi * hz * (double) i / kFs));
    s.reset(); const Samples y = s.run (x);
    Tone t {}; const size_t n = 9600;
    for (int k = 1; k < 6; ++k) t.h[k] = std::abs (line (y, k * hz, n));
    for (size_t i = y.size() - n; i < y.size(); ++i) { t.high = std::max (t.high, (double) y[i]); t.low = std::min (t.low, (double) y[i]); }
    return t;
}

// A phrase at three strengths, in third octaves, each strength brought to the same loudness:
// what is left is tone and distortion, not level.
std::vector<double> portrait (Subject& s)
{
    std::vector<double> all;
    for (double dbfs : { -30.0, -18.0, -8.0 })
    {
        Samples x (1u << 16);
        const double notes[] { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 };
        for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; const double t = (double) i / kFs, u = std::fmod (t, 0.45); for (double f : notes) v += std::exp (-3.0 * u) * (std::sin (2.0 * kPi * f * t) + 0.4 * std::sin (4.0 * kPi * f * t)) / 6.0; x[i] = (float) (1.6 * std::pow (10.0, dbfs / 20.0) * v); }
        s.reset(); const Samples y = s.run (x);
        std::vector<Cx> a (x.size());
        for (size_t i = 0; i < a.size(); ++i) a[i] = y[i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) a.size()));
        transform (a);
        std::vector<double> band; double mean = 0.0;
        for (double f = 80.0; f < 9000.0; f *= std::pow (2.0, 1.0 / 3.0))
        {
            double e = 0.0;
            for (size_t b = (size_t) (f / 1.1225 * (double) a.size() / kFs); (double) b * kFs / (double) a.size() < f * 1.1225; ++b) e += std::norm (a[b]);
            band.push_back (10.0 * std::log10 (e + 1.0e-20)); mean += band.back();
        }
        for (double v : band) all.push_back (v - mean / (double) band.size());
    }
    return all;
}
double between (const std::vector<double>& a, const std::vector<double>& b) { double s = 0.0; for (size_t i = 0; i < a.size(); ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return std::sqrt (s / (double) a.size()); }

// 1 dB less than in proportion, peak dBFS at the input: for the upper and the lower half.
std::pair<double, double> threshold (Subject& s)
{
    double up = 99.0, down = 99.0, high = 0.0, low = 0.0;
    for (double x = -76.0; x <= 0.0 && (up > 90.0 || down > 90.0); x += 2.0)
    {
        const Tone t = sine (s, x); const double in = std::pow (10.0, x / 20.0);
        if (high == 0.0) { high = t.high / in; low = -t.low / in; }
        if (up > 90.0 && db (t.high / in / high) < -1.0) up = x;
        if (down > 90.0 && db (-t.low / in / low) < -1.0) down = x;
    }
    return { up, down };
}

// The output stages of a TS808 and a TS9 into different loads, alone.
double outputStage (const char* series, const char* shunt, const char* load, double hz)
{
    Registry r;
    drive::Pedal ("t", "t", "", "").oversampling (4).circuit (std::string ("V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C0 in u 1u;  R R1 u vb 510k;  QL Q2 va u v 2SC1815BL;  R R2 v 0 10k;  R R3 v v1 ") + series + ";  C C1 v1 out 10u;  R R4 out 0 " + shunt + ";  R RL out 0 " + load + ";  C CL out 0 1n;  OUT out;").addTo (r);
    const auto fx = r.find ("t")->create(); fx->prepare (kFs, 128);
    Samples x (24000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (1.0e-3 * std::sin (2.0 * kPi * hz * (double) i / kFs));
    Samples l = x, rr = x;
    for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = l.data() + i; b.right = rr.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx->process (b); }
    return db (std::abs (line (l, hz, 9600) / line (x, hz, 9600)));
}
} // namespace

int main (int argc, char** argv)
{
    size_t first = Subject::all().size(), last = 0;
    for (size_t i = 0; i < Subject::all().size(); ++i) if (std::find (kNew.begin(), kNew.end(), Subject::all()[i]->info.id) != kNew.end()) { first = std::min (first, i); last = std::max (last, i + 1); }
    yes ("the new blocks stand together in the list", last - first == kNew.size());

    section ("Hand-made transfer functions, 15 frequencies and settings each");
    checkTheory ({ { "drive.tansy", tansy, { "drive", "tone", "level" } } });
    {
        Subject t ("drive.tansy");
        const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 };
        for (const auto& [mode, leg, diodes] : { std::tuple { 1, 227.0e-9, silicon (2.0) / 2.0 }, std::tuple { 2, 1.047e-6, 220.0e3 }, std::tuple { 3, 1.847e-6, 1.0e12 } })
        {
            t.set ("mode", mode); t.set ("drive", 5.0); t.set ("tone", 3.0); t.set ("level", 9.0);
            const auto g = gains (t, hz); double worst = 0.0;
            for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); worst = std::max (worst, std::abs (db (std::abs (g[i])) - db (std::abs (screamer ({ 0.5, 0.3, 0.9 }, leg, diodes))))); }
            within ("drive.tansy, mode " + t.info().params[3].choices[(size_t) mode] + ": largest error, dB", worst, 0.0, 0.3);
        }
    }

    section ("drive.hazel against what has been published about the OD-3");
    {
        Subject s ("drive.hazel");
        auto& p = s.pedal();
        const auto stage = [&] (double drive, const std::string& a, const std::string& b, double hz)
        {
            s.set ("drive", drive); p.observe ({ a, b }); p.prepare (kFs, 1); p.reset();
            Samples x (24000), y (24000), z (24000);
            for (size_t i = 0; i < x.size(); ++i)
            {
                x[i] = (float) (2.0e-5 * std::sin (2.0 * kPi * hz * (double) i / kFs)); float l = x[i], r = l;
                Block k; k.left = &l; k.right = &r; k.numSamples = 1; s.fx().process (k);
                y[i] = (float) (p.net().voltage (p.state(), a) - 2.0); z[i] = (float) (p.net().voltage (p.state(), b) - 2.0);
            }
            return db (std::abs (line (z, hz, 9600) / line (y, hz, 9600)));
        };
        within ("first stage at least Drive, published 16 dB at 1 kHz", stage (0.0, "g", "l", 1000.0), 15.0, 17.0);
        within ("  at full Drive, published 43 dB", stage (10.0, "g", "l", 1000.0), 40.5, 45.0);
        for (double hz : { 60.0, 500.0, 5000.0 })
        {
            // A bridged T into the gate resistors, node by node.
            jw = Cx (0.0, 2.0 * kPi * hz);
            const Cx over = 1.0 / cap (10.0e-9), y = 1.0e-4, down = 1.0 / (3.3e3 + cap (56.0e-9)), end = 1.0 / 110.0e3 + 2.0 / silicon();
            const Cx middle = 2.0 * y + down, out = (over + y * y / middle) / (over + y + end - y * y / middle);
            close ("notch at " + std::to_string ((int) hz) + " Hz, dB", stage (0.0, "e", "g", hz), db (std::abs (out)), 0.1);
        }
        // Rest of the discrete op-amp: its output follows the gate, half the reference.
        s.reset(); close ("output of the first stage at rest, V", p.net().voltage (p.state(), "l"), 2.175, 0.35);
    }

    section ("drive.yarrow: Color goes from one clipper to the other, and in the middle they add up");
    {
        Subject s ("drive.yarrow");
        const auto at = [&] (double color) { s.set ("color", color); return gains (s, { 100.0, 400.0, 1000.0, 4000.0 }); };
        const auto soft = at (0.0), both = at (5.0), hard = at (10.0);
        double worst = 0.0; for (size_t i = 0; i < 4; ++i) worst = std::max (worst, std::abs (db (std::abs (both[i])) - db (std::abs (0.5 * (soft[i] + hard[i])))));
        within ("the middle is half of each, in phase, dB", worst, 0.0, 0.3);
        for (size_t i = 0; i < 4; ++i) within ("  angle between the two sides, degrees", std::abs (std::arg (hard[i] / soft[i])) * 180.0 / kPi, 0.0, 90.0);
        s.set ("color", 0.0); const Tone a = sine (s, -24.0); s.set ("color", 10.0); const Tone b = sine (s, -24.0);
        within ("even harmonics on the soft side, dBc", db (a.h[2] / a.h[1]), -45.0, -15.0); within ("  next to none on the hard side", db (b.h[2] / b.h[1]), -200.0, -50.0);
        within ("  whose third is stronger, dB", db (b.h[3] / b.h[1]) - db (a.h[3] / a.h[1]), 1.0, 15.0);
    }

    section ("drive.tansy: the four modes in the order the measurements of a TS9DX give");
    {
        Subject s ("drive.tansy"); s.defaults();
        std::vector<double> loud, onset;
        for (int m = 0; m < 4; ++m) { s.set ("mode", m); s.set ("drive", 10.0); loud.push_back (db (sine (s, -24.0, 400.0).h[1])); s.set ("drive", 5.0); onset.push_back (threshold (s).first); }
        yes ("each mode is louder than the one before", loud[0] < loud[1] && loud[1] < loud[2] && loud[2] < loud[3]);
        within ("+ against TS9, dB", loud[1] - loud[0], 3.0, 9.0); within ("Turbo against TS9, dB", loud[3] - loud[0], 9.0, 22.0);
        yes ("each begins to clip later than the one before", onset[0] < onset[1] && onset[1] < onset[2] && onset[2] < onset[3]);
    }

    section ("Two modes each");
    {
        Subject d ("drive.rowan"), m ("drive.maple");
        const auto far = [] (Subject& s) { std::vector<double> r; for (const auto& g : gains (s, { 100.0, 400.0, 1000.0, 4000.0 })) r.push_back (db (std::abs (g))); return r; };
        d.set ("mode", 0.0); const auto standard = far (d); const auto old = far (m); d.set ("mode", 1.0); const auto custom = far (d);
        double worst = 0.0; for (size_t i = 0; i < 4; ++i) worst = std::max (worst, std::abs ((standard[i] - standard[2]) - (old[i] - old[2])));
        within ("drive.rowan: Standard has the response of the SD-1, dB", worst, 0.0, 1.0);
        within ("  Custom adds gain at 1 kHz, dB", custom[2] - standard[2], 1.0, 8.0); within ("  and more of it at 400 Hz", (custom[1] - standard[1]) - (custom[3] - standard[3]), 1.0, 8.0);
        Subject a ("drive.agate");
        const auto loud = [&] (double mode) { a.set ("mode", mode); a.set ("tone", 5.0); a.reset(); return level (a.run (strum (196.0, 0.3, 1.0))); };
        const double plain = loud (0.0); within ("drive.agate: Custom is louder, published 6 dB", loud (1.0) - plain, 4.5, 9.0);
        a.set ("mode", 0.0); const auto dip = far (a); a.set ("mode", 1.0); const auto filled = far (a);
        within ("  its mids come forward, dB at 400 Hz against 4 kHz", (filled[1] - filled[3]) - (dip[1] - dip[3]), 1.0, 12.0);
    }

    section ("A TS9 is a TS808 with another output stage: into a load with 1 nF of cable, dB");
    for (const auto& [load, hz, most] : { std::tuple { "1000k", 1000.0, 0.1 }, std::tuple { "1000k", 10000.0, 0.1 }, std::tuple { "10k", 1000.0, 0.5 } })
        within (std::string ("  TS9 against TS808 into ") + load + " at " + std::to_string ((int) hz) + " Hz", outputStage ("470", "100k", load, hz) - outputStage ("100", "10k", load, hz), -most, most);

    section ("Not the same block twice: third octaves of a phrase at three strengths, loudness taken out");
    std::map<std::string, std::vector<double>> pictures;
    for (const auto& def : Subject::all()) if (argc > 2 || std::find (kNew.begin(), kNew.end(), def->info.id) != kNew.end() || def->info.id == "drive.flint" || def->info.id == "drive.moss" || def->info.id == "drive.maple" || def->info.id == "drive.slate" || def->info.id == "drive.cedar") { Subject s (def->info.id); s.defaults(); pictures[def->info.id] = portrait (s); }
    std::map<std::string, std::pair<std::string, double>> nearest;
    for (const auto& id : kNew)
    {
        nearest[id] = { "", 1.0e9 };
        for (const auto& [other, picture] : pictures) if (other != id) if (const double d = between (pictures[id], picture); d < nearest[id].second) nearest[id] = { other, d };
        std::printf ("      %-14s nearest %-16s %.2f dB\n", id.c_str(), nearest[id].first.c_str(), nearest[id].second);
        // The TS9 is meant to be near the TS808. Germanium against silicon is a matter of level and onset, below.
        if (id != "drive.tansy") within (id + ": distance, dB", nearest[id].second, 0.5, 100.0);
    }

    checkContract (first, last);

    if (argc > 2 && std::string (argv[1]) == "--csv")
    {
        FILE* out = std::fopen (argv[2], "w");
        std::fprintf (out, "id,setting,gain 100 Hz dB,gain 1 kHz dB,gain 5 kHz dB,most gain 1 kHz dB,clips from up dBFS,clips from down dBFS,H2 -40,H3 -40,H5 -40,H2 -24,H3 -24,H5 -24,H2 -12,H3 -12,H5 -12,peak + -12,peak - -12,level against bypass dB,nearest,distance dB\n");
        const auto row = [&] (const std::string& id, const std::string& setting, const std::vector<std::pair<std::string, double>>& set, const std::string& gain)
        {
            Subject s (id); s.defaults(); for (const auto& [k, v] : set) s.set (k, v);
            const auto g = gains (s, { 100.0, 1000.0, 5000.0 });
            std::fprintf (out, "%s,%s,%.1f,%.1f,%.1f,", id.c_str(), setting.c_str(), db (std::abs (g[0])), db (std::abs (g[1])), db (std::abs (g[2])));
            const double usual = s.info().params[(size_t) s.index (gain)].def;
            s.set (gain, 10.0); std::fprintf (out, "%.1f,", db (std::abs (gains (s, { 1000.0 })[0]))); s.set (gain, usual);
            const auto [up, down] = threshold (s); std::fprintf (out, "%.0f,%.0f,", up, down);
            for (double x : { -40.0, -24.0, -12.0 }) { const Tone t = sine (s, x); std::fprintf (out, "%.1f,%.1f,%.1f,", db (t.h[2] / t.h[1]), db (t.h[3] / t.h[1]), db (t.h[5] / t.h[1])); if (x == -12.0) std::fprintf (out, "%.3f,%.3f,", t.high, t.low); }
            const Samples phrase = strum (110.0, 0.35, 1.5); s.reset(); std::fprintf (out, "%.1f,", level (s.run (phrase)) - level (phrase));
            const auto picture = portrait (s); std::string near; double d = 1.0e9;
            for (const auto& [other, p] : pictures) if (other != id) if (const double e = between (picture, p); e < d) { d = e; near = other; }
            std::fprintf (out, "%s,%.2f\n", near.c_str(), d);
        };
        row ("drive.flint", "default", {}, "distortion"); row ("drive.chert", "default", {}, "distortion"); row ("drive.loess", "default", {}, "distortion");
        for (int c = 0; c < 2; ++c) for (int f = 0; f < 2; ++f) row ("drive.gabbro", std::string (c ? "MOSFET" : "Silicon") + (f ? " + Fat" : ""), { { "clipping", c }, { "fat", f } }, "distortion");
        row ("drive.moss", "default", {}, "drive");
        for (int m = 0; m < 4; ++m) row ("drive.tansy", std::vector<std::string> { "TS9", "+", "Hot", "Turbo" }[(size_t) m], { { "mode", m } }, "drive");
        row ("drive.maple", "default", {}, "drive"); row ("drive.fern", "default", {}, "drive"); row ("drive.hazel", "default", {}, "drive");
        for (double c : { 0.0, 5.0, 10.0 }) row ("drive.yarrow", "Color " + std::to_string ((int) c), { { "color", c } }, "drive");
        for (int m = 0; m < 2; ++m) row ("drive.rowan", m ? "Custom" : "Standard", { { "mode", m } }, "drive");
        row ("drive.slate", "default", {}, "dist"); for (int m = 0; m < 2; ++m) row ("drive.agate", m ? "Custom" : "Standard", { { "mode", m } }, "dist");
        row ("drive.granite", "default", {}, "dist");
        std::fclose (out);
    }
    return checkFolding (first, last);
}
