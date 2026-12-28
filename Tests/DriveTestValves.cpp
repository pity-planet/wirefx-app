// The fast triode stages against the complete circuit solver and against Koren's formula
// worked out here, and the two preamps built from them.
#include "DriveTestLate.h"

#include "../Source/dsp/effects/drive/Net.h"
#include "../Source/dsp/effects/drive/Valve.h"

using namespace drivetest;
using drive::Net; using drive::Valve; using drive::ValveTable;

namespace
{
// A 12AX7 once more, written down apart from the program's.
double koren (double plate, double grid) { const double e = plate / 600.0 * std::log (1.0 + std::exp (600.0 * (0.01 + grid / std::sqrt (300.0 + plate * plate)))); return 2.0 * std::pow (e, 1.4) / 1060.0; }
struct Point { double current, plate, cathode, gm, rp; };
Point rest (double supply, double load, double cathode, double bias = 0.0)
{
    double i = 0.0; // the current at which tube and resistors agree
    for (double step = 1.0e-3; step > 1.0e-12; step *= 0.5) while (koren (supply - (i + step) * (load + cathode), bias - (i + step) * cathode) > i + step) i += step;
    const double v = supply - i * (load + cathode), g = bias - i * cathode, d = 1.0e-3;
    return { i, supply - i * load, i * cathode, (koren (v, g + d) - koren (v, g - d)) / (2.0 * d), 2.0 * d / (koren (v + d, g) - koren (v - d, g)) };
}
// Gain of a stage and the resistance of its plate, with `under` at the cathode.
Cx amplifies (const Point& q, Cx under) { const double mu = q.gm * q.rp; return mu * 1.0e5 / (1.0e5 + q.rp + (mu + 1.0) * under); }
double inside (const Point& q, double under) { const double r = q.rp + (q.gm * q.rp + 1.0) * under; return 1.0e5 * r / (1.0e5 + r); }
// From a source through `front` to a grid with `leak` to ground, a stopper and a capacitance.
Cx feeds (Cx jw, Cx front, double leak, double stopper, double miller) { return leak / (leak + front) / (1.0 + jw * miller * (leak * front / (leak + front) + stopper)); }
// The treble-mid-bass network with every pot in the middle, from its source to the next grid.
Cx network (Cx jw, double source)
{
    enum { p, t, sl, b, m, y, g, count }; Cx a[count][count + 1] {};
    const auto link = [&a] (int i, int j, Cx y) { a[i][i] += y; if (j >= 0) { a[j][j] += y; a[i][j] -= y; a[j][i] -= y; } };
    a[p][p] += 1.0 / source; a[p][count] += 1.0 / source;
    link (p, t, jw * 120.0e-12); link (p, sl, 1.0 / 220.0e3); link (sl, b, jw * 22.0e-9); link (sl, m, jw * 10.0e-9);
    link (t, y, 1.0 / 500.0e3); link (y, b, 1.0 / 500.0e3); link (b, m, 1.0 / 150.0e3); link (m, -1, 1.0 / 150.0e3 + 1.0 / 33.0e3); link (y, g, jw * 1.8e-9); link (g, -1, 1.0e-6);
    for (int c = 0; c < count; ++c) for (int r = 0; r < count; ++r) if (r != c) { const Cx f = a[r][c] / a[c][c]; for (int k = c; k <= count; ++k) a[r][k] -= f * a[c][k]; }
    return a[g][count] / a[g][g];
}
struct Wave { double fundamental = 0.0, h[9] {}; };
template <typename Fn> Wave wave (double volts, Fn&& fn)
{
    constexpr int period = 1600, periods = 70; // 240 Hz at 384 kHz
    Cx sum[9] {};
    for (int i = 0; i < periods * period; ++i)
    {
        const double w = 2.0 * kPi * (double) i / period, y = fn (volts * std::sin (w));
        if (i >= (periods - 4) * period) for (int k = 1; k < 9; ++k) sum[k] += y * std::polar (1.0, -k * w);
    }
    Wave r; r.fundamental = std::abs (sum[1]) / (2.0 * period);
    for (int k = 2; k < 9; ++k) r.h[k] = db (std::abs (sum[k] / sum[1]));
    return r;
}
} // namespace

int main()
{
    const double fast = 8.0 * kFs;
    section ("One stage: 100 k at the plate, 2.2 k and 0.68 uF at the cathode, 300 V");
    static const ValveTable first ({ 300.0, 100.0e3, 2200.0, 0.68e-6, 0.0 }), bare ({ 300.0, 100.0e3, 2200.0, 0.0, 0.0 });
    const Point p = rest (300.0, 100.0e3, 2200.0);
    close ("plate at rest, V", first.plateVolts(), p.plate, 0.05); close ("cathode at rest, V", first.lift, p.cathode, 0.005);
    close ("without the capacitor: gain", bare.gain, -p.gm * p.rp * 1.0e5 / (1.0e5 + p.rp + (p.gm * p.rp + 1.0) * 2200.0), 0.05);
    close ("  resistance of its plate, k", bare.impedance / 1.0e3, 1.0e-3 / (1.0e-5 + 1.0 / (p.rp + (p.gm * p.rp + 1.0) * 2200.0)), 0.5);
    {
        Valve v; v.prepare (fast, first); auto s = v.rest(); const auto feed = v.path ({ 1.0, 1.0, 1.0e9, 0.0, 0.0 });
        double worst = 0.0;
        for (double hz : { 20.0, 60.0, 106.0, 300.0, 1000.0, 5000.0 })
        {
            const int n = (int) (fast * std::max (0.05, 6.0 / hz)), from = n - (int) (std::floor (n * hz / fast * 0.5) * fast / hz); Cx y = 0.0, x = 0.0;
            for (int i = 0; i < n; ++i) { const double w = 2.0 * kPi * hz * i / fast, in = 1.0e-4 * std::sin (w), out = v.process (s, feed, in); if (i >= from) { y += out * std::polar (1.0, -w); x += in * std::polar (1.0, -w); } }
            // The cathode's resistor is bypassed from 1 / (2 pi 2.2 k 0.68 uF) = 106.4 Hz on.
            const Cx foot = 2200.0 / Cx (1.0, hz / (1.0 / (2.0 * kPi * 2200.0 * 0.68e-6))), want = p.gm * p.rp * 1.0e5 / (1.0e5 + p.rp + (p.gm * p.rp + 1.0) * foot);
            worst = std::max (worst, std::abs (db (std::abs (y / x)) - db (std::abs (want))));
        }
        within ("response with the corner at 106 Hz, 20 Hz to 5 kHz, largest error, dB", worst, 0.0, 0.1);
    }

    section ("Three stages in a row against the complete circuit");
    static const ValveTable tables[3] { ValveTable ({ 260.0, 100.0e3, 1500.0, 22.0e-6, 0.0 }), ValveTable ({ 260.0, 100.0e3, 2200.0, 0.0, 0.0 }), ValveTable ({ 260.0, 100.0e3, 1500.0, 0.0, 0.0 }) };
    Net net;
    yes ("netlist", net.compile (R"(
V VA va 0 260;  IN in;  R R0 in i1 1k;  C C1 i1 g0 22n;  R R1 g0 0 1M;  R R2 g0 g1 68k;  C CM1 g1 0 100p;  T V1A p1 g1 k1 12AX7;  R R3 va p1 100k;  R R4 k1 0 1.5k;  C C2 k1 0 22u;
C C3 p1 d1 4.7n;  P DRIVE 0 w1 d1 1M B;  R R5 w1 g2 33k;  C C4 g2 0 56p;  T V1B p2 g2 k2 12AX7;  R R6 va p2 100k;  R R7 k2 0 2.2k;
C C5 p2 e1 1n;  R R8 e1 g3 470k;  R R9 g3 0 470k;  C C6 g3 0 47p;  T V2A p3 g3 k3 12AX7;  R R11 va p3 100k;  R R12 k3 0 1.5k;  OUT p3;
)", {}));
    double small = 0.0, level = 0.0, colour = 0.0; int strong = 0;
    for (double pot : { 0.15, 1.0 }) for (double volts : { 1.0e-4, 0.05, 0.3, 0.78 })
    {
        Net::State whole; net.setPot (net.pot ("DRIVE"), pot); if (! net.prepare (fast, whole)) { yes ("operating point", false); break; }
        net.settle (whole);
        if (pot < 0.5 && volts < 1.0e-3) { double off = 0.0; for (int i = 0; i < 3; ++i) off = std::max (off, std::abs (net.voltage (whole, "p" + std::to_string (i + 1)) - tables[i].plateVolts())); within ("plates at rest, largest difference, V", off, 0.0, 0.02); }
        Valve v[3]; Valve::State s[3]; for (int i = 0; i < 3; ++i) { v[i].prepare (fast, tables[i]); s[i] = v[i].rest(); }
        const Valve::Path feed[3] { v[0].path ({ 1.0e3, 22.0e-9, 1.0e6, 68.0e3, 100.0e-12 }), v[1].path ({ v[0].impedance() + 1.0e6 * (1.0 - pot), 4.7e-9, 1.0e6 * pot + 1.0, 33.0e3, 56.0e-12 }), v[2].path ({ v[1].impedance() + 470.0e3, 1.0e-9, 470.0e3, 0.0, 47.0e-12 }) };
        const Wave a = wave (volts, [&] (double x) { return net.process (whole, x); }), b = wave (volts, [&] (double x) { for (int i = 0; i < 3; ++i) x = v[i].process (s[i], feed[i], x); return x; });
        const double off = std::abs (db (b.fundamental / a.fundamental));
        if (volts < 1.0e-3) small = std::max (small, off); else level = std::max (level, off);
        if (volts > 1.0e-3) for (int k = 2; k < 9; ++k) if (a.h[k] > -30.0)
        {
            const double d = std::abs (b.h[k] - a.h[k]); ++strong;
            if (d > 1.5) std::printf ("      pot %.2f, %.2f V, harmonic %d: %.1f dB, complete circuit %.1f dB\n", pot, volts, k, b.h[k], a.h[k]);
            colour = std::max (colour, d);
        }
    }
    within ("small-signal gain, largest error, dB", small, 0.0, 0.05); within ("driven up to 40 dB into clipping: fundamental, largest error, dB", level, 0.0, 0.25);
    within ("  " + std::to_string (strong) + " harmonics above -30 dBc, largest error, dB", colour, 0.0, 3.0);

    section ("drive.foundry");
    {
        Subject s ("drive.foundry");
        const auto small1 = [&s] { return db (std::abs (gains (s, { 1000.0 }, kFs, 1.0e-6)[0])); };
        const double more = small1(); s.set ("gain", 0.0); close ("Gain from Normal to More, dB", more - small1(), 10.0, 1.0); s.set ("gain", 1.0);
        // The whole chain on paper, and the gains the specification asks of the four stages.
        const Point q[4] { rest (260.0, 1.0e5, 1500.0), rest (260.0, 1.0e5, 2200.0), rest (260.0, 1.0e5, 1500.0), rest (260.0, 1.0e5, 47.0e3, 30.0) };
        const double wanted[4] { 34.0, 28.0, 30.0, 6.0 };
        for (int i = 0; i < 4; ++i) close ("stage " + std::to_string (i + 1) + ": gain, dB", db (std::abs (amplifies (q[i], i == 0 ? 0.0 : (i == 1 ? 2200.0 : (i == 2 ? 1500.0 : 47.0e3))))), wanted[i], 2.0);
        s.set ("presence", 0.0);
        const std::vector<double> places { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 }; const auto chain = gains (s, places, kFs, 1.0e-6); double worst = 0.0;
        for (size_t i = 0; i < places.size(); ++i)
        {
            const Cx jw (0.0, 2.0 * kPi * places[i]);
            const Cx all = feeds (jw, 1.0e3 + 1.0 / (jw * 22.0e-9), 1.0e6, 68.0e3, 100.0e-12) * amplifies (q[0], 1500.0 / (1.0 + jw * 1500.0 * 22.0e-6))
                         * feeds (jw, inside (q[0], 0.0) + 850.0e3 + 1.0 / (jw * 4.7e-9), 150.0e3, 33.0e3, 56.0e-12) * amplifies (q[1], 2200.0)
                         * feeds (jw, inside (q[1], 2200.0) + 470.0e3 + 1.0 / (jw * 0.91e-9), 470.0e3, 0.0, 47.0e-12) * amplifies (q[2], 1500.0)
                         * network (jw, inside (q[2], 1500.0)) / (1.0 + jw * 150.0e3 * 40.0e-12) * amplifies (q[3], 47.0e3);
            worst = std::max (worst, std::abs (db (std::abs (chain[i])) - db (std::abs (all * paper::high1 (places[i], 12.0)) * 0.0046 * kFullScaleVolts)));
        }
        within ("response of the whole chain against paper, 41 Hz to 6 kHz, dB", worst, 0.0, 0.25);
        // Behind three clipping stages the tone network shows in the level of a played note.
        s.set ("presence", 0.0); const std::vector<double> hz { 82.0, 110.0, 160.0, 220.0, 300.0, 400.0, 500.0, 600.0, 700.0, 900.0, 1300.0, 2000.0 };
        double lowest = 1.0e9, at = 0.0; std::vector<double> l; for (double f : hz) { l.push_back (play (s, f, -18.0).level); if (l.back() < lowest) { lowest = l.back(); at = f; } }
        within ("all tone controls at 5: the dip lies at, Hz", at, 300.0, 700.0); within ("  110 Hz above it, dB", l[1] - lowest, 0.5, 15.0); within ("  2 kHz above it, dB", l.back() - lowest, 3.0, 20.0);
        const double plain = small1(); const auto high = [&s] { return db (std::abs (gains (s, { 9000.0 }, kFs, 1.0e-6)[0])); }; const double before = high(); s.set ("presence", 10.0);
        close ("Presence at 10, 9 kHz, dB", high() - before, db (std::abs (paper::highShelf (9000.0, 3000.0, 0.6, 10.0))), 0.1); within ("  and 1 kHz, dB", small1() - plain, 0.0, 2.0);
        s.defaults(); const double soft = play (s, 220.0, -40.0).level, loud = play (s, 220.0, -12.0).level; within ("28 dB more in, more out by, dB", loud - soft, -3.0, 4.0);
        // Bias shift: right after a loud passage a soft note is quieter than usual, then it recovers.
        s.set ("drive", 8.0); s.reset(); Samples x = tone (220.0, -45.0, 1.0); for (size_t i = 4800; i < 14400; ++i) x[i] = (float) (std::sin (2.0 * kPi * 220.0 * (double) i / kFs)); const Samples y = s.run (x);
        within ("blocked grids: 3 ms after a full-scale burst against half a second later, dB", rmsDb (y, 14400 + 144, 14400 + 144 + 218) - rmsDb (y, 38400, 48000), -60.0, -1.0);
    }

    section ("drive.cairn");
    {
        Subject s ("drive.cairn");
        s.set ("drive", 4.0);
        for (double f : { 110.0, 440.0 }) { const auto l = play (s, f, -30.0); within ("Drive 4: second harmonic of " + std::to_string ((int) f) + " Hz above the third, dB", l.h[2] - l.h[3], 0.1, 60.0); }
        s.set ("bright-1", 0.0); const auto dull = gains (s, { 41.0, 9000.0 });
        for (const char* id : { "bright-1", "bright-2" })
        {
            s.set (id, 1.0); const auto g = gains (s, { 41.0, 9000.0 }); s.set (id, 0.0);
            const double corner = 1500.0 * std::pow (10.0, 9.0 / 40.0), lift = std::pow (10.0, 9.0 / 20.0) - 1.0;
            close (std::string (id) + " at 9 kHz, dB", db (std::abs (g[1] / dull[1])), db (std::abs (1.0 + lift * paper::high1 (9000.0, corner, fast))), 0.15); close ("  and at 41 Hz, dB", db (std::abs (g[0] / dull[0])), 0.0, 0.05);
        }
        struct Band { const char* id; double hz; };
        for (const Band b : { Band { "bass", 100.0 }, Band { "mid", 600.0 }, Band { "treble", 3000.0 } }) { s.set (b.id, 0.0); const double low = gainDb (s, b.hz); s.set (b.id, 10.0); close (std::string (b.id) + " from 0 to 10, dB", gainDb (s, b.hz) - low, 24.0, 0.1); s.set (b.id, 5.0); }
        // The whole chain on paper: each stage with its own resistance, coupling capacitor, pot
        // and grid, and the 1.6 thousandths of full scale per volt we take off the last plate.
        s.defaults(); s.set ("bright-1", 0.0); s.set ("drive", 5.0); s.set ("drive-2", 10.0);
        const auto chain = [] (double f)
        {
            const Cx jw (0.0, 2.0 * kPi * f); constexpr double foot[3] { 2200.0, 10.0e3, 820.0 }, track[3] { 0.0, 0.15 * 500.0e3, 500.0e3 }, miller[3] { 100.0e-12, 30.0e-12, 80.0e-12 };
            Cx all = 1.0; double before = 1.0e3;
            for (int i = 0; i < 3; ++i)
            {
                const double leak = i == 0 ? 1.0e6 : track[i] + 1.0, stop = i == 0 ? 68.0e3 : 10.0e3; const Cx front = (i == 0 ? before : before + 600.0e3 - track[i]) + 1.0 / (jw * 22.0e-9);
                const Point q = rest (300.0, 100.0e3, foot[i]); const double mu = q.gm * q.rp;
                const Cx under = i == 0 ? foot[0] / (1.0 + jw * foot[0] * 0.68e-6) : Cx (foot[i]);
                all *= leak / (leak + front) / (1.0 + jw * miller[i] * (leak * front / (leak + front) + stop)) * mu * 1.0e5 / (1.0e5 + q.rp + (mu + 1.0) * under);
                const double inside = q.rp + (i == 0 ? 0.0 : (mu + 1.0) * foot[i]); before = 1.0e5 * inside / (1.0e5 + inside);
            }
            return db (std::abs (all * paper::high1 (f, 12.0)) * 0.0016 * kFullScaleVolts);
        };
        const auto g = gains (s, { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 }, kFs, 1.0e-6); const double f[7] { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 }; double worst = 0.0;
        for (int i = 0; i < 7; ++i) worst = std::max (worst, std::abs (db (std::abs (g[(size_t) i])) - chain (f[i])));
        within ("response of the whole chain against paper, 41 Hz to 6 kHz, dB", worst, 0.0, 0.25);
        s.set ("drive-2", 0.0); const double low = gainDb (s, 440.0); s.set ("drive-2", 10.0); within ("Drive 2 is a second gain control, dB", gainDb (s, 440.0) - low, 40.0, 200.0);
    }
    return finish();
}
