// The Demeter Compulator against its drawing and the data sheet of its cell, the dbx 165A against the figures of its service manual.
#include "DynamicsTestTools.h"

#include <algorithm>
#include <functional>

using namespace dyntest;

namespace
{
using Knobs = std::vector<std::pair<const char*, double>>;
Rig rig (const char* id, const Knobs& k) { Rig r (std::string ("dynamics.") + id); for (const auto& [n, v] : k) r.set (n, v); return r; }
Knobs with (Knobs a, const Knobs& b) { for (const auto& x : b) { bool there = false; for (auto& y : a) if (std::string (y.first) == x.first) { y.second = x.second; there = true; } if (! there) a.push_back (x); } return a; }
struct Told { double out, down, second, third; };
Told tone (const char* id, const Knobs& k, double hz, double dbfs, double seconds = 1.6)
{
    Rig r = rig (id, k); const auto y = r.run (sine (hz, dbToGain (dbfs), seconds)).l; const double a = seconds - 0.5, h = level (y, hz, a, seconds);
    return { db (h), (double) r.fx->readout (0), 100.0 * level (y, 2 * hz, a, seconds) / h, 100.0 * level (y, 3 * hz, a, seconds) / h };
}
// Milliseconds to 63 % of the way after a jump up, and after the jump back.
std::pair<double, double> times (const char* id, const Knobs& k, double hz, double from, double to, double back)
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

void compulator()
{
    section ("Demeter Compulator: the drawing");
    // Below the lamp's threshold everything is straight, and the parts can be worked out by hand.
    double worst = 0.0;
    for (const auto& [trim, leg] : std::vector<std::pair<double, double>> { { 20.0 * std::log10 (1.0 + 10.0 / 10.47), 10.47 }, { 20.0 * std::log10 (1.0 + 10.0 / 1.57), 1.57 }, { 20.0 * std::log10 (1.0 + 10.0 / 0.47), 0.47 } })
        for (double hz : { 31.0, 41.2, 110.0, 1000.0, 9000.0 })
        {
            const double a = hz / 15.9155, b = hz / 7.5788, want = 20.0 * std::log10 ((1.0 + 10.0 / leg) * 20.0 / 21.0 / (1.0 + 10.0e3 * 2.0e-6) * a / std::sqrt (1.0 + a * a) * b / std::sqrt (1.0 + b * b));
            const double at0 = hz > 5000 ? 0.06 : 0.0; worst = std::max (worst, std::abs (tone ("bare-lamp", { { "compress", 0 }, { "volume", 10 }, { "trim", trim } }, hz, -50, 1.2).out + 50 - want) - at0);
        }
    within ("15 points of gain against the parts worked out by hand, dB", worst, 0.0, 0.08);
    // Two diodes hold 1.12 V, the lamp wants some 1.7: the rest divided by 8.7 is the wave at the wiper that makes it glow.
    double in = -60.0; while (in < 0 && tone ("bare-lamp", { { "compress", 10 }, { "volume", 10 } }, 1000, in, 0.9).down < 1.0) in += 0.5;
    within ("Compress at the right: a dB is taken when the op-amp gives, millivolts of peak", 1000.0 * 4.3629 * dbToGain (in + 17.35), 60.0, 95.0);
    within ("most it takes away, dB (the maker says up to 30, with the input it gets)", tone ("bare-lamp", { { "compress", 10 } }, 440, -6).down, 22.0, 30.0);
    const auto ratio = [] (double level) { const Knobs k { { "compress", 3 } }; return 6.0 / (tone ("bare-lamp", k, 440, level + 6).out - tone ("bare-lamp", k, 440, level).out); };
    within ("ratio where it has just begun", ratio (-34), 1.2, 4.0); within ("  and some dB further on (a reviewer heard 2 to 10)", ratio (-23), 3.5, 11.0); within ("  and where the op-amp has no more light to give", ratio (-6), 1.0, 3.6);
    const auto t = times ("bare-lamp", { { "compress", 5 } }, 1000, -40, -14, 4.0);
    within ("grips within the first half-wave, ms", t.first, 0.02, 1.2); within ("63 % of the way back, ms", t.second, 90.0, 320.0);
    {
        // The cell's way into the dark, seen through the 10k: from there back to its resistance.
        Rig r = rig ("bare-lamp", { { "compress", 10 } }); const auto x = steps (1000, { { 0.7, 0.8 }, { 1.0e-6, 2.5 } }); const auto o = r.run (x, x, nullptr, 1); const auto ohms = [&] (double s) { return 10.0e3 / (dbToGain (o.shown[at (0.8 + s)]) * (1.0 + 1.0e4 * 2.0e-6) - 1.0); };
        within ("resistance after 300 ms in the dark, kilohms (sheet's curve: 8 to 10)", 0.001 * ohms (0.30), 6.0, 20.0); within ("  a decade more takes, ms (400)", [&] { double s = 0.30; while (s < 2.4 && ohms (s) < 10.0 * ohms (0.30)) s += 0.005; return 1000 * (s - 0.30); }(), 330.0, 480.0); within ("  100 kilohms are reached after, s (1.5 at the most)", [&] { double s = 0.0; while (s < 2.4 && ohms (s) < 100.0e3) s += 0.005; return s; }(), 0.3, 1.5);
    }
    const auto low = tone ("bare-lamp", { { "compress", 5 } }, 41.2, -20, 2.0), high = tone ("bare-lamp", { { "compress", 5 } }, 440, -20, 2.0);
    within ("lamp in one half of the wave: second harmonic of a low E, %", low.second, 1.5, 9.0); within ("  over that of an A three octaves up, times", low.second / high.second, 4.0, 40.0); within ("  and over its own third, times", low.second / low.third, 1.3, 6.0);
    within ("what stands between the harmonics of 1 kHz, dB", betweenHarmonics ("bare-lamp", 1000, -18), -300.0, -60.0);
    anyInput ("bare-lamp");
}

} // namespace

int main() { compulator(); return finish(); }
