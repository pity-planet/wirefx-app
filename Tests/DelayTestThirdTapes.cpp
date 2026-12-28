// Tape echoes with something moving in them, and the shuffled filter: delay.sweep,
// phase and bubble, against the specification and against our own solved tube machine.
#include "DelayTestThirdTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
const auto left = [] (const Pair& p) -> const Signal& { return p.l; };
double steady (Unit& u, double hz, double amp, double of = 1)
{
    u.settle();
    return level (u.run (sine (72000, fs, hz, amp)).l, 40000, 30000, fs, hz * of) - db (amp);
}

void sweep()
{
    std::printf ("--- delay.sweep\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("wow", 0).set ("sweepdepth", 0); };
    for (double colour : { 0.0, 70.0, 100.0 }) for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("470 ms, Tape Colour " + std::to_string ((int) colour) + ", " + std::to_string ((int) rate) + " Hz: centre of the repeat, ms",
              firstRepeatMs ("delay.sweep", 470, 120, [&] (Unit& v) { still (v).set ("colour", colour); }, rate), 470, 0.1);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.sweep", 400, 150, [&] (Unit& v) { still (v).set ("note", 10); }), 400, 0.1);
    sameAs400 ("delay.sweep", "time", "note", [] (Unit&) {});

    // Colour 100 against the netlist of the tube machine, both with one repeat of a soft tone.
    Unit u ("delay.sweep"), tube ("delay.valveslide");
    still (u).set ("time", 300).set ("colour", 100);
    tube.set ("mix", 100).set ("wow", 0).set ("age", 30).set ("repeats", 0).set ("time", 300);
    const double here = steady (u, 1000, 0.01), there = steady (tube, 1000, 0.01);
    double worst = 0;
    for (double f : { 40.0, 60.0, 100.0, 200.0, 400.0, 2000.0, 3000.0, 5000.0, 8000.0, 12000.0 }) worst = std::max (worst, std::abs (steady (u, f, 0.01) - here - steady (tube, f, 0.01) + there));
    between ("Colour 100 against delay.valveslide, 40 Hz to 12 kHz re 1 kHz, largest difference, dB", worst, 0, 0.8);
    near ("level at 1 kHz, dB", here, 0, 0.3);
    for (double of : { 2.0, 3.0 }) near ("harmonic " + std::to_string ((int) of) + " of 800 Hz at -18 dBFS against the same machine, dB", steady (u, 800, fromDb (-18), of) - steady (u, 800, fromDb (-18)), steady (tube, 800, fromDb (-18), of) - steady (tube, 800, fromDb (-18)), 3);
    u.set ("colour", 0);
    worst = 0; for (double f : { 20.0, 100.0, 1000.0, 6000.0, 15000.0 }) worst = std::max (worst, std::abs (steady (u, f, 0.1)));
    between ("Colour 0 is a clean echo, 20 Hz to 15 kHz, dB from flat", worst, 0, 0.05);
    between ("and adds no harmonic, dB", steady (u, 800, 0.126, 3), -400, -100);
    u.set ("colour", 100).set ("headroom", -18);
    between ("Headroom -18: third harmonic of 800 Hz at -18 dBFS, dB", steady (u, 800, 0.126, 3) - steady (u, 800, 0.126), -20, -8);
    near ("and the level stays, dB", steady (u, 800, 0.126), 0, 2.0);

    // The way of the filter, from single pulses that meet it at one moment each.
    const auto hz = grid (150, 12000, 1.02);
    const auto path = [&] (double t) { return extreme (hz, snapshot (u, 20, t, 2400, hz, left), true); };
    still (u.defaults()).set ("time", 20).set ("colour", 0).set ("sweepdepth", 100).set ("start", 250).set ("reso", 70).set ("sweeprate", 0.35);
    double off = 0, lo = 1e9, hi = 0;
    for (double t = 0.05; t < 6; t += 0.13)
    {
        const double f = path (t), want = 250 * std::exp2 (4 * (0.5 - 0.5 * std::cos (2 * kPi * 0.35 * (t + 0.002))));
        off = std::max (off, std::abs (f / want - 1)); lo = std::min (lo, f); hi = std::max (hi, f);
    }
    between ("Sine, 0.35 Hz, four octaves: largest error along two turns of 2.86 s, share", off, 0, 0.05);
    near ("lowest place, Hz", lo, 250, 12.5); near ("highest place, Hz", hi, 4000, 200);
    // Shapes with the duty cycle; `half` is 0 to 0.5 while it rises.
    struct S { const char* name; int shape; double duty; };
    for (const S& s : { S { "Triangle, 25 %", 1, 25 }, S { "Triangle, 50 %", 1, 50 }, S { "Square, 30 %", 2, 30 }, S { "Ramp Up, 50 %", 3, 50 }, S { "Ramp Down, 50 %", 4, 50 } })
    {
        u.set ("shape", s.shape).set ("duty", s.duty).set ("sweeprate", 0.5);
        off = 0; double best = 0, when = 0;
        for (double t = 0.05; t < 2.0; t += 0.0503)
        {
            const double p = std::fmod (0.5 * (t + 0.002), 1.0), d = 0.01 * s.duty, half = p < d ? 0.5 * p / d : 0.5 + 0.5 * (p - d) / (1 - d);
            const double v = s.shape == 1 ? (half < 0.5 ? 2 * half : 2 - 2 * half) : (s.shape == 2 ? (half < 0.5 ? 1.0 : 0.0) : (s.shape == 3 ? half : 1 - half));
            const double f = path (t);
            off = std::max (off, std::abs (f / (250 * std::exp2 (4 * v)) - 1));
            if (f > best) { best = f; when = t; }
        }
        between (std::string (s.name) + ", 0.5 Hz: largest error along a turn, share", off, 0, 0.05);
        if (s.shape == 1 && s.duty == 25) near ("rises for, s", when, 0.5, 0.05);
    }
    // Period of 0.5 Hz, from the moments a triangle passes 1 kHz upwards.
    u.set ("shape", 1).set ("duty", 50);
    const auto crossing = [&] (double from, double to) { for (int k = 0; k < 14; ++k) { const double m = 0.5 * (from + to); (path (m) < 1000 ? from : to) = m; } return 0.5 * (from + to); };
    near ("0.5 Hz: one turn lasts, s", crossing (2.1, 2.9) - crossing (0.1, 0.9), 2.0, 0.01);

    // Depth 0: the filter's other controls do nothing.
    const auto x = noise (48000, 0.2, 5);
    still (u.defaults()).settle(); const auto plain = u.run (x);
    u.set ("reso", 100).set ("filter", 1).set ("start", 2000).settle();
    yes ("Sweep Depth 0: plain tape, whatever the filter is set to", u.run (x).l == plain.l);
    // Low- and high-pass: the peak stands as far above one as the open band below it.
    for (int kind : { 1, 2 })
    {
        still (u.defaults()).set ("time", 20).set ("colour", 0).set ("sweepdepth", 10).set ("sweeprate", 0.05).set ("start", 800).set ("reso", 100).set ("filter", kind);
        const auto h = snapshot (u, 20, 0.03, 4800, { 40.0, 800.0, 15000.0 }, left);
        const double q = std::sqrt (0.5) * 7, top = q / std::sqrt (1 - 0.25 / (q * q));
        near (std::string (kind == 1 ? "Low" : "High") + "-Pass, Resonance 100: gain at the peak, dB", h[1], db (std::sqrt (top)), 0.3);
        near ("in the open band, dB", h[kind == 1 ? 0 : 2], -db (std::sqrt (top)), 0.3);
        between ("on the other side, dB", h[kind == 1 ? 2 : 0], -200, -45);
    }
    // No setting of the filter makes the loop grow.
    for (int kind : { 0, 1, 2 })
    {
        u.defaults().set ("feedback", 100).set ("mix", 100).set ("filter", kind).set ("reso", 100).set ("sweepdepth", 100).set ("time", 60).settle();
        double early = 0, late = 0;
        for (int s = 0; s < 20; ++s) { const double p = peak (u.run (s == 0 ? noise ((int) fs, 0.05, 3) : Signal ((size_t) fs)).l); (s < 2 ? early : late) = std::max (s < 2 ? early : late, p); }
        between ("100 % feedback, Resonance 100, filter " + std::to_string (kind) + ": later peak against early peak", late / early, 0, 1);
    }
    still (u.defaults()).set ("feedback", 100).set ("colour", 0).set ("time", 400).settle();
    const auto first = u.run (burst ((int) fs, fs, 1000, 0.3, 0, 9600, 400)).l;
    Pair last; for (int s = 0; s < 59; ++s) last = u.quiet ((int) fs);
    near ("100 %, clean, no filter: level after 60 s, dB", db (rms (last.l, 0, 19200) / rms (first, 19200, 19200)), 0, 0.1);
    // Dry sound.
    u.defaults().set ("mix", 0).settle();
    yes ("Flat Dry Path: the dry sound is the input", u.run (x).l == x);
    u.set ("drythru", 0).set ("colour", 100);
    near ("off: second harmonic of the preamp in the dry sound at -18 dBFS, dB", steady (u, 800, 0.126, 2), -31, 3);
    // The head slides: what is on the tape comes first and unbent, what is written meanwhile is bent.
    still (u.defaults()).set ("colour", 0).set ("time", 400).settle();
    Signal l = sine ((int) (3 * fs), fs, 1000, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 600); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (2 * fs));
    double before = 0, low = 1e9;
    for (double f : track (l, (int) (1.01 * fs), (int) (0.36 * fs), fs, 1000, 480)) before = std::max (before, std::abs (f - 1000));
    for (double f : track (l, (int) (1.40 * fs), (int) (0.4 * fs), fs, 800, 480)) low = std::min (low, f);
    between ("400 to 600 ms: pitch error during the first 370 ms, Hz", before, 0, 2);
    near ("then the bend: at most 0.8 s per second, Hz", low, 1000 / 1.8, 12);
    near ("and back to pitch, Hz", pitch (l, (int) (2.2 * fs), 12000, fs, 1000), 1000, 0.1);
    still (u.defaults()).set ("scale", 50).settle();
    const auto two = u.run (pulse (48000, 0.2));
    near ("Time Scale 50 %: right side, ms", centre (two.r, 4800, 12000) / 48, 235, 0.1);
    near ("left side, ms", centre (two.l, 16000, 12000) / 48, 470, 0.1);
}

void phase()
{
    std::printf ("--- delay.phase\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("wow", 0).set ("phasedepth", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("420 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.phase", 420, 120, still, rate), 420, 2);
    sameAs400 ("delay.phase", "time", "note", [] (Unit&) {});
    Unit u ("delay.phase");
    const auto x = noise (48000, 0.2, 5);
    u.set ("mix", 0).settle();
    yes ("Mix 0: the output is the input", u.run (x).l == x);

    // Lamp at rest: two notches. From the first one follows the resistance of the cells and from
    // that the second, with the capacitors of the specification.
    still (u.defaults()).set ("time", 40);
    const auto hz = grid (20, 16000, 1.01);
    auto h = snapshot (u, 40, 0.5, 24000, hz, left);
    std::vector<double> notches;
    for (size_t i = 12; i + 12 < hz.size(); ++i)
    {
        bool lowest = true;
        for (size_t k = i - 12; k <= i + 12; ++k) lowest = lowest && h[k] >= h[i];
        if (lowest && hz[i] > 40) notches.push_back (extreme (hz, h, false, i - 1, i + 2));
    }
    yes ("at rest: two notches", notches.size() == 2);
    between ("both between 100 Hz and 5 kHz: the lower, Hz", notches.front(), 100, 5000);
    between ("the upper, Hz", notches.back(), 100, 5000);
    const auto turned = [] (double f, double cell) // degrees through the four stages
    {
        const double farads[] { 15e-9, 220e-9, 0.47e-9, 4.7e-9 }, unlike[] { 1, 0.8, 1.2, 1 };
        double sum = 0;
        for (int k = 0; k < 4; ++k) sum += 2 * std::atan (2 * kPi * f * farads[k] * (4.7e3 + unlike[k] * cell)) * 180 / kPi;
        return sum;
    };
    double a = 1e3, b = 1e6;
    for (int i = 0; i < 60; ++i) { const double m = std::sqrt (a * b); (turned (notches[0], m) < 180 ? a : b) = m; }
    const double cell = std::sqrt (a * b);
    a = 500; b = 20000;
    for (int i = 0; i < 60; ++i) { const double m = std::sqrt (a * b); (turned (m, cell) < 540 ? a : b) = m; }
    near ("the upper follows from the lower and the capacitors, Hz", notches[1], std::sqrt (a * b), 0.03 * notches[1]);

    // One turn of 1 s, settled: the way of the lower notch.
    u.set ("phasedepth", 100).set ("phaserate", 1);
    const auto low = grid (15, 700, 1.02);
    std::vector<double> way;
    for (int k = 0; k < 80; ++k) way.push_back (extreme (low, snapshot (u, 40, 3.0 + 0.0125 * k, 9600, low, left), false));
    const auto top = std::max_element (way.begin(), way.end()) - way.begin(), bottom = std::min_element (way.begin(), way.end()) - way.begin();
    const double rise = std::fmod ((double) (top - bottom) + 80, 80) / 80;
    std::printf ("      lower notch from %.0f to %.0f Hz, rises for %.2f of the turn\n", way[(size_t) bottom], way[(size_t) top], rise);
    between ("uneven: fall against rise", (1 - rise) / rise, 1.3, 6);
    between ("Turn Depth 100: travel of the notch, octaves", std::log2 (way[(size_t) top] / way[(size_t) bottom]), 1.5, 5);

    still (u.defaults()).set ("drive", 100);
    between ("Drive 100: third harmonic of 800 Hz at -18 dBFS, dB", steady (u, 800, 0.126, 3) - steady (u, 800, 0.126), -20, -8);
    u.set ("drive", 0);
    between ("Drive 0, dB", steady (u, 800, 0.126, 3) - steady (u, 800, 0.126), -70, -46);
    u.defaults().set ("feedback", 100).set ("mix", 100).settle();
    double early = 0, late = 0;
    for (int s = 0; s < 30; ++s) { const double p = peak (u.run (s < 2 ? noise ((int) fs, 0.3, 3) : Signal ((size_t) fs)).l); (s < 4 ? early : late) = std::max (s < 4 ? early : late, p); }
    between ("100 % feedback: later peak against early peak", late / early, 0.01, 1);
    // Two different sides become two machines, and then one again.
    u.defaults().set ("mix", 100).settle();
    Signal one = noise (96000, 0.2, 8), other = one;
    for (size_t i = 24000; i < 30000; ++i) other[i] *= 0.5f;
    const auto split = u.run (one, other);
    u.settle(); const auto whole = u.run (one);
    yes ("a difference on the right leaves the left side alone", split.l == whole.l && split.r != whole.r);
}

void bubble()
{
    std::printf ("--- delay.bubble\n");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("depth", 0); };
    near ("375 ms, ms", firstRepeatMs ("delay.bubble", 375, 120, [&] (Unit& v) { still (v).set ("reso", 0); }), 375, 2);
    sameAs400 ("delay.bubble", "time", "note", [] (Unit&) {});
    Unit u ("delay.bubble");
    const auto hz = grid (150, 6000, 1.01);
    const auto at = [&] (double t) { return extreme (hz, snapshot (u, 20, t, 2400, hz, left), true); };
    still (u).set ("time", 20).set ("reso", 100);
    for (double t : { 0.1, 0.77, 1.31 }) near ("Depth 0: centre at " + std::to_string (t).substr (0, 4) + " s, Hz", at (t), std::sqrt (300.0 * 3000), 0.02 * 948.7);

    // 0.75 Hz: eight pieces of 166.7 ms. Each is known by where it is at 30 % and at 80 % of its time.
    u.set ("depth", 100).set ("speed", 0.75);
    const double piece = 1 / (8 * 0.75);
    const auto uncut = [] (double turn) { return std::sqrt (300.0 * 3000) * std::pow (10.0, -0.5 * std::cos (2 * kPi * turn)); };
    std::vector<int> order;
    for (int turn = 0; turn < 3; ++turn)
    {
        std::vector<int> used (8, 0);
        double worst = 0;
        for (int slot = 0; slot < 8; ++slot)
        {
            const double from = (8 * turn + slot) * piece, a = at (from + 0.3 * piece), b = at (from + 0.8 * piece);
            int best = 0; double least = 1e9;
            for (int k = 0; k < 8; ++k)
            {
                const double d = std::max (std::abs (std::log (a / uncut ((k + 0.3) / 8))), std::abs (std::log (b / uncut ((k + 0.8) / 8))));
                if (d < least) { least = d; best = k; }
            }
            ++used[(size_t) best]; order.push_back (best); worst = std::max (worst, least);
        }
        yes ("turn " + std::to_string (turn + 1) + ": every piece of the sweep once", std::all_of (used.begin(), used.end(), [] (int n) { return n == 1; }));
        between ("  largest distance of a piece from the uncut sweep, share", worst, 0, 0.05);
        int joints = 0; for (size_t k = 1; k < 8; ++k) joints += order[(size_t) turn * 8 + k] == (order[(size_t) turn * 8 + k - 1] + 1) % 8;
        near ("  neighbours that stayed together", joints, 4, 0);
    }
    std::printf ("      order: "); for (int k : order) std::printf ("%d ", k); std::printf ("\n");
    yes ("another order in the second turn", ! std::equal (order.begin(), order.begin() + 8, order.begin() + 8));
    // The change itself: a joint that jumps, just before and 6 ms after its moment.
    for (size_t slot = 1; slot < 8; ++slot)
    {
        const double here = uncut ((order[slot - 1] + 0.97) / 8), next = uncut ((order[slot] + 0.04) / 8);
        if (std::abs (std::log2 (here / next)) < 1) continue;
        near ("piece " + std::to_string (slot) + ": 5 ms before the change still the old one, Hz", at ((double) slot * piece - 0.005), here, 0.06 * here);
        near ("6 ms after it the new one, Hz", at ((double) slot * piece + 0.006), next, 0.06 * next);
        break;
    }
    // Behind the loop: peaks do not pile up.
    still (u.defaults()).set ("feedback", 100).set ("time", 250).set ("reso", 100).settle();
    const auto first = u.run (burst ((int) fs, fs, 400, 0.2, 0, 6000, 400)).l;
    Pair last; for (int s = 0; s < 29; ++s) last = u.quiet ((int) fs);
    near ("100 %: 400 Hz beside the filter after 30 s, dB", db (rms (last.l, 0, 12000) / rms (first, 12000, 12000)), 0, 0.02);
}
} // namespace

int main()
{
    sweep(); phase(); bubble();
    common ("delay.sweep", { .loud = 8.0 });
    common ("delay.phase", { .loud = 8.0 });
    common ("delay.bubble", { .loud = 8.0 });
    return finish();
}
