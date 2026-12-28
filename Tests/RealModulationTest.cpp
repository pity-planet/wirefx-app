// The most used modulation pedals against figures of the real ones, which do not come
// from the drawings the blocks were made from: measured clocks, sweeps seen in noise,
// combs, the test page of a maker. The source stands at each check.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// Hollows over time. One steady tone per run, as every run starts at the same place of the
// sweep: time and pitch are both sharp. gain[k][t] in dB at hz[k].
struct Picture { std::vector<double> hz; std::vector<std::vector<double>> gain; double step = 0.0; };
Picture picture (Unit& u, double low, double high, int tones, double seconds, double step, double skip = 0.5)
{
    Picture p; p.step = step;
    for (int k = 0; k < tones; ++k)
    {
        const double f = low * std::pow (high / low, k / (tones - 1.0)); p.hz.push_back (f);
        const int n = std::max (240, (int) std::lround (2.0 * kRate / f));
        u.settle();
        const Signal s = u.run (sine ((int) ((skip + seconds) * kRate) + n, kRate, f, 0.003)).l;
        std::vector<double> row;
        for (double t = 0.0; t < seconds; t += step) row.push_back (db (std::abs (tone (s, (int) ((skip + t) * kRate) - n / 2, n, kRate, f)) / 0.003));
        p.gain.push_back (std::move (row));
    }
    return p;
}
// Pitch of the highest hollow at each moment; 0 where none is deeper than its surroundings by 2 dB.
std::vector<double> highest (const Picture& p)
{
    std::vector<double> y;
    for (size_t t = 0; t < p.gain[0].size(); ++t)
    {
        double at = 0.0;
        for (size_t k = p.hz.size() - 2; k > 0 && at == 0.0; --k)
            if (p.gain[k][t] < p.gain[k - 1][t] && p.gain[k][t] <= p.gain[k + 1][t] && p.gain[k][t] < -2.0) at = p.hz[k];
        y.push_back (at);
    }
    return y;
}
double most (const std::vector<double>& v) { double m = 0.0; for (double x : v) m = std::max (m, x); return m; }
double least (const std::vector<double>& v) { double m = 1.0e9; for (double x : v) if (x > 0.0) m = std::min (m, x); return m; }
// Seconds of one turn, from the level of a tone.
double turn (Unit& u, double hz, double seconds)
{
    u.settle();
    const Track t = follow (u.run (sine ((int) (seconds * kRate), kRate, hz, 0.003)).l, kRate, hz, 5, 48, 9600);
    std::vector<double> v; for (const auto& z : t.v) v.push_back (std::abs (z));
    const size_t half = v.size() / 2; double mean = 0.0, all = 0.0; for (double x : v) mean += x / (double) v.size(); for (double x : v) all += (x - mean) * (x - mean) / (double) v.size();
    bool left = false; double best = 1.0e9; size_t at = 0;
    for (size_t lag = 20; lag < half; ++lag)
    {
        double e = 0.0; for (size_t i = 0; i < half; ++i) e += (v[i] - v[i + lag]) * (v[i] - v[i + lag]) / (double) half / all;
        if (e > 0.7) left = true;
        if (left && e < 0.1 && e < best) { best = e; at = lag; }
        if (at > 0 && e > 0.3) break;
    }
    return (double) at * t.step;
}

void compact()
{
    std::printf ("--- compact chorus against a CE-2\n");
    // Oscilloscope on two units, quoted by github.com/dataforte-audio/coral-ensemble: 0.3 and 3.5 turns a second, clock of
    // 110 kHz at rest and 100 to 128 kHz with DEPTH in the middle.
    Unit u ("compact-chorus");
    u.set ("depth", 5).set ("rate", 0);  within ("slowest, Hz (measured: 0.3)", 1.0 / turn (u, 300.0, 9.0), 0.3, 15.0);
    u.set ("rate", 10);                  within ("fastest, Hz (measured: 3.5)", 1.0 / turn (u, 300.0, 3.0), 3.5, 5.0);
    u.set ("depth", 0).set ("blend", 100);
    const double late = -std::arg (response (u, 1010.0) / response (u, 1000.0)) / (2.0 * kPi * 10.0);
    between ("delay at rest with its filters, ms (clock: 4.65)", 1000.0 * late, 4.65, 4.95);
    // Three equal resistors: both sounds are mixed one to one.
    double dry = 0.0, wet = 0.0; u.set ("blend", 0); dry = db (std::abs (response (u, 1000.0))); u.set ("blend", 100); wet = db (std::abs (response (u, 1000.0)));
    near ("dry sound as loud as what comes in, dB", dry, 0.0, 0.5); near ("delayed against dry sound at 1 kHz, dB", wet - dry, 0.0, 2.5);
}

void amber()
{
    std::printf ("--- amber phaser against a Phase 90\n");
    // Noise through a unit with the parts of the original (DAFx-14, "Physical Modeling of the MXR Phase 90 Guitar Effect
    // Pedal", figures 7 and 8): 4.7 turns a second at most, one in 6 to 7 s at least, the upper hollow between 0.5 and 3.3 kHz
    // on a slow sweep and up to about 2.8 kHz on the fastest one.
    Unit u ("amber-phaser");
    u.set ("speed", 10); within ("fastest, Hz (measured: 4.7)", 1.0 / turn (u, 1000.0, 2.0), 4.7, 6.0);
    u.set ("speed", 0);  within ("slowest: one turn, s (measured: 6 to 7)", turn (u, 1000.0, 17.0), 6.6, 18.0);
    const auto slow = highest (picture (u, 250.0, 8000.0, 90, 7.8, 0.05));
    within ("slow sweep: upper hollow at the top, Hz (measured: 3300)", most (slow), 3300.0, 8.0);
    between ("slow sweep: upper hollow at the bottom, Hz (measured: about 500)", least (slow), 330.0, 550.0);
    u.set ("speed", 10);
    const auto fast = highest (picture (u, 250.0, 8000.0, 90, 0.22, 0.005));
    within ("fastest sweep: upper hollow at the top, Hz (measured: 2800)", most (fast), 2800.0, 12.0);
    // The original has two hollows and no regeneration: nothing rises above both sounds in step.
    u.set ("speed", 0).set ("depth", 0);
    double top = -99.0; for (double f = 100.0; f < 8000.0; f *= 1.05) top = std::max (top, db (std::abs (response (u, f, 1.0e-3))));
    between ("loudest pitch, dB (both sounds in step: 6)", top, 4.5, 6.1);
}

void vibe()
{
    std::printf ("--- lamplight vibe against a Uni-Vibe\n");
    // An original with noise, Intensity 7, two turns a second (DAFx-19, "Digital Grey Box Model of the Uni-Vibe Effects Pedal",
    // figure 9): the hollow climbs from 190 Hz to 6.8 kHz in 0.16 s and needs 0.23 s for the way back. Fastest: 7.6 Hz.
    Unit u ("lamplight-vibe");
    u.set ("speed", 10); within ("fastest, Hz (measured: 7.6)", 1.0 / turn (u, 1000.0, 2.0), 7.6, 6.0);
    double lo = 3.0, hi = 6.0; for (int k = 0; k < 8; ++k) { const double s = 0.5 * (lo + hi); u.set ("speed", s); (turn (u, 1000.0, 3.0) > 0.5 ? lo : hi) = s; }
    u.set ("speed", lo).set ("intensity", 7);
    const Picture p = picture (u, 60.0, 16000.0, 110, 1.1, 0.005);
    const auto y = highest (p);
    // The highest value of the first whole turn, then the crossings of 604 Hz on both sides of it. Around the top the hollow
    // is shallow and may be missing: the middle of the crossings at 1918 Hz is the top.
    const auto cross = [&y] (double hz, size_t from, bool up) { for (size_t i = from; i + 1 < y.size(); ++i) if (up ? (y[i] > 0.0 && y[i] < hz && y[i + 1] >= hz) : (y[i] >= hz && y[i + 1] > 0.0 && y[i + 1] < hz)) return i + 1; return y.size(); };
    const size_t a = cross (604.0, 0, true), b = cross (604.0, a, false), c = cross (1918.0, a, true), d = cross (1918.0, c, false), low = cross (190.0, b, false), again = cross (190.0, low, true);
    between ("top of the hollow, Hz (measured: 6800)", most (y), 5800.0, 7800.0);
    within ("time above 604 Hz, s (measured: 0.306)", (double) (b - a) * p.step, 0.306, 8.0);
    within ("time above 1918 Hz, s (measured: 0.217)", (double) (d - c) * p.step, 0.217, 10.0);
    within ("time below 190 Hz, s (measured: 0.115)", (double) (again - low) * p.step, 0.115, 35.0);
    between ("up from 604 to 1918 Hz against the way down (measured: 0.036 / 0.053 s)", (double) (c - a) / (double) (b - d), 0.45, 0.9);
}

void glass()
{
    std::printf ("--- glass flanger against a Deluxe Electric Mistress of 1979\n");
    // metzgerralf.de, "The Mistress Mystery Page": oscillator and delay of a unit over time and its comb; and the maker's test page
    // quoted there.
    Unit u ("glass-flanger");
    u.set ("rate", 0).set ("range", 10).set ("blend", 100).set ("color", 0).settle();
    const Track t = follow (u.run (sine ((int) (26.0 * kRate), kRate, 100.0, 0.02)).l, kRate, 100.0, 1, 480, 9600);
    const auto d = delays (t, 100.0, 0.0, 4.0e-3);
    size_t high = 0, low = 0; for (size_t i = 0; i < d.size(); ++i) { if (d[i] > d[high]) high = i; if (d[i] < d[low]) low = i; }
    within ("slowest: one turn, s (measured: 24.3)", 2.0 * std::abs ((double) low - (double) high) * t.step, 24.3, 12.0);
    within ("slow sweep, RANGE up: from shortest to longest delay, ms (measured: 0.3 to 7.8)", 1000.0 * (d[high] - d[low]), 7.5, 8.0);
    u.set ("rate", 10).settle();
    const Track q = follow (u.run (sine ((int) (3.0 * kRate), kRate, 500.0, 0.02)).l, kRate, 500.0, 2, 48, 48000);
    const auto r = delays (q, 500.0, 0.0, 4.0e-3); double a = 1.0, b = 0.0; for (double v : r) { a = std::min (a, v); b = std::max (b, v); }
    between ("fastest sweep against the slowest (measured: 1.5 of 8.3 V, 0.18)", (b - a) / (d[high] - d[low]), 0.13, 0.25);
    // The comb with the sweep stopped at 2.44 ms, tops and hollows against the top near 1.2 kHz.
    u.set ("matrix", 1).set ("blend", 50).set ("range", 2.8);
    const auto extreme = [&u] (double from, double to, double sign) { double best = -1.0e9; for (double f = from; f <= to; f += 8.0) best = std::max (best, sign * db (std::abs (response (u, f, 3.0e-3, 0.2)))); return sign * best; };
    const double top = extreme (1000.0, 1430.0, 1.0);
    near ("comb: tops at 5 kHz against 1.2 kHz, dB (measured: -1.5)", extreme (4800.0, 5250.0, 1.0) - top, -1.5, 1.5);
    near ("comb: from top to hollow at 3 kHz, dB (measured: 15.5)", extreme (2900.0, 3350.0, 1.0) - extreme (2900.0, 3350.0, -1.0), 15.5, 3.0);
    near ("comb: from top to hollow at 5 kHz, dB (measured: 11)", extreme (4800.0, 5250.0, 1.0) - extreme (4800.0, 5250.0, -1.0), 11.0, 2.0);
    near ("comb: from top to hollow at 10 kHz, dB (measured: 6)", extreme (9800.0, 10250.0, 1.0) - extreme (9800.0, 10250.0, -1.0), 6.0, 2.0);
    const double middle = extreme (1000.0, 1430.0, 1.0), above = extreme (4800.0, 5250.0, 1.0), far = extreme (9800.0, 10250.0, 1.0);
    u.set ("color", 10);
    near ("full COLOR lifts the top at 1.2 kHz, dB (measured: 12.3)", extreme (1000.0, 1430.0, 1.0) - middle, 12.3, 2.0);
    near ("full COLOR lifts the top at 5 kHz, dB (measured: 7.3)", extreme (4800.0, 5250.0, 1.0) - above, 7.3, 2.0);
    near ("full COLOR lifts the top at 10 kHz, dB (measured: 2)", extreme (9800.0, 10250.0, 1.0) - far, 2.0, 1.5);
    // Test page: 0.2 V at 400 Hz, COLOR up, RANGE where it is loudest, about two thirds: 0.7 V come out.
    double most = 0.0, at = 0.0;
    for (double range = 5.5; range < 8.0; range += 0.05) { u.set ("range", range); const double g = std::abs (response (u, 400.0, 0.1 / kFull, 0.3)); if (g > most) { most = g; at = range; } }
    near ("maker's test: 0.2 V at 400 Hz become, V (0.70)", 0.2 * most, 0.70, 0.12);
    between ("maker's test: RANGE where it is loudest (about 6.7)", at, 5.9, 7.5);
}
} // namespace

int main()
{
    compact(); amber(); vibe(); glass();
    return finish();
}
