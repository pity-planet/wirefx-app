// The drives added after the audit: BB-1X, OD-1X, DS-1X, HM-2W, MT-2W, OD-200, RAT 2, Bass Soul Food, and the
// other channel of the OD-2. Where values are published the answer is worked out by hand; where only words are, the
// test holds the block to the words.
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"
#include "DriveTestFormulas.h"
#include "../Source/dsp/effects/drive/Listening.h"
#include "../Source/dsp/effects/drive/PumiceDistortion.h"

using namespace drivetest;

namespace
{
const std::vector<std::string> kNew { "drive.estuary", "drive.saxifrage", "drive.porphyry", "drive.arboretum", "drive.moraine", "drive.ravine", "drive.pumice", "drive.copal" };
const std::vector<double> kHz { 60, 100, 200, 400, 700, 1000, 2000, 4000, 7000 };

double loud (const Samples& x) { double s = 0.0; for (float v : x) s += (double) v * v; return 10.0 * std::log10 (s / (double) x.size() + 1.0e-30); }
std::vector<double> response (Subject& s, const std::vector<double>& hz = kHz) { std::vector<double> r; for (const auto& g : gains (s, hz)) r.push_back (db (std::abs (g))); return r; }
double farthest (const std::vector<double>& a, const std::vector<double>& b, double offset = 0.0) { double w = 0.0; for (size_t i = 0; i < a.size(); ++i) w = std::max (w, std::abs (a[i] - b[i] - offset)); return w; }
struct Tone { double gain, h2, h3, thd; };
Tone sine (Subject& s, double dbfs, double hz = 220.0)
{
    Samples x (36000); const double a = std::pow (10.0, dbfs / 20.0);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / kFs));
    s.reset(); const Samples y = s.run (x); double h[8] {}, sum = 0.0;
    for (int k = 1; k < 8; ++k) h[k] = std::abs (line (y, k * hz, 9600));
    for (int k = 2; k < 8; ++k) sum += h[k] * h[k];
    return { db (h[1] / a), db (h[2] / h[1]), db (h[3] / h[1]), 100.0 * std::sqrt (sum) / h[1] };
}
// What comes out of a chord and belongs to none of its notes, against what does, in dB.
double mud (Subject& s, const std::vector<double>& notes, double dbfs)
{
    constexpr size_t n = 65536; Samples x (n + 48000);
    for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; for (double f : notes) for (int h = 1; h < 8; ++h) v += std::sin (2.0 * kPi * f * h * (double) i / kFs + 0.7 * h) / h / (double) notes.size(); x[i] = (float) (0.7 * std::pow (10.0, dbfs / 20.0) * v); }
    s.reset(); const Samples y = s.run (x); std::vector<Cx> a (n);
    for (size_t i = 0; i < n; ++i) { const double t = 2.0 * kPi * (double) i / (double) n; a[i] = y[y.size() - n + i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t)); }
    transform (a); double own = 0.0, other = 0.0; const double bin = kFs / (double) n;
    for (size_t b = 28; (double) b * bin < 6000.0; ++b) { bool mine = false; for (double f : notes) { const double k = std::round ((double) b * bin / f); mine = mine || (k >= 1.0 && std::abs ((double) b * bin - k * f) < 5.0 * bin); } (mine ? own : other) += std::norm (a[b]); }
    return 10.0 * std::log10 (other / own);
}
const std::vector<std::vector<double>> kChords { { 82.03125, 123.046875 }, { 196.2890625, 246.09375 }, { 222.65625, 278.3203125, 334.9609375 } }; // whole numbers of periods
double muddiest (Subject& s, double dbfs) { double sum = 0.0; for (const auto& c : kChords) sum += mud (s, c, dbfs); return sum / (double) kChords.size(); }

// The second RAT for small signals, node by node.
Cx second (const Knobs& k)
{
    const Cx shunt = par (1.0e6, 1.0e3 + cap (1.0e-9)), in = shunt / (shunt + cap (22.0e-9)) * cap (1.0e-9) / (1.0e3 + cap (1.0e-9));
    const Cx gain = plusStage (par (cap (100.0e-12), pot (100.0e3, audio (k[0]))), par (47.0 + cap (2.2e-6), 560.0 + cap (4.7e-6)), open (4.0e5, 0.6e6));
    const Cx gate = 1.0e6 + cap (22.0e-9), filter = par (cap (3.3e-9), gate), path = pot (100.0e3, audio (k[1])) + 1.5e3;
    const Cx clip = par (silicon() / 2.0, path + filter), mid = clip / (clip + 1.0e3 + cap (4.7e-6)) * filter / (filter + path) * 1.0e6 / gate;
    const double low = pot (100.0e3, audio (k[2])), high = pot (100.0e3, 1.0 - audio (k[2]));
    Cx follower; jfetFollower (6.0e-3, -2.9, 10.0e3, low + high + cap (1.0e-6), follower);
    return in * gain * mid * follower * low / (low + high + cap (1.0e-6));
}

// Notes and chords of plucked strings for the ear.
drive::Listening heard (const std::vector<double>& notes, double seconds, double& chord, double& stroke)
{
    drive::Listening e; e.prepare (kFs); chord = stroke = 0.0; int n = 0;
    for (int i = 0; i < (int) (seconds * kFs); ++i)
    {
        const double t = i / kFs; double x = 0.0;
        for (double f : notes) for (int h = 1; h < 10; ++h) x += 0.2 / (double) notes.size() / h * std::exp (-t * (1.0 + 0.6 * h)) * std::sin (2.0 * kPi * f * h * t * (1.0 + 0.0002 * h * h) + h + f);
        e.hear (x);
        if (i % 32 == 31) { e.think (32); if (t < 0.02) stroke = std::max (stroke, e.stroke()); if (t > 0.2) { chord += e.chord(); ++n; } }
    }
    chord /= std::max (1, n);
    return e;
}
} // namespace

int main()
{
    size_t first = Subject::all().size(), last = 0;
    for (size_t i = 0; i < Subject::all().size(); ++i) if (std::find (kNew.begin(), kNew.end(), Subject::all()[i]->info.id) != kNew.end()) { first = std::min (first, i); last = std::max (last, i + 1); }
    yes ("the new blocks stand together in the list", last - first == kNew.size());

    section ("drive.pumice: the second model of the RAT by hand, 15 frequencies and settings");
    {
        Subject s ("drive.pumice"), old ("drive.flint"); double worst = 0.0; const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 };
        for (double p : { 0.1, 0.5, 0.9 }) { const Knobs k { p, 1.0 - p, p }; s.set ("distortion", 10 * k[0]); s.set ("filter", 10 * k[1]); s.set ("level", 10 * k[2]); const auto g = gains (s, hz); for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); worst = std::max (worst, std::abs (db (std::abs (g[i])) - db (std::abs (second (k))))); } }
        within ("largest error, dB", worst, 0.0, 0.25);
        s.set ("level", 9.6); old.set ("level", 9.6);
        for (auto* x : { &s, &old }) { x->set ("distortion", 5.0); x->set ("filter", 4.0); x->set ("blend", 100.0); }
        const auto a = response (s, { 200, 1000, 4000, 7000 }), b = response (old, { 200, 1000, 4000, 7000 });
        within ("against the first model, small signal, dB at 200 Hz", a[0] - b[0], -0.5, 0.5); within ("  at 4 kHz: the later chip is darker", a[2] - b[2], -4.6, -2.5);
        const Tone x = sine (s, -18.0), y = sine (old, -18.0); close ("  once the diodes clip: third harmonic, dB", x.h3, y.h3, 0.3); close ("    and level", x.gain, y.gain, 0.6);
        using namespace mr::drive::chip; PumiceEngine e; PumiceEngine::State st {}; e.prepare (384000.0); e.knobs (1.0, 0.12, 0.3); double hi = 0.0, lo = 0.0, before = 0.0, up = 0.0, down = 0.0;
        for (int i = 0; i < 192000; ++i) { const double v = e.amplify (st, (i / 960) % 2 ? 1.0 : -1.0); e.clip (st, v); if (i > 96000) { hi = std::max (hi, st.z * (st.open > 0.0 ? 1.0 : 0.0)); lo = std::max (lo, st.z * (st.open < 0.0 ? 1.0 : 0.0)); up = std::max (up, (v - before) * 0.384); down = std::max (down, (before - v) * 0.384); } before = v; }
        const double wide = 1.752 * kVt; double held = 0.5; for (int i = 0; i < 60; ++i) held = wide * std::log ((2.45 - held) / 1.0e3 / 2.52e-9 + 1.0);
        close ("what a diode holds with the op-amp at its end, V", hi * wide, held, 0.03); close ("  and the other", lo * wide, held, 0.03);
        close ("the op-amp rises, V/us", up, 0.3, 0.005); close ("  and falls", down, 0.3, 0.005);
        s.set ("blend", 0.0); close ("Blend at 0, dB", response (s, { 1000.0 })[0], 0.0, 0.01);
    }

    section ("drive.thistle: the two channels of the OD-2");
    {
        Subject s ("drive.thistle"); s.set ("drive", 5.0);
        yes ("a rig without the new switch comes with Turbo on", s.info().params.back().id == "turbo" && s.info().params.back().def == 1.0f);
        const Tone on = sine (s, -30.0); const auto turbo = response (s); s.set ("turbo", 0.0); const Tone off = sine (s, -30.0); const auto normal = response (s);
        within ("Turbo adds gain at 700 Hz, dB", turbo[4] - normal[4], 8.0, 25.0); within ("  and distortion, % more", on.thd - off.thd, 5.0, 40.0);
        within ("uneven diodes: second harmonic of the other channel, dB", off.h2, -30.0, -12.0);
        s.set ("drive", 0.0); const double least = response (s, { 1000.0 })[0]; s.set ("drive", 10.0); within ("its Drive goes over, dB", response (s, { 1000.0 })[0] - least, 15.0, 30.0);
        const auto r = response (s, { 100, 1000 }); within ("bass knee like the OD-1's: 100 Hz against 1 kHz, dB", r[0] - r[1], -30.0, -12.0);
        within ("solver failures", (double) s.pedal().solverStats().failures, 0.0, 0.0);
    }

    section ("drive.moraine and drive.ravine: Standard is the old circuit, Custom what the maker says of it");
    {
        Subject h ("drive.moraine"), old ("drive.glacier");
        for (auto* s : { &h, &old }) for (const auto& [k, v] : { std::pair { "dist", 5.0 }, std::pair { "low", 5.0 }, std::pair { "high", 5.0 }, std::pair { "level", 10.0 } }) s->set (k, v);
        h.set ("mode", 0.0); const auto a = response (h), b = response (old); within ("HM-2W Standard is the HM-2 with 3 dB more, largest error, dB", farthest (a, b, 3.0), 0.0, 0.05);
        h.set ("mode", 1.0); const auto c = response (h);
        within ("  Custom: more gain at 1 kHz, dB", c[5] - a[5], 1.0, 8.0); within ("  and more of the fundamental, dB at 100 Hz", c[1] - a[1], 4.0, 14.0);
        double height = 0.0; h.set ("dist", 0.0);
        // Tone knobs against their middle.
        const double low = peakHz (h, [&] (bool on) { h.set ("low", on ? 10.0 : 5.0); }, 40.0, 300.0, height); within ("  Low lifts around, Hz (published: about 100)", low, 70.0, 130.0); within ("    by, dB", height, 8.0, 22.0);
        h.set ("low", 5.0); const double high = peakHz (h, [&] (bool on) { h.set ("high", on ? 10.0 : 5.0); }, 500.0, 3000.0, height); within ("  High lifts around, Hz (published: about 1000)", high, 900.0, 1900.0);

        Subject m ("drive.ravine"), zone ("drive.canyon");
        for (auto* s : { &m, &zone }) for (const auto& [k, v] : { std::pair { "dist", 4.0 }, std::pair { "low", 5.0 }, std::pair { "middle", 5.0 }, std::pair { "mid-freq", 5.0 }, std::pair { "high", 5.0 }, std::pair { "level", 9.6 } }) s->set (k, v);
        m.set ("mode", 0.0); const auto d = response (m), e = response (zone); within ("MT-2W Standard is the MT-2, largest error, dB", farthest (d, e), 0.0, 0.05);
        m.set ("mode", 1.0); const auto f = response (m); const double top = *std::max_element (d.begin(), d.end()), custom = *std::max_element (f.begin(), f.end());
        within ("  Custom has about the same gain, dB", custom - top, -4.0, 2.0);
        // Wider: how far 100 Hz and 4 kHz lie below the top.
        within ("  over a wider range, dB nearer at 4 kHz", (f[7] - custom) - (d[7] - top), 1.0, 12.0); within ("    and at 200 Hz", (f[2] - custom) - (d[2] - top), 0.5, 12.0);
        double q[2] {}, lift[2] {};
        for (int mode = 0; mode < 2; ++mode) { m.set ("mode", mode); m.set ("dist", 0.0); m.set ("mid-freq", 5.0); const double at = peakHz (m, [&] (bool on) { m.set ("middle", on ? 10.0 : 5.0); }, 300.0, 5000.0, lift[mode]); std::vector<double> hz; for (double x = at / 4.0; x < 4.0 * at; x *= 1.03) hz.push_back (std::round (x)); double lo = 0.0, hi = 0.0; for (size_t k = 0; k < hz.size(); k += 6) { std::vector<double> part (hz.begin() + (std::ptrdiff_t) k, hz.begin() + (std::ptrdiff_t) std::min (hz.size(), k + 6)); m.set ("middle", 10.0); const auto x = response (m, part); m.set ("middle", 5.0); const auto y = response (m, part); for (size_t j = 0; j < part.size(); ++j) if (x[j] - y[j] > 0.5 * lift[mode]) { if (lo == 0.0) lo = part[j]; hi = part[j]; } } q[mode] = at / (hi - lo); }
        within ("  Middle, dB (published: 15)", lift[1], 12.0, 18.0); within ("  and narrower than in Standard, as a factor", q[1] / q[0], 1.0, 1.4);
    }

    section ("drive.copal: Bass Soul Food");
    {
        Subject s ("drive.copal"); const std::vector<double> hz { 40, 100, 400, 1000, 4000 };
        s.set ("blend", 0.0); const auto dry = response (s, hz); within ("Blend at 0 is the bass alone: ripple, dB", *std::max_element (dry.begin(), dry.end()) - *std::min_element (dry.begin(), dry.end()), 0.0, 0.2);
        s.set ("treble", 10.0); s.set ("drive", 10.0); within ("  whatever Drive and Treble say, dB", farthest (response (s, hz), dry), 0.0, 0.05);
        within ("  and it does not distort, %", sine (s, -12.0).thd, 0.0, 0.1);
        s.set ("blend", 10.0); s.set ("drive", 4.0); s.set ("treble", 5.0); const auto wet = response (s, hz); s.set ("pad", 1.0); const auto padded = response (s, hz); within ("the pad takes 10 dB everywhere, largest error, dB", farthest (wet, padded, 10.0), 0.0, 0.4); s.set ("pad", 0.0);
        s.set ("treble", 10.0); const auto bright = response (s, hz); s.set ("treble", 0.0); const auto dark = response (s, hz);
        within ("Treble is neutral in the middle: up as far as down, dB", (bright[4] - wet[4]) + (dark[4] - wet[4]), -1.5, 1.5); within ("  and moves the top by, dB", bright[4] - dark[4], 8.0, 26.0);
        Subject k ("drive.amber"); k.set ("gain", 4.0); k.set ("treble", 5.0); const auto klon = response (k, hz); within ("more of the lowest string than the guitar model, dB at 40 Hz against 1 kHz", (wet[0] - wet[3]) - (klon[0] - klon[3]), -2.0, 6.0);
        s.set ("treble", 5.0); s.set ("drive", 0.0); within ("Drive at 0: a coloured clean boost, %", sine (s, -24.0).thd, 0.0, 1.0); s.set ("drive", 10.0); within ("  at 10 full distortion, %", sine (s, -24.0).thd, 12.0, 60.0);
        within ("solver failures", (double) s.pedal().solverStats().failures, 0.0, 0.0);
    }

    section ("What the three X pedals hear");
    {
        double chord = 0.0, stroke = 0.0;
        for (double f : { 41.2, 82.4, 110.0, 246.9, 329.6, 659.3 }) { const auto e = heard ({ f }, 1.0, chord, stroke); within ("one note at " + std::to_string ((int) f) + " Hz: chord", chord, 0.0, 0.1); within ("  its register, Hz", e.registerHz(), 0.9 * f, 1.7 * f); within ("  the stroke of the pick", stroke, 0.7, 1.0); within ("    and its end after a second", e.stroke(), 0.0, 0.1); }
        for (const auto& [name, notes] : { std::pair { "a low fifth", std::vector<double> { 82.4, 123.5 } }, std::pair { "a fifth at 220 Hz", std::vector<double> { 220.0, 329.6 } }, std::pair { "E major on six strings", std::vector<double> { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 } }, std::pair { "a high triad", std::vector<double> { 329.6, 415.3, 493.9 } }, std::pair { "two strings of a bass", std::vector<double> { 41.2, 61.7 } } }) { heard (notes, 1.0, chord, stroke); within (std::string (name) + ": chord", chord, 0.6, 1.0); }
        heard ({ 110.0, 220.0 }, 1.0, chord, stroke); within ("an octave counts as one note", chord, 0.0, 0.1);
    }
    {
        Subject x ("drive.porphyry"), old ("drive.slate"); x.set ("dist", 6.0); old.set ("dist", 6.0);
        within ("DS-1X: less of a chord turns to mud than in the DS-1, dB", muddiest (x, -18.0) - muddiest (old, -18.0), -12.0, -1.0);
        x.set ("dist", 10.0); within ("  still at full Dist, dB", muddiest (x, -18.0), -30.0, -9.0);
        x.set ("dist", 1.0); within ("  low Dist, soft: a crunch that cleans up, %", sine (x, -36.0).thd, 0.0, 1.0); within ("    hard, %", sine (x, -18.0).thd, 12.0, 50.0);
        Subject o ("drive.saxifrage"); o.set ("drive", 1.0); within ("OD-1X: low Drive, soft, %", sine (o, -36.0).thd, 0.0, 3.0); within ("  hard, %", sine (o, -18.0).thd, 12.0, 50.0); within ("  uneven: second harmonic, dB", sine (o, -24.0).h2, -40.0, -15.0);
        o.set ("drive", 5.0); within ("  chords are not muddier than in the OD-1, dB", muddiest (o, -18.0), -30.0, -9.5);
        for (const char* id : { "drive.saxifrage", "drive.porphyry" }) { Subject s (id); const auto mid = response (s, { 100, 4000 }); s.set ("low", 10.0); const auto low = response (s, { 100, 4000 }); s.set ("low", 5.0); s.set ("high", 10.0); const auto high = response (s, { 100, 4000 }); within (std::string (id) + ": Low lifts 100 Hz more than 4 kHz, dB", (low[0] - mid[0]) - (low[1] - mid[1]), 3.0, 20.0); within ("  High the other way round, dB", (high[1] - mid[1]) - (high[0] - mid[0]), 3.0, 20.0); }
    }

    section ("drive.estuary: the touch survives the drive");
    {
        Subject s ("drive.estuary"), old ("drive.kelp"); s.set ("blend", 10.0); old.set ("balance", 10.0);
        for (double d : { 3.0, 8.0 }) { s.set ("drive", d); const double soft = loud (s.run (strum (55.0, 0.03, 1.0))); s.reset(); const double hard = loud (s.run (strum (55.0, 0.3, 1.0))); within ("Drive " + std::to_string ((int) d) + ": of 20 dB between soft and hard there are left, dB", hard - soft, 14.0, 21.0); }
        s.set ("drive", 6.0); within ("soft playing growls too, %", sine (s, -36.0, 82.4).thd, 2.0, 30.0); within ("  hard playing no more than this, %", sine (s, -9.0, 82.4).thd, 4.0, 35.0);
        s.set ("blend", 0.0); within ("Blend at 0 does not distort, %", sine (s, -12.0).thd, 0.0, 0.01); const auto flat = response (s, { 41, 100, 1000 }); within ("  and is flat to the lowest string, dB", std::max (std::abs (flat[1] - flat[2]), std::abs (flat[0] - flat[2])), 0.0, 1.5);
        s.set ("blend", 7.0); const auto amp = response (s, { 80, 1000, 7000 }); s.set ("output", 1.0); const auto line2 = response (s, { 80, 1000, 7000 }); within ("Line takes off the top, dB at 7 kHz", (line2[2] - line2[1]) - (amp[2] - amp[1]), -20.0, -4.0);
        s.set ("output", 0.0); within ("two low strings together: mud, dB", mud (s, { 41.015625, 61.5234375 }, -18.0), -40.0, -12.0);
    }

    section ("drive.arboretum: the voices that follow a pedal, against our block of it");
    {
        Subject s ("drive.arboretum");
        struct Pair { int mode; const char* id; std::vector<std::pair<const char*, double>> set; double most; };
        for (const auto& p : { Pair { 0, "drive.fern", { { "drive", 5.0 } }, 2.6 }, Pair { 1, "drive.cedar", { { "gain", 5.0 }, { "tone", 5.0 } }, 2.6 }, Pair { 2, "drive.moss", { { "drive", 5.0 }, { "tone", 5.0 } }, 1.5 }, Pair { 3, "drive.amber", { { "gain", 5.0 }, { "treble", 5.0 } }, 3.5 }, Pair { 5, "drive.slate", { { "dist", 5.0 }, { "tone", 5.0 } }, 2.0 } })
        {
            s.defaults(); s.set ("mode", p.mode); s.set ("drive", 5.0); Subject other (p.id); other.defaults(); for (const auto& [k, v] : p.set) other.set (k, v);
            const std::vector<double> hz { 100, 200, 400, 700, 1000, 2000, 4000 }; const auto a = response (s, hz), b = response (other, hz); double mean = 0.0; for (size_t i = 0; i < hz.size(); ++i) mean += (a[i] - b[i]) / (double) hz.size();
            within (std::string ("response against ") + p.id + ", largest error, dB", farthest (a, b, mean), 0.0, p.most);
            within ("  third harmonic of a normal note, dB apart", sine (s, -24.0).h3 - sine (other, -24.0).h3, -4.0, 4.0);
        }
        s.defaults(); std::vector<std::vector<double>> pictures; double least = 1.0e9, softest = 1.0e9, loudest = -1.0e9;
        for (int m = 0; m < 12; ++m) { s.set ("mode", m); s.reset(); const double l = loud (s.run (strum (110.0, 0.126, 1.0))); softest = std::min (softest, l); loudest = std::max (loudest, l); auto r = response (s); double mean = 0.0; for (double v : r) mean += v / (double) r.size(); for (auto& v : r) v -= mean; r.push_back (sine (s, -30.0).h3); r.push_back (std::max (-45.0, sine (s, -30.0).h2)); for (const auto& q : pictures) least = std::min (least, farthest (r, q)); pictures.push_back (r); }
        within ("twelve drives at one loudness, dB between them", loudest - softest, 0.0, 2.0); within ("  no two alike: response and harmonics, least distance, dB", least, 2.0, 100.0);

        s.defaults(); s.set ("mode", 5.0); const double plain = muddiest (s, -18.0); s.set ("mode", 6.0); within ("X-Distortion keeps chords apart better than Distortion, dB", muddiest (s, -18.0) - plain, -15.0, -2.0);

        s.defaults(); s.set ("drive", 2.0); const double without = sine (s, -30.0).thd; s.set ("boost", 1.0); s.set ("boost-pre", 8.0); const double pushed = sine (s, -30.0).thd; within ("Series: Boost Pre pushes the drive, % more", pushed - without, 5.0, 60.0);
        const auto at = [&] (double post) { s.set ("boost-post", post); return sine (s, -30.0); }; const Tone five = at (5.0), eight = at (8.0); within ("  Boost Post is volume, dB", eight.gain - five.gain, 5.0, 9.0); close ("    and leaves the distortion alone, %", eight.thd, five.thd, 0.1);
        s.set ("structure", 1.0); s.set ("boost-type", 1.0); s.set ("boost-pre", 0.0); s.set ("boost-post", 5.0); within ("Parallel: a clean boost beside the drive makes it cleaner, %", sine (s, -18.0).thd, 0.5, 20.0);
        double worst = -300.0; for (int t = 0; t < 15; ++t) for (int k = 0; k < 2; ++k) { s.set ("structure", k); s.set ("boost-type", t); s.reset(); worst = std::max (worst, db (peakOf (s.run (strum (110.0, 0.35))))); } within ("fifteen boosters both ways: loudest peak, dBFS", worst, -20.0, 6.0);

        s.defaults(); s.set ("mode", 10.0); s.set ("drive", 9.0); Samples hiss (48000); dsp::Noise random (77u); for (auto& v : hiss) v = (float) (3.0e-4 * random.next());
        s.reset(); const double noisy = loud (s.run (hiss)); s.set ("gate-thresh", 4.0); s.reset(); s.run (hiss); const double quiet = loud (s.run (hiss)); within ("the gate shuts out hiss, dB", quiet - noisy, -300.0, -40.0);
        const auto rest = [&] (double decay) { s.set ("gate-decay", decay); s.reset(); s.run (strum (110.0, 0.35, 0.3)); Samples x (48000, 0.0f); for (auto& v : x) v = (float) (3.0e-4 * random.next()); const Samples y = s.run (x); return loud (Samples (y.begin() + 6000, y.end())); }; within ("  a longer decay lets more through, dB", rest (9.0) - rest (1.0), 3.0, 80.0);
    }

    checkContract (first, last);
    return checkFolding (first, last);
}
