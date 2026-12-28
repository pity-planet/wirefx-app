// The dbx 165A against the figures of its service manual, the Keeley Bassist against its sheet, the FMR RNC 1773 against what is published and what
// reviewers saw; for each of them what is its own here; and how far the course of its gain is from the compressors next to it.
#include "DynamicsTestTools.h"

#include <algorithm>
#include <functional>

using namespace dyntest;

namespace
{
using Knobs = std::vector<std::pair<const char*, double>>;
Rig rig (const char* id, const Knobs& k) { Rig r (std::string ("dynamics.") + id); for (const auto& [n, v] : k) r.set (n, v); r.fx->reset(); return r; }
double gain (const char* id, const Knobs& k, double hz, double dbfs) { Rig r = rig (id, k); return db (level (r.run (sine (hz, dbToGain (dbfs), 1.6)).l, hz, 1.1, 1.6)) - dbfs; }
Knobs with (Knobs a, const Knobs& b) { for (const auto& x : b) { bool there = false; for (auto& y : a) if (std::string (y.first) == x.first) { y.second = x.second; there = true; } if (! there) a.push_back (x); } return a; }
struct Told { double out, down, second, third; };
Told tone (const char* id, const Knobs& k, double hz, double dbfs, double seconds = 1.6)
{
    Rig r = rig (id, k); const auto y = r.run (sine (hz, dbToGain (dbfs), seconds)).l; const double a = seconds - 0.5, h = level (y, hz, a, seconds);
    return { db (h), (double) r.fx->readout (0), 100.0 * level (y, 2 * hz, a, seconds) / h, 100.0 * level (y, 3 * hz, a, seconds) / h };
}
// Milliseconds to 63 % of the way after a jump up, and after the jump back.
std::pair<double, double> times (const char* id, const Knobs& k, double hz, double from, double to, double back = 5.0)
{
    Rig r = rig (id, k); const auto o = r.run (steps (hz, { { dbToGain (from), 1.0 }, { dbToGain (to), 0.8 }, { dbToGain (from), back } }), steps (hz, { { dbToGain (from), 1.0 }, { dbToGain (to), 0.8 }, { dbToGain (from), back } }), nullptr, 1);
    const size_t u0 = at (1.0), d0 = at (1.8); const double low = o.shown[u0 - 1], high = o.shown[d0 - 1], rest = o.shown.back();
    size_t u = u0, d = d0; while (u < d0 && o.shown[u] < low + 0.63 * (high - low)) ++u; while (d < o.shown.size() && o.shown[d] > high - 0.63 * (high - rest)) ++d;
    return { 1000.0 * (double) (u - u0) / kFs, 1000.0 * (double) (d - d0) / kFs };
}
double betweenHarmonics (const char* id, double hz, double dbfs)
{
    constexpr int n = 16384; int k = (int) std::lround (hz * n / kFs); const auto prime = [] (int v) { for (int q = 2; q * q <= v; ++q) if (v % q == 0) return false; return true; }; while (! prime (k)) ++k;
    Rig r = rig (id, {}); const auto y = r.run (sine (k * kFs / n, dbToGain (dbfs), 2.0)).l; const double own = level (y, k * kFs / n, 1.6, 1.6 + n / kFs); double most = 0.0;
    for (int h = 1; h < 60; ++h) { int b = (h * k) % n; if (b > n / 2) b = n - b; if (h * k < n / 2 || b % k == 0) continue; most = std::max (most, level (y, b * kFs / n, 1.6, 1.6 + n / kFs)); }
    return db (most / own);
}
void anyInput (const char* id)
{
    Rig r (std::string ("dynamics.") + id); bool fine = true; Samples x = silence (0.6); for (size_t i = 0; i < x.size(); ++i) x[i] = i % 977 < 400 ? (i % 2 ? 40.0f : -40.0f) : (i % 1013 == 0 ? 1.0e6f : 0.0f);
    for (float s : r.run (x).l) fine = fine && std::isfinite (s); yes ("finite for an input a player could never make", fine); const auto y = r.run (silence (6.0)).l; within ("  and silent six seconds after it, dBFS", db (peak (y, 5.0)), -400.0, -100.0);
}

void stopLine()
{
    section ("dbx 165A: service manual, pages 3 to 6, 10 and 12 to 18");
    constexpr double kFull = 12.0, kVolt = 2.2;                                         // dBu at digital full scale; dBu of one volt
    const Knobs open { { "output", 0 }, { "stop", 24 } }, all = with (open, { { "compression", 100 }, { "auto", 1 } });
    close ("threshold is where 6 dB are taken at infinity to one", tone ("stop-line", with (all, { { "threshold", -20 } }), 5000, -20 - kFull).down, 6.0, 0.15);
    close ("  and the output ends 5 dB below it, dBu", tone ("stop-line", with (all, { { "threshold", -20 } }), 5000, 20 - kFull).out + kFull, -25.0, 0.15);
    within ("  a little less is taken there at 4 to 1", tone ("stop-line", with (all, { { "threshold", -20 }, { "compression", 75 } }), 5000, -20 - kFull).down, 4.2, 4.8);
    const Knobs deep = with (all, { { "threshold", -40 } });
    close ("5.8: 4 to 1, from 1 to 10 V the output rises by 5 dB", tone ("stop-line", with (deep, { { "compression", 75 } }), 1000, 20 + kVolt - kFull).out - tone ("stop-line", with (deep, { { "compression", 75 } }), 1000, kVolt - kFull).out, 5.0, 0.3);
    close ("5.10: infinity to one, by no more than 0.5", tone ("stop-line", deep, 1000, 20 + kVolt - kFull).out - tone ("stop-line", deep, 1000, kVolt - kFull).out, 0.0, 0.5);
    for (const auto& [jump, want] : std::vector<std::pair<double, double>> { { 10, 15 }, { 20, 5 }, { 30, 3 } }) share ("Auto, ms for " + std::to_string ((int) jump) + " dB", times ("stop-line", deep, 5000, -45, -45 + jump, 2.0).first, want, jump == 20 ? 0.5 : 0.2);
    { Rig r = rig ("stop-line", deep); const auto x = steps (5000, { { dbToGain (-5), 1.0 }, { dbToGain (-45), 1.0 } }); const auto o = r.run (x, x, nullptr, 1); share ("  and back, dB per second (120)", (o.shown[at (1.05)] - o.shown[at (1.15)]) / 0.1, 120.0, 0.05); }
    const Knobs hand = with (deep, { { "auto", 0 } });
    for (const auto& [mark, rate] : std::vector<std::pair<double, double>> { { 0, 4000 }, { 2.5, 1000 }, { 5, 400 }, { 7.5, 100 }, { 10, 10 } }) { Rig r = rig ("stop-line", with (hand, { { "release", mark } })); const auto x = steps (5000, { { dbToGain (-5), 0.6 }, { dbToGain (-45), 1.0 } }); const auto o = r.run (x, x, nullptr, 1); const double span = std::min (0.5, 16.0 / rate), from = 0.601; share ("Release at mark " + std::to_string ((int) rate) + ", dB per second", (o.shown[at (from)] - o.shown[at (from + span)]) / span, rate, 0.05); }
    for (const auto& [mark, rate] : std::vector<std::pair<double, double>> { { 5, 40 }, { 7.5, 10 }, { 10, 1 } }) { Rig r = rig ("stop-line", with (hand, { { "attack", mark } })); const auto x = steps (5000, { { dbToGain (-45), 0.6 }, { dbToGain (-5), 0.4 } }); const auto o = r.run (x, x, nullptr, 1); const double half = 20.0 / rate; size_t a = at (0.6), b = a; const double low = o.shown[a - 1]; while (o.shown[a] < low + 8) ++a; while (o.shown[b] < low + 28) ++b; share ("Attack at mark " + std::to_string ((int) rate) + ", dB per ms", 20.0 / (1000.0 * (double) (b - a) / kFs), rate, half < 1.0 ? 0.1 : 0.05); }
    // 3.4 and 3.6: 100 Hz at the detector, 6 mV for each dB.
    const auto ripple = [&] (double automatic) { Rig r = rig ("stop-line", with (hand, { { "attack", 0 }, { "release", 0 }, { "auto", automatic } })); const auto x = sine (100, dbToGain (-10), 1.0); const auto o = r.run (x, x, nullptr, 1); double a = 1e9, b = -1e9; for (size_t i = at (0.8); i < o.shown.size(); ++i) { a = std::min (a, (double) o.shown[i]); b = std::max (b, (double) o.shown[i]); } return 6.0 * (b - a); };
    within ("3.4: ripple of 100 Hz in Manual, behind the slow stage, mV (about 80 before it)", ripple (0), 45.0, 85.0); within ("3.6: in Auto, mV (3 at the most)", ripple (1), 0.0, 3.0);
    const auto sheet = tone ("stop-line", with (open, { { "threshold", -10 }, { "compression", 100 }, { "auto", 1 }, { "output", 9 } }), 1000, -kFull), centred = tone ("stop-line", with (open, { { "threshold", -10 }, { "compression", 100 }, { "auto", 0 }, { "attack", 5 }, { "release", 5 }, { "output", 9 } }), 1000, -kFull);
    close ("second harmonic, % (0.05)", sheet.second, 0.05, 0.015); within ("third in Auto, % (0.2)", sheet.third, 0.0, 0.3); within ("third in Manual, both dials in the middle, % (0.2)", centred.third, 0.08, 0.45);
    const Knobs line { { "compression", 0 }, { "output", 0 }, { "stop", 0 } };
    const auto stopped = [&] (double dbu, double stop) { Rig r = rig ("stop-line", with (line, { { "stop", stop } })); const auto y = r.run (sine (1000, dbToGain (dbu - kFull), 1.0)).l; return 20.0 * std::log10 (rms (y, 0.5, 1.0) * 4.3629); };
    within ("10.7: 0.775 V into a stop of 0, second harmonic, % (0.1)", tone ("stop-line", line, 1000, -kFull).second, 0.06, 0.22);
    close ("10.9: 10 dB over a volt into it, dB over a volt behind it", stopped (10 + kVolt, 0), 3.0, 1.0);
    within ("10.12: nothing of it is seen with Stop Level at 13, % of third", tone ("stop-line", with (line, { { "stop", 13 } }), 1000, 10 + kVolt - kFull).third, 0.0, 0.5); within ("  at 7 it is", tone ("stop-line", with (line, { { "stop", 7 } }), 1000, 10 + kVolt - kFull).third, 2.0, 15.0);
    within ("11.1: the output amplifier ends at, dBu (23 or more)", [&] { double in = 15; while (in < 30 && tone ("stop-line", with (line, { { "stop", 24 } }), 1000, in - kFull, 0.9).third < 0.3) in += 0.25; return in; }(), 22.5, 25.0);
    for (double hz : { 20.0, 20000.0 }) within (hz < 100 ? "20 Hz against 1 kHz, dB (+0, -1)" : "20 kHz", tone ("stop-line", line, hz, -40).out - tone ("stop-line", line, 1000, -40).out, -1.0, 0.05);
    {
        // The coupler: what is played left holds the right side down as well.
        const auto side = [&] (double link) { Rig r = rig ("stop-line", with (hand, { { "link", link } })); const auto o = r.run (sine (1000, 0.3, 1.0), sine (700, 0.003, 1.0)); return db (level (o.r, 700, 0.5, 1.0) / 0.003); }; within ("a quiet right side goes down with a loud left one, dB", side (0) - side (1), 25.0, 45.0);
    }
    {
        Rig r = rig ("stop-line", hand); const Samples key = sine (300, 0.5, 1.0), quiet = sine (1000, 0.001, 1.0), nothing = silence (1.0); const auto held = r.run (quiet, quiet, &key); r.fx->reset(); const auto left = r.run (sine (1000, 0.3, 1.0), sine (1000, 0.3, 1.0), &nothing);
        within ("Detector Input: a loud key holds a quiet signal down, dB", held.shown.back(), 40.0, 60.0); within ("  and a silent one lets a loud signal go", left.shown.back(), 0.0, 0.1);
    }
    within ("what stands between the harmonics of 1 kHz, dB", betweenHarmonics ("stop-line", 1000, -18), -300.0, -60.0);
    // Ours: in Auto the way back hears whether the string rings or was stopped.
    {
        const auto fall = [&] (double perSecond) { Rig r = rig ("stop-line", deep); Samples x = sine (1000, dbToGain (-5), 1.6); for (size_t i = at (0.6); i < x.size(); ++i) x[i] *= (float) dbToGain (-perSecond * ((double) (i - at (0.6)) / kFs)); const auto o = r.run (x, x, nullptr, 1); return (o.shown[at (0.7)] - o.shown[at (0.8)]) / 0.1; };
        within ("Auto: a note that dies by 40 dB in a second takes its grip along, dB per second", fall (40), 0.5, 4.0); within ("  one that is stopped lets it go", fall (4000), 100.0, 125.0);
        Rig r = rig ("stop-line", deep); const auto x = steps (1000, { { dbToGain (-5), 0.6 }, { dbToGain (-60), 1.0 } }); const auto o = r.run (x, x, nullptr, 1); within ("  and the last third goes without haste, dB per second", (o.shown[at (1.2)] - o.shown[at (1.4)]) / 0.2, 4.5, 5.5);
    }
    // Ours: behind a hard stroke PeakStop holds the note down, the compressor stands still with it, and then the note swells back.
    {
        Rig r = rig ("stop-line", line); const auto x = steps (200, { { 0.01, 0.2 }, { dbToGain (0.0), 1.0 }, { dbToGain (-20.0), 0.4 } }); const auto o = r.run (x, x, nullptr, 1);
        within ("PeakStop: dB it holds behind the first waves", o.shown[at (0.215)], 4.7, 6.0); within ("  a tenth of a second later still", o.shown[at (0.300)] - o.shown[at (0.215)], -0.1, 0.1); within ("  what goes on standing over the stop keeps", o.shown[at (1.1)], 1.7, 2.1); within ("  and nothing four tenths of a second behind it", o.shown[at (1.59)], 0.0, 0.1);
        Rig q = rig ("stop-line", { { "threshold", -20 }, { "attack", 9 }, { "release", 2.5 }, { "output", 10 }, { "stop", 0 } }); const auto y = steps (1000, { { 0.01, 0.2 }, { dbToGain (-6.0), 0.05 }, { 0.001, 0.5 } }); const auto h = q.run (y, y, nullptr, 1);
        within ("  the compressor stands still as long as the hold, dB", h.shown[at (0.249)] - h.shown[at (0.295)], -0.1, 0.3); within ("  and lets go behind it", h.shown[at (0.60)], 0.0, 0.1);
    }
    anyInput ("stop-line");
}

void stillEngine()
{
    section ("Keeley Bassist: figures of the maker's sheet");
    const Knobs wall { { "ratio", 10 }, { "threshold", -28 } }; // full scale is 12 dBu
    for (const auto& [jump, want] : { std::pair { 10.0, 15.0 }, std::pair { 20.0, 5.0 }, std::pair { 30.0, 3.0 } }) share ("grip of " + std::to_string ((int) jump) + " dB, ms (" + std::to_string ((int) want) + ")", times ("still-engine", wall, 1000, -40, -40 + jump).first, want, 0.4);
    {
        Rig r = rig ("still-engine", wall); Samples x = steps (1000, { { dbToGain (-40), 1.0 }, { dbToGain (-5), 1.0 }, { dbToGain (-60), 1.0 } }); const auto o = r.run (x, x, nullptr, 1); const auto when = [&] (double left) { size_t i = at (2.0); while (i < o.shown.size() && o.shown[i] > left) ++i; return 1000.0 * (double) (i - at (2.0)) / kFs; };
        close ("way back for 10 dB, ms (80)", when (o.shown[at (2.0) - 1] - 20) - when (o.shown[at (2.0) - 1] - 10), 80.0, 4.0);
    }
    const auto slope = [] (double q) { const Knobs k { { "ratio", q }, { "threshold", -20 } }; return 12.0 / (tone ("still-engine", k, 440, -8).out - tone ("still-engine", k, 440, -20).out); };
    close ("Ratio in the middle", slope (5), 2.0, 0.05); close ("  at three quarters", slope (7.5), 4.0, 0.15); within ("  at the right: a wall", slope (10), 50.0, 1.0e12); close ("  at the left", slope (0), 1.0, 0.01);
    { Rig r = rig ("still-engine", { { "ratio", 0 }, { "gain", 0 } }); within ("distortion, % (0.1)", 100 * thd (r.run (sine (440, 0.3, 1.0)).l, 440, 0.5, 1.0), 0.0, 0.1); }
    within ("knee: half a dB below the threshold nothing much happens, dB", tone ("still-engine", { { "ratio", 10 }, { "threshold", -20 } }, 440, -32.5).down, 0.0, 0.1);
    within ("low B against 220 Hz, soft, dB", gain ("still-engine", {}, 31, -50) - gain ("still-engine", {}, 220, -50), -0.2, 0.05);
    // Ours: the ear above the body, and the play on the way back.
    const Knobs low { { "ratio", 10 }, { "threshold", -28 } };
    within ("a low B counts less than a middle note, dB", tone ("still-engine", low, 1000, -20).down - tone ("still-engine", low, 31, -20).down, 7.0, 9.5);
    { Rig r = rig ("still-engine", low); const auto o = r.run (sine (31, dbToGain (-12), 2.0), sine (31, dbToGain (-12), 2.0), nullptr, 1); double a = 1e9, b = -1e9; for (size_t i = at (1.5); i < o.shown.size(); ++i) { a = std::min (a, (double) o.shown[i]); b = std::max (b, (double) o.shown[i]); } within ("  and its wave is not in the gain, dB", b - a, 0.0, 0.25); }
    { Rig r = rig ("still-engine", low); Samples x = sine (440, dbToGain (-12), 2.0); for (size_t i = at (1.0); i < x.size(); ++i) x[i] *= (float) dbToGain (-10.0 * ((double) (i - at (1.0)) / kFs)); const auto o = r.run (x, x, nullptr, 1); within ("a note that has died by 5 dB: the gain has not moved, dB", o.shown[at (0.99)] - o.shown[at (1.5)], -0.01, 0.05); within ("  by 10 dB: it has begun to", o.shown[at (0.99)] - o.shown[at (1.99)], 2.5, 5.0); }
    { Rig r = rig ("still-engine", low); const auto x = steps (440, { { dbToGain (-8), 0.4 }, { dbToGain (-24), 2.6 } }); const auto o = r.run (x, x, nullptr, 1); Rig q = rig ("still-engine", low); const auto y = steps (440, { { dbToGain (-24), 3.0 } }); const auto p = q.run (y, y, nullptr, 1); within ("  a loud note does not weigh on a soft line for good: dB left of it after two seconds", o.shown[at (2.4)] - p.shown[at (2.4)], -0.1, 0.1); }
    close ("most gain, dB (20)", gain ("still-engine", { { "gain", 20 } }, 440, -60), 20.0, 0.1);
    within ("what stands between the harmonics of 1 kHz, dB", betweenHarmonics ("still-engine", 1000, -18), -300.0, -60.0);
    anyInput ("still-engine");
}

void threeFalls()
{
    section ("FMR RNC 1773: what is published, and what reviewers saw");
    const Knobs normal { { "nice", 0 }, { "threshold", -20 }, { "ratio", 25 }, { "gain", 0 }, { "attack", 1 }, { "release", 500 } };
    const auto down = [&] (double nice, double dbu) { return tone ("three-falls", with (normal, { { "nice", nice }, { "release", 60 } }), 440, dbu - 12.0, 4.0).down; };
    share ("Normal, 25:1: 20 dB over the threshold it takes, dB", down (0, 0.0), 19.2, 0.03); within ("  a sharp knee: 1 dB over it, dB", down (0, -19), 0.7, 1.1);
    within ("Super Nice takes less just over the threshold, dB", down (0, -14) - down (1, -14), 1.0, 6.0); within ("  and comes to the same ratio far above, dB out for 6 dB in", 6.0 - (down (1, 12) - down (1, 6)), 0.1, 0.6);
    const auto a = times ("three-falls", with (normal, { { "ratio", 4 } }), 1000, -36, -16), b = times ("three-falls", with (normal, { { "ratio", 4 }, { "nice", 1 } }), 1000, -36, -16, 9.0); within ("Super Nice lets go more slowly, times", b.second / a.second, 1.5, 6.0);
    { Rig r = rig ("three-falls", normal); const auto x = steps (1000, { { dbToGain (-8), 1.0 }, { dbToGain (-60), 1.0 } }); const auto o = r.run (x, x, nullptr, 1); within ("Release of 500 ms: share of the grip that is left after that time", o.shown[at (1.5)] / o.shown[at (0.99)], 0.05, 0.2); } (void) a.first;
    {
        // One gain for both sides: a loud left side pulls a soft right one down.
        Rig r = rig ("three-falls", normal); const auto o = r.run (sine (440, 0.5, 1.0), sine (660, 0.01, 1.0)); Rig q = rig ("three-falls", normal); const auto p = q.run (sine (440, 0.001, 1.0), sine (660, 0.01, 1.0)); within ("both sides share a gain, dB", db (rms (p.r, 0.6, 1.0) / rms (o.r, 0.6, 1.0)), 10.0, 40.0);
    }
    {
        Rig r = rig ("three-falls", normal); const Samples key = sine (100, 0.5, 1.0); const auto o = r.run (sine (440, 0.01, 1.0), sine (440, 0.01, 1.0), &key); within ("the side input steers it, dB", o.shown.back(), 10.0, 40.0);
    }
    { const auto growl = [&] (double release) { Rig r = rig ("three-falls", with (normal, { { "attack", 0.2 }, { "release", release } })); return 100 * thd (r.run (sine (41, 0.4, 2.0)).l, 41, 1.0, 2.0); }; within ("the quickest Release growls on a low E, % of distortion", growl (50), 1.0, 40.0); within ("  a long one does not", growl (3000), 0.0, 0.5); }
    within ("clean below the threshold, % of distortion", [] { Rig r = rig ("three-falls", { { "threshold", 20 } }); return 100 * thd (r.run (sine (440, 0.5, 1.0)).l, 440, 0.5, 1.0); }(), 0.0, 0.002);
    // Ours, Normal: the note goes through for most of the Attack, then the gain drops at once.
    {
        const Knobs k = with (normal, { { "attack", 20 }, { "release", 300 }, { "ratio", 4 } }); Rig r = rig ("three-falls", k); const auto x = steps (1000, { { dbToGain (-40), 0.5 }, { dbToGain (-12), 0.5 }, { dbToGain (-40), 1.5 } }); const auto o = r.run (x, x, nullptr, 1); const double all = o.shown[at (0.99)];
        within ("Normal: share of the grip after 0.7 of the Attack", o.shown[at (0.514)] / all, 0.0, 0.05); within ("  and after 1.2 of it", o.shown[at (0.524)] / all, 0.85, 1.01); within ("Release waits: what is left after 0.3 of it", o.shown[at (1.09)] / all, 0.97, 1.01); within ("  and then goes in a stride: after 0.55 of it", o.shown[at (1.165)] / all, 0.1, 0.5);
    }
    // Ours, Super Nice: they let go one after the other, so the way back begins slowly, where any follower is quickest.
    {
        const Knobs k = with (normal, { { "nice", 1 }, { "ratio", 4 }, { "release", 300 } }); Rig r = rig ("three-falls", k); const auto x = steps (1000, { { dbToGain (-40), 0.5 }, { dbToGain (-8), 1.5 }, { dbToGain (-60), 2.5 } }); const auto o = r.run (x, x, nullptr, 1); const double all = o.shown[at (1.99)];
        const auto when = [&] (double left) { size_t i = at (2.0); while (i < o.shown.size() && o.shown[i] > left * all) ++i; return 1000.0 * (double) (i - at (2.0)) / kFs; };
        within ("Super Nice: share of the time to the middle that the first tenth of the way back takes (a follower has 0.15)", when (0.9) / when (0.5), 0.3, 0.8);
    }
    within ("what stands between the harmonics of 1 kHz, dB", betweenHarmonics ("three-falls", 1000, -18), -300.0, -60.0);
    anyInput ("three-falls");
}

// Every control from end to end changes a phrase, soft or hard, by something one can measure.
void controls()
{
    section ("All three: what the control that does least does");
    for (const char* id : { "stop-line", "three-falls", "still-engine" })
    {
        const auto phrase = [] (Rig& r) { std::vector<double> v; for (double a : { 0.02, 0.5 }) { r.fx->reset(); Samples x = silence (0.9), q = silence (0.9); for (double hz : { 41.0, 110.0, 660.0, 2600.0 }) for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, u = std::fmod (t, 0.3); x[i] += (float) (0.3 * a * std::exp (-6 * u) * std::sin (2 * kPi * hz * t)); q[i] = 0.3f * x[i]; } const auto y = r.run (x, q).r; for (int k = 0; k < 9; ++k) v.push_back (db (rms (y, 0.1 * k, 0.1 * k + 0.02) + 1e-5)), v.push_back (db (rms (y, 0.1 * k + 0.02, 0.1 * k + 0.1) + 1e-5)); } return v; };
        double least = 1e9; std::string which;
        for (const auto& p : registry().find (std::string ("dynamics.") + id)->info.params) { Rig a = rig (id, { { p.id.c_str(), p.min } }), b = rig (id, { { p.id.c_str(), p.max } }); const auto x = phrase (a), y = phrase (b); double s = 0; for (size_t i = 0; i < x.size(); ++i) s = std::max (s, std::abs (x[i] - y[i])); if (s < least) { least = s; which = p.name; } }
        within (std::string (id) + ": " + which + ", dB at the most", least, 0.5, 200.0);
    }
}

// The course of the gain after a hard note, a row of soft plucks behind it: each of the three held against the compressors that come nearest, at the settings
// a search over all their dials has found, and against each other. Under 0.5 dB rms two of them would be the same machine.
void neighbours()
{
    section ("The course of the gain after a hard note, against the nearest setting of the nearest");
    Samples x = silence (3.2); const double soft[] { 110.0, 146.8, 82.4, 196.0, 123.5 };
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, bar = std::fmod (t, 1.6); const bool hard = bar < 0.35; const double u = hard ? bar : std::fmod (bar - 0.35, 0.125), f = hard ? (t < 1.6 ? 82.4 : 146.8) : soft[(int) ((bar - 0.35) / 0.125) % 5], end = hard ? 0.35 : 0.125; double z = 0; for (int h = 1; h < 12; ++h) z += (1 - std::exp (-u / 0.0015)) * (1 - std::exp (-(end - u) / 0.0015)) * std::exp (-(1.5 + 0.9 * h) * u) * std::sin (2 * kPi * f * h * t + h * h) / h; x[i] = (float) (z * (hard ? 0.28 : 0.018)); }
    const auto course = [&] (const char* id, const Knobs& k) { Rig r = rig (id, k); const auto y = r.run (x, x).l; std::vector<double> v; double mean = 0; for (double t = 0; t < 3.19; t += 0.005) if (rms (x, t, t + 0.005) > 8.0e-4) { v.push_back (db (rms (y, t, t + 0.005) + 1.0e-4)); mean += v.back(); } for (double& a : v) a -= mean / (double) v.size(); return v; };
    const auto apart = [] (const std::vector<double>& a, const std::vector<double>& b) { double s = 0; for (size_t i = 0; i < a.size(); ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return std::sqrt (s / (double) a.size()); };
    struct Near { const char* mine; Knobs mineAt; const char* other; Knobs otherAt; };
    const std::vector<Near> list {
        { "stop-line", {}, "four-rungs", { { "output", 3.1 }, { "release", 5.24 }, { "attack", 0 }, { "input", 5.38 }, { "ratio", 1 }, { "mix", 100 } } },
        { "stop-line", {}, "peak-dual-release", { { "threshold", -19 }, { "ratio", 22 }, { "attack", 4.26 }, { "release", 145 }, { "gain", 2.51 }, { "output", 4.84 }, { "link", 0 }, { "mix", 100 } } },
        { "stop-line", {}, "fet-parallel", { { "dry", 0.133 }, { "out", 9.24 }, { "in", 6.23 }, { "ratio", 4.97 }, { "attack", 0 }, { "release", 2.89 }, { "supply", 1 }, { "mix", 100 } } },
        { "stop-line", {}, "deep-river", { { "dry", 0 }, { "out", 7.23 }, { "in", 4.89 }, { "ratio", 10 }, { "times", 2.44 }, { "hpf", 1.63 }, { "supply", 0 } } },
        { "stop-line", {}, "rms-vca", {} },
        { "stop-line", { { "auto", 1 } }, "optical-leveler", { { "peakReduction", 5.49 }, { "gain", 0.0753 }, { "type", 0 }, { "emphasis", 5.4 }, { "mix", 100 }, { "level", 12 } } },
        { "stop-line", { { "auto", 1 } }, "clean-comp", { { "threshold", -19.5 }, { "ratio", 100 }, { "attack", 0.356 }, { "release", 134 }, { "knee", 1.81 }, { "level", -24 }, { "mix", 100 }, { "sidechain", 1 }, { "scHp", 23.2 } } },
        { "stop-line", { { "auto", 1 } }, "deep-river", { { "dry", 5.14 }, { "out", 6.62 }, { "in", 4.75 }, { "ratio", 2.19 }, { "times", 9.5 }, { "hpf", 1.14 }, { "supply", 1 } } },
        { "three-falls", {}, "four-rungs", { { "output", 7.8 }, { "release", 4.71 }, { "attack", 0 }, { "input", 6.18 }, { "ratio", 1 }, { "mix", 100 } } },
        { "three-falls", {}, "clean-comp", { { "threshold", -36.5 }, { "ratio", 2.67 }, { "attack", 15.8 }, { "release", 457 }, { "knee", 0.0968 }, { "level", 23 }, { "mix", 100 }, { "sidechain", 1 }, { "scHp", 152 } } },
        { "three-falls", { { "nice", 0 } }, "clean-comp", { { "threshold", -37.3 }, { "ratio", 55.8 }, { "attack", 16 }, { "release", 1.36 }, { "knee", 0.584 }, { "level", 8.28 }, { "mix", 100 }, { "sidechain", 1 }, { "scHp", 20.5 } } },
        { "three-falls", { { "nice", 0 } }, "peak-dual-release", { { "threshold", -34.6 }, { "ratio", 2.04 }, { "attack", 13.9 }, { "release", 100 }, { "gain", 15 }, { "output", -36.8 }, { "link", 1 }, { "mix", 100 } } },
        { "still-engine", {}, "bus-vca", { { "threshold", -15 }, { "ratio", 1 }, { "attack", 3 }, { "release", 1 }, { "makeup", 18.7 }, { "mix", 100 }, { "scHp", 73.6 } } },
        { "still-engine", {}, "clean-comp", { { "threshold", -32.2 }, { "ratio", 2.76 }, { "attack", 26.9 }, { "release", 72.2 }, { "knee", 0 }, { "level", 23.9 }, { "mix", 100 }, { "sidechain", 1 }, { "scHp", 131 } } },
        { "still-engine", {}, "rms-vca", {} },
        { "three-falls", {}, "still-engine", {} },
        { "stop-line", {}, "still-engine", {} },
    };
    for (const auto& n : list) within (std::string (n.mine) + (n.mineAt.empty() ? "" : " in its other mode") + " and " + n.other + ", dB rms", apart (course (n.mine, n.mineAt), course (n.other, n.otherAt)), 0.6, 20.0);
}
} // namespace

int main() { stopLine(); stillEngine(); threeFalls(); controls(); neighbours(); return finish(); }
