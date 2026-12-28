// The compressors against figures of the real units, from sources that do not depend on the drawings
// the blocks were made from: printed specifications and measurements on several units.
//
//   1176   maker's manual (response, distortion, times); three units on a bench in a thesis on the sound of
//          classic compressors, University of Huddersfield 2017: harmonics, intermodulation, tone bursts
//   LA-2A  maker's manual (times, gain); six units measured for a paper of the same university, 2025
//   Dyna   two published analyses of the circuit; no bench measurement was found
#include "DynamicsTestTools.h"

using namespace dyntest;

namespace
{
constexpr double kDbu = 0.7746 * 1.41421356 / 4.3629;           // peak of 0 dBu, 1 is full scale

// Gain of a tone of 1 ms steps, dB, over whole periods.
double gainAt (const Samples& in, const Samples& out, double t, double hz) { const double w = 1.0 / hz; return db (rms (out, t, t + w) / rms (in, t, t + w)); }
double spread (Rig& r, double levelDb, const std::vector<double>& hz)
{
    double lo = 1e9, hi = -1e9;
    for (double f : hz) { r.fx->reset(); const double g = db (level (r.run (sine (f, dbToGain (levelDb), 1.0)).l, f, 0.5, 1.0)); lo = std::min (lo, g); hi = std::max (hi, g); }
    return hi - lo;
}
double harmonic (const Samples& x, double hz, int n, double from, double to) { return db (level (x, n * hz, from, to) / level (x, hz, from, to)); }
// Input in dBFS with which a steady tone is reduced by this much.
double inputFor (Rig& r, double hz, double reduction) { double lo = -60, hi = 6; for (int n = 0; n < 13; ++n) { const double m = 0.5 * (lo + hi); r.fx->reset(); (r.run (sine (hz, dbToGain (m), 1.0)).shown.back() < reduction ? lo : hi) = m; } return lo; }

// 60 Hz and 7 kHz, 4 to 1: the sidebands against 7 kHz, percent.
double intermodulation (Rig& r, double reduction)
{
    double lo = -60, hi = 0; Samples x;
    for (int n = 0; n < 11; ++n) { const double m = 0.5 * (lo + hi), a = dbToGain (m); r.fx->reset(); (r.run (sum (sine (60, 0.8 * a, 1.5), sine (7000, 0.2 * a, 1.5))).shown.back() < reduction ? lo : hi) = m; }
    r.fx->reset(); const double a = dbToGain (lo); x = r.run (sum (sine (60, 0.8 * a, 3.0), sine (7000, 0.2 * a, 3.0))).l;
    double s = 0; for (int k = 1; k < 7; ++k) s += std::norm (line (x, 7000 + 60 * k, 2.0, 3.0)) + std::norm (line (x, 7000 - 60 * k, 2.0, 3.0));
    return 100 * std::sqrt (s) / level (x, 7000, 2.0, 3.0);
}

void fet()
{
    section ("1176: response, distortion and times of real units");
    Rig r ("dynamics.fet-limiter");
    within ("20 Hz to 20 kHz without limiting, highest against lowest, dB (printed: +-1)", spread (r, -50, { 20, 40, 100, 350, 1000, 3000, 8000, 16000, 20000 }), 0, 2.0);
    r.set ("attack", 10).set ("release", 10).set ("ratio", 3);
    {
        const double in = inputFor (r, 1000, 7.0); r.fx->reset(); const auto y = r.run (sine (1000, dbToGain (in), 2.0)).l;
        within ("20:1, both times fastest, 7 dB down, 1 kHz: distortion, % (units 0.16 and 0.37)", 100 * thd (y, 1000, 1.0, 2.0), 0.10, 0.50);
        within ("its third harmonic, dB (units -50 and -58)", harmonic (y, 1000, 3, 1.0, 2.0), -62, -48);
        within ("its second harmonic, dB (units -56 and -58)", harmonic (y, 1000, 2, 1.0, 2.0), -64, -52);
    }
    {
        // The wave of a low note is bent by the release itself, most at its fast end: "it drops sharply at the sixth position".
        const auto bent = [&r] (double release) { r.set ("release", release); const double in = inputFor (r, 50, 7.0); r.fx->reset(); return 100 * thd (r.run (sine (50, dbToGain (in), 2.0)).l, 50, 1.0, 2.0); };
        const double seven = bent (10), six = bent (10.0 * 5 / 6), five = bent (10.0 * 4 / 6);
        within ("the same at 50 Hz, release at 7, % (units 2.5 and 3.8)", seven, 2.0, 4.5);
        within ("release from 7 to 6 takes away, dB", db (seven / six), 8, 16);
        within ("and from 6 to 5 less, dB", db (six / five), 1, 6);
        r.set ("release", 10);
    }
    const double steep = intermodulation (r, 7), gentle = intermodulation (r.set ("ratio", 0), 7), all = intermodulation (r.set ("ratio", 4), 12);
    within ("intermodulation at 4:1, times fastest, % (units 2.1 and 2.3)", gentle, 1.4, 3.0);
    within ("at 20:1, % (units 2.9 and 7.0)", steep, 2.0, 7.0);
    within ("with all buttons in, % (units 18 and 32)", all, 10, 32);
    {
        // 0 dBu, then 12 dB more for a second, 4:1, attack at 3 and release at 7 of the unit's dials, 8 dB of reduction.
        r.set ("ratio", 0).set ("attack", 10.0 * 2 / 6).set ("release", 10);
        double lo = 0, hi = 10; for (int n = 0; n < 12; ++n) { const double m = 0.5 * (lo + hi); r.set ("input", m); (r.run (sine (1000, kDbu * dbToGain (12), 1.0)).shown.back() < 8 ? lo : hi) = m; }
        r.set ("input", lo); const auto x = steps (1000, { { kDbu, 1.0 }, { kDbu * dbToGain (12), 1.0 }, { kDbu, 3.0 } }); const auto y = r.run (x).l;
        const double rest = gainAt (x, y, 0.99, 1000), held = gainAt (x, y, 1.99, 1000), five = gainAt (x, y, 1.005, 1000);
        within ("tone burst: share of the reduction after 5 ms (units: 63 % and more)", (rest - five) / (rest - held), 0.63, 1.0);
        double t = 2.0; while (t < 4.9 && gainAt (x, y, t, 1000) < rest - 1.0) t += 0.001;
        within ("tone burst: back to within 1 dB after, ms (units 650, 1000 and 2000)", 1e3 * (t - 2.0), 500, 2000);
    }
}

void optical()
{
    section ("LA-2A: response, harmonics and times of six units");
    Rig r ("dynamics.optical-leveler");
    within ("30 Hz to 15 kHz at rest, highest against lowest, dB (units 0.5 to 1.3)", spread (r, -50, { 30, 60, 200, 1000, 3000, 6000, 10000, 15000 }), 0, 1.35);
    r.set ("emphasis", 0);
    within ("the same while it holds 10 dB, dB", spread (r, -12, { 30, 60, 200, 1000, 3000, 6000, 10000, 15000 }), 0, 1.5);
    double least = 1e9, most = 0, second = -200;
    for (double hz : { 63.0, 125.0, 250.0, 1000.0 })
    {
        const double in = inputFor (r, hz, 6.0); r.fx->reset(); const auto y = r.run (sine (hz, dbToGain (in), 2.0)).l; const double d = 100 * thd (y, hz, 1.0, 2.0);
        least = std::min (least, d); most = std::max (most, d); second = std::max (second, harmonic (y, hz, 2, 1.0, 2.0));
    }
    within ("6 dB down, 63 Hz to 1 kHz: least distortion, % (units 0.75 to 4.2)", least, 1.2, 4.2);
    within ("and most of it, %", most, 1.2, 4.2);
    within ("a bass note is not bent more than a high one (units 0.7 to 1.6 times)", most / least, 1.0, 1.9);
    within ("second harmonic, never above, dB (units -47 to -82)", second, -82, -46);
    {
        const auto x = steps (1000, { { dbToGain (-30), 1.5 }, { dbToGain (-18), 1.0 }, { dbToGain (-30), 5.0 } }); r.fx->reset(); const auto y = r.run (x).l;
        const double rest = gainAt (x, y, 1.49, 1000), held = gainAt (x, y, 2.49, 1000); double t = 1.5; while (gainAt (x, y, t, 1000) > rest - 0.632 * (rest - held)) t += 0.0005;
        within ("12 dB more: 63 % of the reduction after, ms (printed 10, on average)", 1e3 * (t - 1.5), 4, 14);
        t = 2.5; while (gainAt (x, y, t, 1000) < held + 0.5 * (rest - held)) t += 0.001;
        within ("half of it back after, ms (printed 60)", 1e3 * (t - 2.5), 40, 80);
        while (t < 7 && gainAt (x, y, t, 1000) < rest - 0.5) t += 0.002;
        within ("all of it back after a second of loud, ms (units 449 to 1670)", 1e3 * (t - 2.5), 449, 1670);
    }
    {
        r.set ("peakReduction", 5); const auto x = steps (1000, { { dbToGain (-30), 1.0 }, { dbToGain (-6), 10.0 }, { dbToGain (-30), 6.0 } }); const auto y = r.run (x).l; const double rest = gainAt (x, y, 0.99, 1000);
        double t = 11.0; while (t < 16.9 && gainAt (x, y, t, 1000) < rest - 0.5) t += 0.005;
        within ("after ten seconds held hard, s (printed: up to 5)", t - 11.0, 2.0, 5.0);
    }
}

void squash()
{
    section ("Dyna Comp: what two analyses of the circuit agree on");
    Rig r ("dynamics.ota-squash");
    const auto held = [&r] (double sustain, double in) { r.set ("sustain", sustain); return db (level (r.run (sine (1000, dbToGain (in), 2.0)).l, 1000, 1.5, 2.0)); };
    within ("20 dB more go in, so much more comes out, dB: a limiter", held (5, -10) - held (5, -30), -3, 2);
    within ("Sustain moves the reach, not the held level, dB", std::abs (held (10, -20) - held (3, -20)), 0, 1.0);
    const auto x = steps (1000, { { dbToGain (-40), 1.0 }, { dbToGain (-20), 1.0 }, { dbToGain (-40), 5.0 } }); r.set ("sustain", 5); const auto y = r.run (x).l;
    const double rest = gainAt (x, y, 0.99, 1000), low = gainAt (x, y, 1.99, 1000); double t = 1.0; while (gainAt (x, y, t, 1000) > rest - 0.632 * (rest - low)) t += 0.0005;
    within ("grip: a few ms, the click of the pick comes through, ms", 1e3 * (t - 1.0), 2, 12);
    t = 2.001; while (t < 6.9 && gainAt (x, y, t, 1000) < rest - 0.1 * (rest - low)) t += 0.002;
    within ("way back: 150k and 10 uF, 1.5 s, s", t - 2.0, 0.8, 3.0);
}
} // namespace

int main() { fet(); optical(); squash(); return finish(); }
