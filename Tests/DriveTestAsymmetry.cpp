// One diode against two in series, the way the SD-1 and the OD-1 have it: is it there at the
// clipper, does it point the right way, and does it arrive at the output?
//
// Every signal goes through a fresh copy as x and as -x. Half their sum is the even part, half
// their difference the odd one. The same boards are also built with one diode each way, with
// the diodes turned round, and with a resistor of a teraohm at the middle of the string, which
// keeps the solver from making one device of the two. With --csv <file> the numbers are kept.
#include "DriveTestTools.h"

#include <algorithm>
#include <map>

using namespace drivetest;

namespace
{
constexpr double kVolt = 0.02585;                  // thermal voltage, for the calculation on paper
constexpr double kIs = 2.52e-9, kN = 1.752;        // 1S2473

struct Board
{
    std::string block, gain;                       // the registered one, and its gain control
    std::string text;                              // the same circuit, with $ for the diodes
    std::vector<std::string> knobs, pots;
    std::vector<double> defaults;
    double trim;
    std::string clipper;                           // output of the clipping stage
    std::vector<std::pair<std::string, std::string>> nodes; // name, what it is
    double legR, legC, feedback, over;             // of the clipping stage at full gain
    int back, forward;                             // diodes in series against a falling and a rising output
};

// What stands for $: the diodes between the inverting input d and the output e.
// The SD-1 is drawn with the single one from d to e, the OD-1 the other way.
struct Build { std::string name, diodes; int back, forward; };
std::vector<Build> builds (const Board& b)
{
    const Build up { "drawn", "D DA d e 1S2473;  D DB e d1 1S2473;  D DC d1 d 1S2473;", 1, 2 }, down { "drawn", "D DA d d1 1S2473;  D DB d1 e 1S2473;  D DC e d 1S2473;", 2, 1 };
    const Build& drawn = b.forward == 2 ? up : down; const Build& other = b.forward == 2 ? down : up;
    return { drawn, { "1:1", "D DA d e 1S2473;  D DB e d 1S2473;", 1, 1 }, { "turned round", other.diodes, other.back, other.forward },
             { "drawn, apart", drawn.diodes + "  R RX d1 0 1e12;", drawn.back, drawn.forward } };
}

const Board& maple()
{
    static const Board b { "drive.maple", "drive", R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a1 47n;  R R1 a1 a 10k;  R R2 a vb 470k;
QB Q1 va a b 2SC732;  R R3 b 0 10k;  C C2 b c 18n;  R R5 c vb 100k;
U IC1A c d e JRC4558 8 1;  C C3 d g 47n;  R R6 g vb 4.7k;  R R7 d f 33k;  P DRIVE f e e 1M B;  $
R R8 e h 10k;  C C5 h vb 18n;  U IC1B h i j JRC4558 8 1;  P TONE h w i 20k W;  C C9 w w1 27n;  R R11 w1 0 470;
R R17 i j 10k;  C C13 i j 10n;
C C8 j k 1u;  R R18 k l 4.7k;  P LEVEL vb m l 10k B;  C C10 m o 47n;  R R12 o vb 1M;  QL Q2 va o p 2SC732;
R R14 p 0 10k;  R R15 p q 1k;  C C11 q out 1u;  R R13 out 0 100k;  OUT out;
)", { "drive", "tone", "level" }, { "DRIVE", "TONE", "LEVEL" }, { 1.5, 5.0, 9.8 }, 0.0, "e",
        { { "c", "clipper in" }, { "e", "clipper out" }, { "j", "before C8 1u" }, { "k", "after C8 1u" }, { "m", "before C10 47n" }, { "o", "after C10 47n" }, { "q", "before C11 1u" }, { "out", "after C11 1u" } },
        4.7e3, 47.0e-9, 1.033e6, 0.0, 1, 2 };                                    // nothing across the diodes: see SoftClipDrives.cpp
    return b;
}

const Board& fern()
{
    static const Board b { "drive.fern", "drive", R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  R R1 in a1 1k;  C C1 a1 a 100n;  R R2 a vb 220k;
U IC1B a b b RC3403 7.5 0.1;  C C2 b c 47n;  R R3 c vb 10k;
U IC1A c d e RC3403 7.5 0.1;  C C3 d e 47p;  R R4 d f 33k;  P DRIVE f e e 1M A;  C C4 d g 47n;  R R5 g vb 4.7k;  $
R R7 e h 10k;  R R8 h1 vb 10k;  U IC1D h1 h i RC3403 7.5 0.1;  R R9 h i 10k;  C C6 h i 18n;
C C7 i j 1u;  R R10 j k 4.7k;  P LEVEL vb l k 10k B;  C C8 l m 100n;  R R11 m vb 470k;  U IC1C m n n RC3403 7.5 0.1;
R R12 n n1 470;  C C9 n1 out 1u;  R R13 out 0 100k;  OUT out;
)", { "drive", "level" }, { "DRIVE", "LEVEL" }, { 5.0, 9.4 }, 2.0, "e",
        { { "c", "clipper in" }, { "e", "clipper out" }, { "i", "before C7 1u" }, { "j", "after C7 1u" }, { "l", "before C8 100n" }, { "m", "after C8 100n" }, { "n1", "before C9 1u" }, { "out", "after C9 1u" } },
        4.7e3, 47.0e-9, 1.033e6, 47.0e-12, 2, 1 };
    return b;
}

// All builds of both boards.
const Registry& bench()
{
    static const Registry registry = []
    {
        Registry r;
        for (const Board* b : { &maple(), &fern() }) for (const auto& v : builds (*b))
        {
            std::string text = b->text;
            text.replace (text.find ('$'), 1, v.diodes);
            drive::Pedal p (b->block + " " + v.name, v.name, "", "");
            for (size_t i = 0; i < b->knobs.size(); ++i) p.knob (b->knobs[i], b->knobs[i], b->defaults[i], { b->pots[i] });
            p.trimDb (b->trim).oversampling (4).circuit (text).addTo (r);
        }
        return r;
    }();
    return registry;
}

struct Trace { std::vector<std::vector<double>> at; };  // by node, and the output of the block last, all in volts from rest

long long gaveUp = 0;                               // samples the solver found no answer for

// A copy that has not heard anything before.
Trace play (const EffectDef& def, const std::map<std::string, double>& set, const Samples& x, const std::vector<std::string>& nodes, double fs = kFs)
{
    const auto fx = def.create();
    for (size_t i = 0; i < def.info.params.size(); ++i) if (const auto it = set.find (def.info.params[i].id); it != set.end()) fx->setParameter ((int) i, (float) it->second);
    auto* p = dynamic_cast<drive::PedalEffect*> (fx.get());
    if (p != nullptr) p->observe (nodes);
    fx->prepare (fs, 1);
    fx->reset();
    Trace t;
    t.at.resize (nodes.size() + 1);
    std::vector<double> rest;
    for (const auto& n : nodes) rest.push_back (p->net().voltage (p->state(), n));
    for (float v : x)
    {
        float l = v, r = v;
        Block b; b.left = &l; b.right = &r; b.numSamples = 1;
        fx->process (b);
        for (size_t i = 0; i < nodes.size(); ++i) t.at[i].push_back (p->net().voltage (p->state(), nodes[i]) - rest[i]);
        t.at.back().push_back (l * kFullScaleVolts);
    }
    if (p != nullptr) gaveUp += p->solverStats().failures;
    return t;
}

struct Numbers { double odd = 0.0, even = 0.0, dc = 0.0, high = 0.0, low = 0.0, h1 = 0.0, h2 = 0.0, h3 = 0.0; std::vector<double> evenWave; };

double harmonic (const std::vector<double>& y, size_t from, size_t n, double cycles)
{
    Cx s = 0.0;
    for (size_t i = 0; i < n; ++i) s += y[from + i] * std::polar (1.0, -2.0 * kPi * cycles * (double) i / (double) n);
    return 2.0 * std::abs (s) / (double) n;
}

// `cycles` whole periods at the end.
Numbers compare (const std::vector<double>& plus, const std::vector<double>& minus, size_t n, double cycles)
{
    Numbers r;
    const size_t from = plus.size() - n;
    for (size_t i = from; i < plus.size(); ++i) r.dc += 0.5 * (plus[i] + minus[i]) / (double) n;
    for (size_t i = from; i < plus.size(); ++i)
    {
        const double even = 0.5 * (plus[i] + minus[i]), odd = 0.5 * (plus[i] - minus[i]);
        r.even += (even - r.dc) * (even - r.dc); r.odd += odd * odd;
        r.high = std::max (r.high, plus[i]); r.low = std::min (r.low, plus[i]);
        r.evenWave.push_back (even - r.dc);
    }
    r.even = std::sqrt (r.even / (double) n); r.odd = std::sqrt (r.odd / (double) n);
    r.h1 = harmonic (plus, from, n, cycles); r.h2 = harmonic (plus, from, n, 2.0 * cycles); r.h3 = harmonic (plus, from, n, 3.0 * cycles);
    return r;
}

Samples sine (double hz, double dbfs, double sign, double seconds = 1.7, double fs = kFs)
{
    Samples x ((size_t) (seconds * fs));
    const double a = sign * std::pow (10.0, dbfs / 20.0);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / fs));
    return x;
}

double likeness (const std::vector<double>& a, const std::vector<double>& b)
{
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t i = 0; i < a.size(); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
    return ab / std::sqrt (std::max (aa * bb, 1.0e-300));
}

FILE* csv = nullptr;
void note (const std::string& block, const std::string& build, double hz, double level, const std::string& where, const Numbers& n)
{
    if (csv != nullptr) std::fprintf (csv, "%s,%s,%.0f,%.0f,%.4f,%s,%.5f,%.5f,%.5f,%.4f,%.4f,%.2f,%.2f\n", block.c_str(), build.c_str(), hz, level, kFullScaleVolts * std::pow (10.0, level / 20.0),
                                      where.c_str(), n.odd, n.even, n.dc, n.high, n.low, db (n.h2 / n.h1), db (n.h3 / n.h1));
}

std::vector<Numbers> measure (const EffectDef& def, const std::map<std::string, double>& set, double hz, double level, const std::vector<std::string>& nodes, double fs = kFs)
{
    const size_t n = (size_t) (0.2 * fs);
    const Trace a = play (def, set, sine (hz, level, 1.0, 1.7, fs), nodes, fs), b = play (def, set, sine (hz, level, -1.0, 1.7, fs), nodes, fs);
    std::vector<Numbers> r;
    for (size_t i = 0; i < a.at.size(); ++i) r.push_back (compare (a.at[i], b.at[i], n, hz * 0.2));
    return r;
}

// The clipping stage on paper, without the solver: an ideal op-amp holds its inverting input at
// the signal u, so the gain leg's current has to go through the feedback: resistor, 47 pF where
// there are any, and diodes. Backward Euler at 9.6 MHz. `forward` and `back`: diodes in series each way.
Numbers onPaper (const Board& b, double volts, double hz, int back, int forward)
{
    const double rate = 9.6e6, dt = 1.0 / rate;
    const size_t period = (size_t) std::lround (rate / hz), steps = 12 * period;
    double onLeg = 0.0, w = 0.0;
    std::vector<double> out;
    for (size_t i = 0; i < steps; ++i)
    {
        const double u = volts * std::sin (2.0 * kPi * hz * (double) i / rate), current = (u - onLeg) / (b.legR + dt / b.legC);
        onLeg += current * dt / b.legC;
        const double was = w, vf = forward * kN * kVolt, vb = back * kN * kVolt;
        for (int k = 0; k < 60; ++k)
        {
            const double p = kIs * std::exp (std::min (w / vf, 60.0)), m = kIs * std::exp (std::min (-w / vb, 60.0));
            const double f = b.over * (w - was) / dt + w / b.feedback + p - m - current, slope = b.over / dt + 1.0 / b.feedback + p / vf + m / vb;
            const double move = std::clamp (f / slope, -0.05, 0.05);
            w -= move;
            if (std::abs (move) < 1.0e-10) break;
        }
        if (i >= steps - 4 * period && i % 20 == 0) out.push_back (u + w);
    }
    return compare (out, out, out.size(), 4.0);
}

void look (const Board& b)
{
    constexpr double kFine = 192000.0;                // nodes are read once per sample: fast enough that nothing folds
    std::map<std::string, double> usual;
    for (size_t i = 0; i < b.knobs.size(); ++i) usual[b.knobs[i]] = b.defaults[i];
    std::vector<std::string> nodes;
    for (const auto& n : b.nodes) nodes.push_back (n.first);
    const size_t clip = 1, output = nodes.size();
    const double tall = b.forward == 2 ? 1.0 : -1.0;  // the side of the two diodes, at the clipper
    const auto def = [&] (const std::string& build) -> const EffectDef& { return *bench().find (b.block + " " + build); };
    static const Registry own = [] { Registry r; registerDrive (r); return r; }();
    const EffectDef& real = *own.find (b.block);

    section (b.block + ": the copy used here is the block itself");
    {
        const Samples x = sine (220.0, -12.0, 1.0, 0.3);
        yes ("same bits", play (real, usual, x, {}).at.back() == play (def ("drawn"), usual, x, {}).at.back());
    }

    section (b.block + ": the clipping stage against a calculation on paper, full gain, 1 kHz");
    for (const auto& v : builds (b))
        for (double level : { -40.0, -24.0, -12.0 })
        {
            if (v.name == "drawn, apart") continue;
            auto set = usual; set[b.gain] = 10.0;
            const auto got = measure (def (v.name), set, 1000.0, level, nodes, kFine);
            const Numbers want = onPaper (b, got[0].h1, 1000.0, v.back, v.forward);
            char name[96]; std::snprintf (name, sizeof name, "%s at %.0f dBFS: ", v.name.c_str(), level);
            close (std::string (name) + "fundamental, dB", db (got[clip].h1), db (want.h1), 0.1);
            if (v.back != v.forward) close ("  second harmonic, dBc", db (got[clip].h2 / got[clip].h1), db (want.h2 / want.h1), 1.0);
            close ("  third, dBc", db (got[clip].h3 / got[clip].h1), db (want.h3 / want.h1), 0.3);
            close ("  mean, V", got[clip].dc, want.dc, 0.01);
        }

    section (b.block + ": even part over level, default settings");
    for (double hz : { 100.0, 1000.0, 4000.0 })
        for (double level : csv != nullptr ? std::vector<double> { -50.0, -40.0, -30.0, -24.0, -18.0, -12.0, -6.0, 0.0 } : std::vector<double> { -40.0, -18.0, -12.0 })
        {
            std::map<std::string, std::vector<Numbers>> r;
            for (const auto& v : builds (b)) r[v.name] = measure (def (v.name), usual, hz, level, nodes);
            for (const auto& [name, rows] : r) for (size_t i = 0; i < rows.size(); ++i) note (b.block, name == "drawn, apart" ? "drawn and apart" : name, hz, level, i < nodes.size() ? b.nodes[i].second : "output", rows[i]);
            const auto &drawn = r["drawn"], &even = r["1:1"], &turned = r["turned round"], &apart = r["drawn, apart"];
            const auto ratio = [] (const Numbers& n) { return db (n.h2 / n.h1); };
            char name[96]; std::snprintf (name, sizeof name, "%.0f Hz at %.0f dBFS: ", hz, level);
            close (std::string (name) + "joined or apart, output in dB", db (drawn[output].odd) - db (apart[output].odd), 0.0, 0.001);
            close ("  second harmonic, joined or apart", ratio (drawn[output]) - ratio (apart[output]), 0.0, 0.01);
            if (level < -40.0 || level > -12.0) continue;    // too weak to clip, or buffers and rails have their say
            within ("  even part against 1:1, dB", db (drawn[output].even / even[output].even), 20.0, 400.0);
            within ("  turned round, the even part is", likeness (drawn[output].evenWave, turned[output].evenWave), -1.0, -0.99);
            within ("  at the clipper", likeness (drawn[clip].evenWave, turned[clip].evenWave), -1.0, -0.99);
            yes ("  the side of the two diodes is the taller one", tall * drawn[clip].dc > 0.0 && tall * turned[clip].dc < 0.0);
        }

    section (b.block + ": nothing is lost between the clipper and the output, 1 kHz");
    {
        // Behind the clipper everything is linear: what it does to 1 and 2 kHz follows from tones too weak to clip.
        const auto quietOne = measure (def ("drawn"), usual, 1000.0, -100.0, nodes, kFine), quietTwo = measure (def ("drawn"), usual, 2000.0, -100.0, nodes, kFine);
        const double tilt = db (quietTwo[output].h1 / quietTwo[clip].h1) - db (quietOne[output].h1 / quietOne[clip].h1);
        for (double level : { -40.0, -30.0, -18.0, -12.0 })
        {
            const auto loud = measure (def ("drawn"), usual, 1000.0, level, nodes, kFine);
            close ("second harmonic at the output at " + std::to_string ((int) level) + " dBFS, dBc", db (loud[output].h2 / loud[output].h1), db (loud[clip].h2 / loud[clip].h1) + tilt, 0.1);
            within ("  half-waves at the clipper, taller over lower", tall > 0.0 ? loud[clip].high / -loud[clip].low : -loud[clip].low / loud[clip].high, 1.2, 3.0);
        }
    }

    section (b.block + ": where each half begins to clip, 1 kHz");
    for (const auto& v : builds (b))
    {
        if (v.name == "drawn, apart") continue;
        double up = 0.0, down = 0.0, first = 0.0;
        for (double level = -70.0; level <= -6.0 && (up == 0.0 || down == 0.0); level += 1.0)
        {
            const auto t = play (def (v.name), usual, sine (1000.0, level, 1.0, 0.4), { b.clipper });
            double high = 0.0, low = 0.0;
            for (size_t i = t.at[0].size() - 4800; i < t.at[0].size(); ++i) { high = std::max (high, t.at[0][i]); low = std::max (low, -t.at[0][i]); }
            const double volts = std::pow (10.0, level / 20.0);
            if (first == 0.0) first = 0.5 * (high + low) / volts;
            if (up == 0.0 && db (high / volts / first) < -1.0) up = level;
            if (down == 0.0 && db (low / volts / first) < -1.0) down = level;
        }
        std::printf ("      %-13s 1 dB less at %.0f dBFS upwards, %.0f dBFS downwards\n", v.name.c_str(), up, down);
        if (csv != nullptr) std::fprintf (csv, "%s,%s,1000,,,1 dB less from (dBFS): up %.0f / down %.0f,,,,,,,\n", b.block.c_str(), v.name.c_str(), up, down);
        if (v.back == v.forward) close ("  both sides alike, dB", up - down, 0.0, 1.0);
        else within ("  the two diodes need more, dB", v.forward == 2 ? up - down : down - up, 4.0, 10.0);
    }

    section (b.block + ": a single push up or down, 0.5 ms");
    {
        Samples push (4800), pull (4800);
        for (size_t i = 0; i < 24; ++i) { push[480 + i] = 0.05f; pull[480 + i] = -0.05f; }
        const auto a = play (def ("drawn"), usual, push, { b.clipper }).at[0], c = play (def ("drawn"), usual, pull, { b.clipper }).at[0];
        const double up = *std::max_element (a.begin(), a.end()), down = -*std::min_element (c.begin(), c.end());
        within ("taller over lower at the clipper", tall > 0.0 ? up / down : down / up, 1.3, 2.2);
    }

    section (b.block + ": other rates and block sizes");
    for (double fs : { 44100.0, 96000.0 })
    {
        const auto here = measure (real, usual, 1000.0, -18.0, {}, fs), there = measure (real, usual, 1000.0, -18.0, {});
        close ("second harmonic at " + std::to_string ((int) fs) + " Hz against 48000, dB", db (here[0].h2 / here[0].h1) - db (there[0].h2 / there[0].h1), 0.0, 0.2);
    }
    {
        const Samples x = sine (1000.0, -18.0, 1.0, 0.2);
        const auto want = play (real, usual, x, {}).at.back();
        for (size_t size : { (size_t) 64, (size_t) 128, (size_t) 256 })
        {
            const auto fx = real.create(); fx->prepare (kFs, (int) size); fx->reset();
            Samples l = x, r = x; bool same = true;
            for (size_t i = 0; i < l.size(); i += size) { Block k; k.left = l.data() + i; k.right = r.data() + i; k.numSamples = (int) std::min (size, l.size() - i); fx->process (k); }
            for (size_t i = 0; i < l.size(); ++i) same = same && std::abs (l[i] * kFullScaleVolts - want[i]) < 1.0e-6;
            yes ("blocks of " + std::to_string (size), same);
        }
    }
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 2 && std::string (argv[1]) == "--csv") csv = std::fopen (argv[2], "w");
    if (csv != nullptr) std::fprintf (csv, "block,diodes,hz,input dBFS peak,input V peak,where,odd part V rms,even part V rms,mean V,highest V,lowest V,H2/H1 dB,H3/H1 dB\n");
    look (maple());
    look (fern());

    section ("drive.moss, the TS808: one diode each way, no even part until its op-amp runs out of supply");
    {
        const EffectDef& moss = *[] { static const Registry r = [] { Registry x; registerDrive (x); return x; }(); return r.find ("drive.moss"); }();
        for (double hz : { 100.0, 1000.0, 4000.0 }) for (double level : { -50.0, -40.0, -30.0, -24.0, -18.0, -12.0, -6.0, 0.0 })
        {
            const auto n = measure (moss, { { "drive", 5.0 }, { "tone", 5.0 }, { "level", 9.5 } }, hz, level, {});
            note ("drive.moss", "1:1", hz, level, "output", n[0]);
            char name[96]; std::snprintf (name, sizeof name, "%.0f Hz at %.0f dBFS: even part against odd, dB", hz, level);
            if (level <= -6.0) within (name, db (n[0].even / n[0].odd), -400.0, -60.0);
        }
    }
    if (csv != nullptr) std::fclose (csv);
    section ("The solver");
    yes ("found an answer for every sample", gaveUp == 0);
    return finish();
}
