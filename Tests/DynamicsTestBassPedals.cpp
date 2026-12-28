// Five compressors for the bass and one for the studio, held against what their manuals, sheets and one drawing say.
#include "DynamicsTestTools.h"

#include <algorithm>
#include <functional>

using namespace dyntest;

namespace
{
using Knobs = std::vector<std::pair<const char*, double>>;
Rig rig (const std::string& id, const Knobs& k) { Rig r ("dynamics." + id); for (const auto& [n, v] : k) r.set (n, v); r.fx->reset(); return r; }
// Level of a steady tone behind the block, dBFS, and what the block says it takes away.
struct Told { double out, down; };
Told tone (const std::string& id, const Knobs& k, double hz, double dbfs, double seconds = 1.6) { Rig r = rig (id, k); const auto y = r.run (sine (hz, dbToGain (dbfs), seconds)).l; return { db (level (y, hz, seconds - 0.5, seconds)), (double) r.fx->readout (0) }; }
double gain (const std::string& id, const Knobs& k, double hz, double dbfs) { return tone (id, k, hz, dbfs).out - dbfs; }
Knobs with (Knobs a, const Knobs& b) { for (const auto& x : b) { bool there = false; for (auto& y : a) if (std::string (y.first) == x.first) { y.second = x.second; there = true; } if (! there) a.push_back (x); } return a; }
// Milliseconds to 63 % of the way up after a jump, and of the way down after the jump back.
std::pair<double, double> times (const std::string& id, const Knobs& k, double hz, double from, double to, double back = 5.0)
{
    Rig r = rig (id, k); const Samples x = steps (hz, { { dbToGain (from), 1.5 }, { dbToGain (to), 1.0 }, { dbToGain (from), back } });
    Samples a = x; const auto o = r.run (a, a, nullptr, 1); const size_t u0 = at (1.5), d0 = at (2.5); const double low = o.shown[u0 - 1], high = o.shown[d0 - 1], rest = o.shown.back();
    size_t u = u0, d = d0; while (u < d0 && o.shown[u] < low + 0.63 * (high - low)) ++u; while (d < o.shown.size() && o.shown[d] > high - 0.63 * (high - rest)) ++d;
    return { 1000.0 * (double) (u - u0) / kFs, 1000.0 * (double) (d - d0) / kFs };
}
double worstBetweenHarmonics (const std::string& id, double hz, double dbfs)
{
    // A tone at a prime multiple of 48000 / 16384 Hz; what stands beside its harmonics has been folded there.
    constexpr int n = 16384; int k = (int) std::lround (hz * n / kFs); const auto prime = [] (int v) { for (int q = 2; q * q <= v; ++q) if (v % q == 0) return false; return true; }; while (! prime (k)) ++k;
    Rig r = rig (id, {}); const Samples x = sine (k * kFs / n, dbToGain (dbfs), 2.0); const auto y = r.run (x).l; const double own = level (y, k * kFs / n, 1.6, 1.6 + n / kFs); double most = 0.0;
    for (int h = 1; h < 60; ++h) { int b = (h * k) % n; if (b > n / 2) b = n - b; if (h * k < n / 2 || b % k == 0) continue; most = std::max (most, level (y, b * kFs / n, 1.6, 1.6 + n / kFs)); }
    return db (most / own);
}

void deepRiver()
{
    section ("Origin Effects Cali76 Compact Bass: figures of the manual");
    const Knobs k { { "dry", 0 }, { "hpf", 0 }, { "times", 3 } };
    for (double ratio : { 0.0, 10.0 })
    {
        // Twice the input where some 10 dB are taken away.
        double in = -40.0; while (in < 0.0 && tone ("deep-river", with (k, { { "ratio", ratio } }), 440, in).down < 8.0) in += 1.0;
        const double more = tone ("deep-river", with (k, { { "ratio", ratio } }), 440, in + 6.0206).out - tone ("deep-river", with (k, { { "ratio", ratio } }), 440, in).out;
        close (ratio < 5 ? "twice the input gives, per cent more (the manual says 19)" : "  with Ratio at the right (3.5)", 100.0 * (dbToGain (more) - 1.0), ratio < 5 ? 19.0 : 3.5, ratio < 5 ? 3.0 : 1.2);
    }
    within ("most it can take away, dB (38)", tone ("deep-river", with (k, { { "in", 10 }, { "ratio", 10 } }), 440, 0.0).down, 30.0, 38.2);
    within ("threshold moves up with the ratio, dB", [&] { const auto start = [&] (double q) { double in = -50; while (in < 0 && tone ("deep-river", with (k, { { "ratio", q } }), 440, in).down < 1.0) in += 0.5; return in; }; return start (10) - start (0); }(), 0.5, 10.0);
    const auto left = times ("deep-river", with (k, { { "times", 0 }, { "in", 7 } }), 5000, -40, -30), right = times ("deep-river", with (k, { { "times", 10 }, { "in", 7 } }), 5000, -40, -30);
    within ("Att/Rel clockwise grips later, times", right.first / left.first, 4.0, 60.0); within ("  and lets go sooner, times", left.second / right.second, 6.0, 30.0);
    within ("HPF at the right: a low B is pressed less than with it at the left, dB", tone ("deep-river", with (k, { { "hpf", 0 } }), 31, -14).down - tone ("deep-river", with (k, { { "hpf", 10 } }), 31, -14).down, 5.0, 20.0);
    within ("  and a slapped 2 kHz as before, dB", tone ("deep-river", with (k, { { "hpf", 0 } }), 2000, -14).down - tone ("deep-river", with (k, { { "hpf", 10 } }), 2000, -14).down, -0.5, 1.5);
    within ("low B against the A three octaves up, soft, dB", gain ("deep-river", {}, 31, -50) - gain ("deep-river", {}, 220, -50), -0.5, 0.2);
    { Rig a = rig ("deep-river", { { "out", 0 }, { "dry", 8 } }); const auto y = a.run (sine (110, 0.3, 1.0)).l; within ("Dry alone goes through one transistor, % of distortion", 100 * thd (y, 110, 0.5, 1.0), 0.0, 0.2); }
    within ("9 volts run out sooner than 18, % of distortion more", [] { const auto bent = [] (double s) { Rig r = rig ("deep-river", { { "dry", 0 }, { "in", 10 }, { "supply", s } }); return 100 * thd (r.run (sine (220, 0.5, 1.2)).l, 220, 0.7, 1.2); }; return bent (0) - bent (1); }(), 1.0, 60.0);
}

void fourRungs()
{
    section ("MXR M87: figures of the maker's sheet");
    const Knobs open { { "input", 10 }, { "output", 10 } };
    close ("most gain, dB (31)", gain ("four-rungs", open, 440, -70), 31.0, 0.6);
    within ("20 Hz and 20 kHz against 1 kHz, dB (within 1)", std::max (std::abs (gain ("four-rungs", {}, 20, -50) - gain ("four-rungs", {}, 1000, -50)), std::abs (gain ("four-rungs", {}, 19999, -50) - gain ("four-rungs", {}, 1000, -50))), 0.0, 1.0);
    { Rig r = rig ("four-rungs", open); within ("9.2 dBV at the most, dBFS of peak with the ripple of the filters behind it", db (peak (r.run (sine (440, 1.0, 1.0)).l)), -3.0, 0.7); }
    constexpr double ratio[] { 4, 8, 12, 20 };
    for (int s = 0; s < 4; ++s)
    {
        const Knobs k { { "input", 7 }, { "ratio", (double) s } }; double in = -45; while (in < 0 && tone ("four-rungs", k, 440, in).down < 9.0) in += 1.0;
        const double a = tone ("four-rungs", k, 440, in - 1).out, b = tone ("four-rungs", k, 440, in + 1).out; share ("ratio " + std::to_string ((int) ratio[s]) + ", at some 10 dB", 2.0 / (b - a), ratio[s], 0.2);
    }
    { Rig r = rig ("four-rungs", { { "release", 0 } }); double worst = 0; for (double hz : { 50.0, 440.0, 2000.0 }) { r.fx->reset(); const auto y = r.run (sine (hz, dbToGain (5.0), 2.0)).l; worst = std::max (worst, 100 * thd (y, hz, 1.0, 2.0)); } within ("distortion with 20 dB taken and the slowest release, % (under 0.5)", worst, 0.0, 0.5); within ("  how much it took", r.fx->readout (0), 18.0, 24.0); }
    const Knobs hard { { "input", 10 } };
    const auto slow = times ("four-rungs", with (hard, { { "attack", 0 }, { "release", 0 } }), 10000, -32, -22), quick = times ("four-rungs", with (hard, { { "attack", 10 }, { "release", 10 } }), 10000, -32, -22);
    within ("attack at the left, ms (0.8)", slow.first, 0.4, 1.0); within ("  at the right (0.02; a wave of 10 kHz is as long as five of them)", quick.first, 0.0, 0.11); within ("release at the left, ms (1100)", slow.second, 700, 1300); within ("  at the right (50)", quick.second, 30, 65);
    {
        // The dead way of the gate: the first stroke after a rest finds it empty, the second does not.
        Rig r = rig ("four-rungs", { { "input", 7 }, { "attack", 0 }, { "release", 3 } }); Samples x = silence (1.0); const Samples s = sine (3000, 0.3, 0.05), g = silence (0.45); for (int k = 0; k < 2; ++k) { x.insert (x.end(), s.begin(), s.end()); x.insert (x.end(), g.begin(), g.end()); }
        const auto y = r.run (x).l; within ("first stroke after a rest gets through louder than the next, dB in the first 0.4 ms", db (rms (y, 1.0, 1.0004) / rms (y, 1.5, 1.5004)), 0.3, 20.0);
    }
    within ("low B against 220 Hz, soft, dB", gain ("four-rungs", {}, 31, -50) - gain ("four-rungs", {}, 220, -50), -0.5, 0.2);
}

// The filters and the last amplifier of the drawing once more, solved as complex numbers.
Cx onPaper (double hz, double knob, bool active)
{
    const Cx s (0.0, 2.0 * kPi * hz); const auto z = [&s] (double farads) { return 1.0 / (s * farads); }; const auto par = [] (Cx a, Cx b) { return a * b / (a + b); };
    // A follower with one point fed back: series part into a point, from there one part to the output and one into the input, which hangs on a last one.
    const auto section2 = [] (Cx a, Cx back, Cx b, Cx foot) { return 1.0 / (1.0 + a / foot + b / foot + a * b / (back * foot) - a / back + a * (b + foot) / (back * foot) - a * b / (back * foot)); };
    // High pass: 22n, 6.8k to ground, 22n, 2.7k back, 22n, 47k to ground. Thevenin of the first two in front of the second section.
    const Cx hp = [&] { const Cx c = z (22e-9); const Cx e = 6.8e3 / (6.8e3 + c), r = par (c, Cx (6.8e3)); return e * section2 (r + c, 2.7e3, c, 47e3); }() * section2 (z (100e-9), 1.5e3, z (100e-9), 3.3e3);
    const Cx lp = [&] { const Cx c = z (22e-9); const Cx e = c / (10e3 + c), r = par (c, Cx (10e3)); return e * section2 (r + 10e3, z (68e-9), 10e3, z (3.3e-9)); }() * section2 (3.3e3, z (100e-9), 3.3e3, z (47e-9));
    const double p = 0.1 * knob, r1 = 100e3 * p + 1, low = 100e3 * (1 - p) + 1, r2 = low * 47e3 / (low + 47e3); const Cx leg = r2 + 10e3 + z (100e-9), down = par (leg, Cx (94e3)), wiper = down / (down + r1);
    const Cx back = 1.0 / (1e-6 + wiper / 94e3 + s * 22e-12);
    const double in = active ? 100e3 : 100e3 * 47e3 / 147e3, out = active ? 100.0 / 102.2 : (1.0 / 1.01) / (2.2 + 1.0 / 1.01);
    return 100e3 / in * 0.5 * (hp + lp) * s * 220e-9 * 49.6e3 / (1.0 + s * 220e-9 * 49.6e3) / 49.6e3 * back * out;
}

void partedStrings()
{
    section ("EBS MultiComp: the drawing once more on paper, and the manual");
    double worst = 0; for (double knob : { 0.0, 5.0, 10.0 }) for (int input : { 0, 1 }) for (double hz : { 60.0, 125.0, 400.0, 710.0, 1300.0, 4000.0 }) { const double got = gain ("parted-strings", { { "amount", 0 }, { "gain", knob }, { "input", (double) input } }, hz, -60); worst = std::max (worst, std::abs (got - db (std::abs (onPaper (hz, knob, input == 0))))); }
    within ("36 points of the response without compression, largest difference in dB", worst, 0.0, 0.25);
    within ("Gain from end to end, dB (0 to 15)", gain ("parted-strings", { { "amount", 0 }, { "gain", 10 } }, 1000, -60) - gain ("parted-strings", { { "amount", 0 }, { "gain", 0 } }, 1000, -60), 14.0, 17.0);
    within ("Comp/Limit at the left is 1:1, dB taken from a loud note", tone ("parted-strings", { { "amount", 0 } }, 110, -18).down, 0.0, 0.05);
    { const Knobs k { { "amount", 10 } }; within ("  at the right, dB in for each dB out (5)", 18.0 / (tone ("parted-strings", k, 110, -12).out - tone ("parted-strings", k, 110, -30).out), 4.0, 9.0); }
    const Knobs both { { "mode", 1 }, { "amount", 6 } };
    // A loud low note over a soft high one.
    const auto high = [&] (double mode, double lowDb) { Rig r = rig ("parted-strings", with (both, { { "mode", mode } })); const auto y = r.run (sum (sine (82, dbToGain (lowDb), 2.0), sine (2500, dbToGain (-46), 2.0))).l; return db (level (y, 2500, 1.4, 2.0)); };
    within ("Normal: a loud low note pushes a soft high one down, dB", high (0, -60) - high (0, -12), 6.0, 30.0); within ("MultiBand: hardly, dB; the transistor in front of the filter still feels it", high (1, -60) - high (1, -12), -1.0, 5.0);
    within ("a trimmer at the left lets its band alone, dB taken", tone ("parted-strings", with (both, { { "lows", 0 }, { "highs", 0 } }), 82, -14).down, 0.0, 0.1);
    { const auto start = [&] (double trim) { double in = -60; while (in < 0 && tone ("parted-strings", with (both, { { "lows", trim } }), 110, in).down < 1.0) in += 0.25; return in; }; close ("  at the right it hears more than from the factory, dB (6)", start (50) - start (100), 6.0, 0.8); }
    { const auto even = [] (double mode) { Rig r = rig ("parted-strings", { { "mode", mode }, { "amount", 0 }, { "input", 0 } }); const auto y = r.run (sine (220, 0.35, 1.5)).l; return db (level (y, 440, 1.0, 1.5) / level (y, 220, 1.0, 1.5)); }; within ("TubeSim adds the second harmonic, dB more than Normal", even (2) - even (0), 20.0, 200.0); within ("  against the note, dB", even (2), -40.0, -8.0); }
    const auto t = times ("parted-strings", { { "mode", 1 } }, 110, -36, -26); within ("attack, ms (under 10 to 80 %)", t.first, 1.0, 10.0); within ("release, ms (typically 100)", t.second, 30.0, 150.0);
    { Rig r = rig ("parted-strings", both); r.run (sine (82, 0.3, 1.0)); const double low = r.fx->readout (1), up = r.fx->readout (2); within ("it says which band it presses: lows over highs, dB", low - up, 3.0, 40.0); }
}

void broadCrossing()
{
    section ("Trace Elliot SMX: figures of the manual, pages 9 and 10");
    const Knobs off { { "lows", 0 }, { "highs", 0 }, { "input", 4 }, { "output", 7.5 } }, low = with (off, { { "balance", 0 } }), high = with (off, { { "balance", 10 } });
    const auto of = [&] (const Knobs& k, double hz) { return gain ("broad-crossing", k, hz, -50); };
    close ("high way at 225 Hz against 2 kHz, dB (3 down)", of (high, 225) - of (high, 2000), -3.0, 0.4); close ("  an octave lower, dB (12 for each octave)", of (high, 56) - of (high, 112), -11.9, 0.5);
    close ("low way at 900 Hz against 100 Hz, dB (3 down)", of (low, 900) - of (low, 100), -3.0, 0.4);
    { double hz = 200; while (hz < 900 && of (high, hz) < of (low, hz)) hz += 5; close ("where both are equally loud, Hz (350)", hz, 350, 12); }
    within ("flat with EQ Balance in the middle but for the lift between the two, dB at 100 Hz against 3 kHz", of (off, 100) - of (off, 3000), -1.0, 1.0); within ("  the lift, dB", of (off, 450) - of (off, 100), 0.0, 2.0);
    const Knobs lows = with (low, { { "lows", 10 } }), highs = with (high, { { "highs", 10 } });
    close ("Low Compression at the right, dB in for each dB out (8)", 12.0 / (tone ("broad-crossing", lows, 100, -6).out - tone ("broad-crossing", lows, 100, -18).out), 8.0, 0.8); close ("High Compression (8)", 12.0 / (tone ("broad-crossing", highs, 2000, -6).out - tone ("broad-crossing", highs, 2000, -18).out), 8.0, 0.8);
    // 600 mV of effective value are 14.2 dB below full scale. Input at 4 is unity.
    close ("at the nominal level Compression does not change the loudness, lows, dB", tone ("broad-crossing", lows, 100, -14.2).out - tone ("broad-crossing", low, 100, -14.2).out, 0.0, 1.5); close ("  highs, dB", tone ("broad-crossing", highs, 2000, -14.2).out - tone ("broad-crossing", high, 2000, -14.2).out, 0.0, 1.5);
    within ("a soft note comes up with it, dB", tone ("broad-crossing", highs, 2000, -60).out - tone ("broad-crossing", high, 2000, -60).out, 15.0, 26.0);
    const auto l = times ("broad-crossing", lows, 200, -30, -20), h = times ("broad-crossing", highs, 3000, -30, -20); close ("lows: attack, ms (22)", l.first, 22, 5); close ("  decay (122)", l.second, 122, 25); close ("highs: attack, ms (1)", h.first, 1.2, 0.7); close ("  decay (70)", h.second, 70, 12);
    within ("the second foot switch takes the compression of the highs out, dB", tone ("broad-crossing", highs, 2000, -14).down - tone ("broad-crossing", with (highs, { { "highon", 0 } }), 2000, -14).down, 5.0, 30.0);
    within ("low B against 100 Hz, dB", of (off, 31) - of (off, 100), -2.5, 0.3);
}

void all()
{
    section ("All six: knobs, folding, rough treatment, neighbours");
    const std::vector<std::string> ids { "deep-river", "four-rungs", "parted-strings", "broad-crossing" };
    for (const auto& id : ids)
    {
        // Every control from end to end changes a phrase, soft or hard, by something one can measure.
        const auto phrase = [] (Rig& r) { std::vector<double> v; for (double a : { 0.02, 0.5 }) { r.fx->reset(); Samples x = silence (0.9); for (double hz : { 41.0, 110.0, 660.0, 2600.0 }) for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, u = std::fmod (t, 0.3); x[i] += (float) (0.3 * a * std::exp (-6 * u) * std::sin (2 * kPi * hz * t)); } const auto y = r.run (x).l; for (int k = 0; k < 9; ++k) v.push_back (db (rms (y, 0.1 * k, 0.1 * k + 0.02) + 1e-5)), v.push_back (db (rms (y, 0.1 * k + 0.02, 0.1 * k + 0.1) + 1e-5)); for (double hz : { 41.0, 82.0, 110.0, 220.0, 660.0, 1320.0, 2600.0 }) v.push_back (db (level (y, hz, 0.3, 0.9) + 1e-5)); } return v; };
        double least = 1e9; std::string which; const auto info = registry().find ("dynamics." + id)->info;
        for (const auto& p : info.params) { const Knobs base = id == "deep-river" && p.id == "supply" ? Knobs { { "in", 9 } } : Knobs {}; Rig a = rig (id, with (base, { { p.id.c_str(), p.min } })), b = rig (id, with (base, { { p.id.c_str(), p.max } })); const auto x = phrase (a), y = phrase (b); double s = 0; for (size_t i = 0; i < x.size(); ++i) s = std::max (s, std::abs (x[i] - y[i])); if (s < least) { least = s; which = p.name; } }
        within (id + ": the control that does least, " + which + ", dB at the most", least, 0.5, 200.0);
        within ("  what folds back from 1 kHz at -20 dBFS, dB", worstBetweenHarmonics (id, 1000, -20), -400.0, -60.0);
        {
            Rig r = rig (id, {}); for (const auto& p : info.params) if (p.unit != Unit::choice && p.unit != Unit::onOff && p.id != "lows" && p.id != "highs") r.set (p.id, p.max); r.fx->reset(); Samples x = silence (9.0); for (size_t i = 0; i < at (0.5); ++i) x[i] = (i / 37) % 2 ? 10.0f : -10.0f; x[at (0.6)] = 100.0f; const auto y = r.run (x).l;
            double top = 0; bool fine = true; for (float v : y) { fine = fine && std::isfinite (v); top = std::max (top, (double) std::abs (v)); } yes ("  a square 20 dB over full scale stays finite", fine); within ("  its loudest, of full scale", top, 0.01, 40.0); within ("  and long after it, dBFS", db (peak (y, 8.5)), -400.0, -90.0);
        }
    }
    const auto look = [] (const std::string& id) { std::vector<double> v; Rig r ("dynamics." + id); for (double l : { -36.0, -24.0, -12.0 }) { double mean = 0; std::vector<double> band; for (double hz : { 41.0, 82.0, 164.0, 330.0, 700.0, 1500.0, 4000.0 }) { r.fx->reset(); const auto y = r.run (sine (hz, dbToGain (l), 0.8)).l; band.push_back (db (rms (y, 0.5, 0.8)) - l); mean += band.back() / 7; if (hz == 164.0) for (int h = 2; h < 6; ++h) v.push_back (std::max (-60.0, db (level (y, h * hz, 0.5, 0.8) / level (y, hz, 0.5, 0.8)))); } v.push_back (mean); for (double b : band) v.push_back (b - mean); } for (size_t k : { size_t (0), v.size() / 3, 2 * v.size() / 3 }) (void) k; return v; };
    std::vector<std::pair<std::string, std::vector<double>>> seen; for (const auto& id : ids) seen.push_back ({ id, look (id) }); for (const char* o : { "fet-parallel", "fet-limiter", "fet-limiter-stereo", "low-control", "opto-bass", "register-bass", "rms-vca", "three-band", "clean-comp", "bus-vca" }) seen.push_back ({ o, look (o) });
    for (size_t i = 0; i < ids.size(); ++i) { double least = 1e9; std::string who; for (size_t j = 0; j < seen.size(); ++j) if (j != i) { double s = 0; for (size_t k = 0; k < seen[i].second.size(); ++k) s += std::abs (seen[i].second[k] - seen[j].second[k]) / (double) seen[i].second.size(); if (s < least) { least = s; who = seen[j].first; } } within (ids[i] + ": nearest is " + who + ", dB in the mean", least, 0.3, 60.0); }
}
} // namespace

int main() { deepRiver(); fourRungs(); partedStrings(); broadCrossing(); all(); return finish(); }
