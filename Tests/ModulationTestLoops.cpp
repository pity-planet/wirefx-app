// The studio flanger and the studio phaser: at rest they are linear, so their responses
// are compared with formulas; in motion delay and corner are read from the phase.
#include "ModulationTestTools.h"

#include <array>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

double loudest (const std::vector<double>& v)  { return *std::max_element (v.begin(), v.end()); }
double quietest (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }

// Impulse response of a block at rest, and its value at one frequency.
Signal pulse (Unit& u, int n = 65536, float size = 0.05f)
{
    u.settle();
    Signal s ((size_t) n); s[0] = size;
    Signal y = u.run (s).l;
    for (float& v : y) v /= size;
    return y;
}
Complex at (const Signal& h, double hz)
{
    const Complex turn = std::polar (1.0, -2.0 * kPi * hz / kRate); Complex w = 1.0, sum = 0.0;
    for (float v : h) { sum += (double) v * w; w *= turn; }
    return sum;
}

// --- flanger -----------------------------------------------------------------------------
Unit& bare (Unit& u) { return u.set ("resonance", 0).set ("level", 0); }

// Delay in ms from a tone, every millisecond.
std::vector<double> delay (Unit& u, double hz, double seconds, double about, bool right = false)
{
    u.settle();
    const Stereo y = u.run (sine ((int) ((0.1 + seconds) * kRate), kRate, hz, 0.02));
    auto d = delays (follow (right ? y.r : y.l, kRate, hz, 1, 48, 4800), hz, 0.0, 0.001 * about);
    for (double& v : d) v *= 1000.0;
    return d;
}

void flanger()
{
    std::printf ("--- studio-flanger\n");
    for (double manual : { 15.0, 30.0, 50.0, 80.0, 100.0 })
    {
        Unit u ("studio-flanger");
        bare (u).set ("depth", 0).set ("manual", manual);
        const double ms = 0.1 * std::pow (100.0, manual / 100.0), want = 500.0 / ms;
        const Signal h = pulse (u, 4096);
        double best = 1.0e9, notch = 0.0;
        for (double f = 0.6 * want; f < 1.4 * want; f *= 1.0005) if (const double m = std::abs (at (h, f)); m < best) { best = m; notch = f; }
        within (text ("Manual %.0f (%.3f ms): first notch, Hz against 1 / (2 x delay)", manual, ms), notch, want, 0.5);
        between (text ("Manual %.0f: its depth, dB", manual), db (best), -200.0, -30.0);
    }
    {
        Unit u ("studio-flanger");
        bare (u).set ("direct", 0).set ("rate", 1).set ("depth", 60);
        const auto d = delay (u, 300.0, 20.6, 1.0);
        const auto s = swing (d, 0.001);
        within ("Rate 1 Hz", s.hz, 1.0, 0.5);
        const double reach = 0.5 * 0.5 * 0.6 * std::log2 (100.0); // octaves to either side of 1 ms
        within ("Depth 60: longest delay, ms", s.high, std::exp2 (reach), 1.5);
        within ("Depth 60: shortest delay, ms", s.low, std::exp2 (-reach), 1.5);
        double worst = 0.0;
        for (size_t i = 0; i < 4000; ++i)
        {
            const double t = 0.1 + 0.001 * (double) i - 0.0005, p = t - std::floor (t), tri = p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
            worst = std::max (worst, std::abs (std::log2 (d[i]) - reach * tri));
        }
        between ("the sweep is straight in octaves, worst error", worst, 0.0, 0.05);
        u.set ("turbo", 1);
        const auto t = swing (delay (u, 100.0, 3.0, 1.0), 0.001);
        // The resampler of Turbo adds a few samples.
        within ("Turbo: wider sweep, octaves", std::log2 ((t.high - 0.09) / (t.low - 0.09)), 0.8 * 0.6 * std::log2 (100.0), 6.0);
        u.set ("turbo", 0).set ("separation", 180);
        const auto l = delay (u, 300.0, 3.0, 1.0), r = delay (u, 300.0, 3.0, 1.0, true);
        Complex a = 0.0, b = 0.0;
        for (size_t i = 0; i < 2000; ++i) { const Complex w = std::polar (1.0, -2.0 * kPi * 0.001 * (double) i); a += std::log2 (l[i]) * w; b += std::log2 (r[i]) * w; }
        near ("Separation 180: left against right, degrees", std::abs (std::arg (a / b)) * 180.0 / kPi, 180.0, 2.0);
        u.set ("separation", 90);
        const auto q = delay (u, 300.0, 3.0, 1.0, true);
        b = 0.0; for (size_t i = 0; i < 2000; ++i) b += std::log2 (q[i]) * std::polar (1.0, -2.0 * kPi * 0.001 * (double) i);
        near ("Separation 90: right ahead of left, degrees", std::arg (b / a) * 180.0 / kPi, 90.0, 2.0);
    }
    {
        // A step every 0.125 s: the delay stands still in between.
        Unit u ("studio-flanger");
        bare (u).set ("direct", 0).set ("rate", 0.5).set ("depth", 60).set ("step", 8);
        const auto d = delay (u, 300.0, 4.0, 1.0);
        int jumps = 0, moving = 0; bool inside = false;
        for (size_t i = 1; i < d.size(); ++i) { const bool now = std::abs (std::log2 (d[i] / d[i - 1])) > 0.002; moving += now; if (now && ! inside) ++jumps; inside = now; }
        near ("Step Rate 8 Hz: steps in 4 s", jumps, 32.0, 2.0);
        between ("Step Rate 8 Hz: share of the time in motion", (double) moving / (double) d.size(), 0.01, 0.12);
    }
    for (int turbo : { 0, 1 })
    {
        // Repeats 10 ms apart: each one smaller than the last by the gain of the loop.
        Unit u ("studio-flanger");
        u.set ("level", 0).set ("direct", 0).set ("depth", 0).set ("manual", 100).set ("resonance", 100).set ("turbo", turbo);
        const Signal h = pulse (u, 96000);
        const auto echo = [&h] (int k, double hz) { Complex c = 0.0; for (int i = 480 * k - 200; i < 480 * k + 200; ++i) c += (double) h[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * i / kRate); return std::abs (c); };
        within (turbo ? "Turbo, Resonance 100: gain of the loop at 1 kHz (0.96)" : "Resonance 100: gain of the loop at 1 kHz (0.9)", std::pow (echo (21, 1000.0) / echo (1, 1000.0), 0.05), turbo ? 0.96 : 0.9, 0.5);
        between (turbo ? "Turbo, Resonance 100: left after two seconds, dB" : "Resonance 100: left after two seconds, dB", db (peak (h, 91200, 4800) / peak (h)), -400.0, turbo ? -60.0 : -150.0);
        if (turbo) continue;
        const double open = echo (3, 8000.0) / echo (2, 8000.0), low = echo (3, 100.0) / echo (2, 100.0);
        u.set ("highdamp", -12).set ("lowdamp", -9);
        const Signal damped = pulse (u, 96000);
        const auto again = [&damped] (int k, double hz) { Complex c = 0.0; for (int i = 480 * k - 200; i < 480 * k + 200; ++i) c += (double) damped[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * i / kRate); return std::abs (c); };
        // One minus a share of a first-order high-pass at 4 kHz and low-pass at 250 Hz.
        const auto damping = [] (double hz) { const double f = std::tan (kPi * hz / kRate); const Complex h1 (0.0, f / std::tan (kPi * 4000.0 / kRate)), h2 (0.0, f / std::tan (kPi * 250.0 / kRate)); return std::abs ((1.0 - (1.0 - fromDb (-12.0)) * h1 / (1.0 + h1)) * (1.0 - (1.0 - fromDb (-9.0)) / (1.0 + h2))); };
        near ("High Damp -12: per repeat at 8 kHz, dB", db (again (3, 8000.0) / again (2, 8000.0) / open), db (damping (8000.0)), 0.3);
        near ("Low Damp -9: per repeat at 100 Hz, dB", db (again (3, 100.0) / again (2, 100.0) / low), db (damping (100.0)), 0.8);
    }
    {
        const auto third = [] (int turbo, double amp)
        {
            Unit u ("studio-flanger");
            u.set ("level", 0).set ("depth", 0).set ("resonance", 80).set ("turbo", turbo).settle();
            const Signal y = u.run (sine (48000, kRate, 1000.0, amp)).l;
            return db (std::abs (tone (y, 24000, 24000, kRate, 3000.0)) / std::abs (tone (y, 24000, 24000, kRate, 1000.0)));
        };
        between ("clean at full scale without Turbo: third harmonic, dB", third (0, 1.0), -300.0, -110.0);
        between ("Turbo bends only what is loud: third harmonic at -30 dBFS, dB", third (1, 0.03), -300.0, -60.0);
        Unit u ("studio-flanger");
        u.set ("turbo", 1).set ("resonance", 100).set ("depth", 0).set ("level", 0).settle();
        between ("Turbo, Resonance 100: loudest peak of a resonating tone, dBFS", db (peak (u.run (sine (96000, kRate, 1000.0, 1.0)).l)), 0.0, 15.0);
    }
    {
        Unit u ("studio-flanger");
        u.set ("level", 0).set ("voicing", 1).set ("rate", 1).set ("depth", 100).settle();
        std::vector<double> g; for (const auto& v : follow (u.run (sine (144000, kRate, 60.0, 0.1)).l, kRate, 60.0, 2, 240, 24000).v) g.push_back (db (std::abs (v) / 0.1));
        between ("Bass: level of 60 Hz over the sweep, dB", loudest (g) - quietest (g), 0.0, 0.5);
        near ("Bass: level of 60 Hz, dB", 0.5 * (loudest (g) + quietest (g)), 0.0, 0.3);
        g.clear(); for (const auto& v : follow (u.run (sine (144000, kRate, 800.0, 0.1)).l, kRate, 800.0, 2, 48, 24000).v) g.push_back (db (std::abs (v) / 0.1));
        between ("Bass: 800 Hz moves by, dB", loudest (g) - quietest (g), 15.0, 100.0);
        u.set ("direct", 0).set ("resonance", 0).set ("depth", 0).set ("manual", 50);
        const Signal h = pulse (u, 4096); int top = 0; for (int i = 20; i < 4096; ++i) if (std::abs (h[(size_t) i]) > std::abs (h[(size_t) top]) || top < 20) top = i;
        within ("Bass: delay in the middle, ms (0.5 to 20)", top / 48.0, std::sqrt (0.5 * 20.0), 2.0);
        near ("Bass, Direct 0: 40 Hz is still there, dB", db (std::abs (at (h, 40.0))), 0.0, 0.5);
    }
    {
        Unit u ("studio-flanger");
        bare (u).set ("direct", 0).set ("depth", 0).set ("lowcut", 300).set ("highcut", 5000);
        const Signal h = pulse (u);
        near ("Low Cut 300: 100 Hz, dB", db (std::abs (at (h, 100.0))), -19.1, 0.5);
        near ("High Cut 5000: 5 kHz, dB", db (std::abs (at (h, 5000.0))), -3.0, 0.6);
    }
}

// --- phaser ------------------------------------------------------------------------------------
double warped (double hz) { return std::tan (kPi * hz / kRate); }

// The whole block at rest: N stages (1 - s) / (1 + s), feedback through a high-pass at
// 30 Hz and the two damping shelves, dry and wet at equal level.
Complex phaserAt (double hz, int stages, double corner, double back, double low, double high, bool two)
{
    const Complex s (0.0, warped (hz) / warped (corner)), r (0.0, warped (hz) / warped (30.0)), a (0.0, warped (hz) / warped (250.0)), b (0.0, warped (hz) / warped (4000.0));
    const Complex chain = std::pow ((1.0 - s) / (1.0 + s), stages);
    const Complex damp = (1.0 - (1.0 - low) / (1.0 + a)) * (1.0 - (1.0 - high) * b / (1.0 + b));
    Complex wet = std::sqrt (1.0 - back * back) * chain / (1.0 - back * chain * r / (1.0 + r) * damp);
    if (two) wet *= wet;
    return (1.0 + wet) / std::sqrt (2.0);
}

void phaser()
{
    std::printf ("--- studio-phaser\n");
    const std::array<int, 7> counts { 2, 4, 6, 8, 12, 16, 24 };
    for (int k = 0; k < 7; ++k)
    {
        Unit u ("studio-phaser");
        u.set ("stages", k).set ("resonance", 0).set ("depth", 0);
        const Signal h = pulse (u);
        std::vector<double> f, m; for (double x = 15.0; x < 23000.0; x *= 1.004) { f.push_back (x); m.push_back (std::abs (at (h, x))); }
        std::vector<double> notches; for (size_t i = 1; i + 1 < m.size(); ++i) if (m[i] < m[i - 1] && m[i] <= m[i + 1] && m[i] < 0.25) notches.push_back (f[i]);
        yes (text ("%.0f stages: %.0f notches", counts[(size_t) k], counts[(size_t) k] / 2), (int) notches.size() == counts[(size_t) k] / 2);
        if (counts[(size_t) k] == 4 && notches.size() == 2)
        {
            within ("4 stages at 750 Hz: lower notch, Hz (specification 310.7)", notches[0], 310.7, 1.0);
            within ("4 stages at 750 Hz: upper notch, Hz (specification 1811)", notches[1], 1811.0, 1.0);
        }
    }
    double worst = 0.0;
    for (auto [k, res, centre, lowDamp, highDamp, two] : { std::tuple (0, 60.0, 400.0, 0.0, 0.0, 0), std::tuple (1, 30.0, 750.0, 0.0, 0.0, 0), std::tuple (3, 90.0, 1500.0, -6.0, -12.0, 0), std::tuple (6, 70.0, 900.0, 0.0, -24.0, 0), std::tuple (2, 50.0, 600.0, -12.0, 0.0, 1), std::tuple (6, 100.0, 750.0, 0.0, 0.0, 1) })
    {
        Unit u ("studio-phaser");
        u.set ("stages", k).set ("resonance", res).set ("centre", centre).set ("depth", 0).set ("lowdamp", lowDamp).set ("highdamp", highDamp).set ("biphase", two);
        const Signal h = pulse (u, 96000);
        double off = 0.0;
        for (double hz = 40.0; hz < 18000.0; hz *= 1.21) off = std::max (off, std::abs (at (h, hz) - phaserAt (hz, counts[(size_t) k], centre, 0.93 * res / 100.0, fromDb (lowDamp), fromDb (highDamp), two == 1)));
        worst = std::max (worst, off);
        between (text ("%.0f stages, Resonance %.0f, centre %.0f: against the formula, worst error", counts[(size_t) k], res, centre) + (two ? ", Bi-Phase" : ""), off, 0.0, 0.01);
    }
    // Two stages, fully wet: the phase of a tone gives the corner. tan (phase / 4) = tone / corner.
    const auto corner = [] (Unit& u, double hz, double seconds, bool right = false)
    {
        u.settle();
        const Stereo y = u.run (sine ((int) ((0.1 + seconds) * kRate), kRate, hz, 0.02));
        std::vector<double> c;
        for (const auto& v : follow (right ? y.r : y.l, kRate, hz, 1, 48, 4800).v) { double p = -std::arg (v); if (p < 0.0) p += 2.0 * kPi; c.push_back (kRate / kPi * std::atan (warped (hz) / std::tan (0.25 * p))); }
        return c;
    };
    {
        Unit u ("studio-phaser");
        u.set ("stages", 0).set ("resonance", 0).set ("mix", 100).set ("rate", 1);
        const auto c = corner (u, 750.0, 20.6);
        within ("Depth 3600 around 750 Hz: lowest corner, Hz (specification 265)", quietest (c), 265.0, 2.0);
        within ("highest corner, Hz (specification 2121)", loudest (c), 2121.0, 2.0);
        std::vector<double> octaves; for (double v : c) octaves.push_back (std::log2 (v / 750.0));
        within ("Rate 1 Hz", swing (octaves, 0.001).hz, 1.0, 0.5);
        double off = 0.0;
        for (size_t i = 0; i < 4000; ++i) { const double t = 0.1 + 0.001 * (double) i - 0.0015, p = t - std::floor (t), tri = p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); off = std::max (off, std::abs (octaves[i] - 1.5 * tri)); }
        between ("the sweep is straight in octaves, worst error", off, 0.0, 0.04);
        u.set ("separation", 180);
        const auto l = corner (u, 750.0, 2.0), r = corner (u, 750.0, 2.0, true);
        off = 0.0; for (size_t i = 0; i < l.size(); ++i) off = std::max (off, std::abs (std::log2 (l[i] / 750.0) + std::log2 (r[i] / 750.0)));
        between ("Separation 180: opposite in octaves, worst error", off, 0.0, 0.03);
        u.set ("separation", 0).set ("step", 5);
        const auto held = corner (u, 750.0, 4.0);
        int jumps = 0; bool inside = false; for (size_t i = 1; i < held.size(); ++i) { const bool now = std::abs (std::log2 (held[i] / held[i - 1])) > 0.01; if (now && ! inside) ++jumps; inside = now; }
        near ("Step Rate 5 Hz: steps in 4 s", jumps, 20.0, 2.0);
        u.set ("step", 0).set ("wave", 1).set ("rate", 5);
        const auto s = corner (u, 750.0, 2.0);
        double mean = 0.0; for (double v : s) mean += std::abs (std::log2 (v / 750.0)) / (double) s.size();
        within ("sine: mean size of the sweep, octaves", mean, 1.5 * 2.0 / kPi, 2.0);
    }
    {
        Unit u ("studio-phaser");
        u.set ("voicing", 1).set ("rate", 1).settle();
        std::vector<double> g; for (const auto& v : follow (u.run (sine (144000, kRate, 40.0, 0.1)).l, kRate, 40.0, 2, 240, 24000).v) g.push_back (db (std::abs (v) / 0.1));
        between ("Bass: level of 40 Hz over the sweep, dB", loudest (g) - quietest (g), 0.0, 0.5);
        u.set ("stages", 0).set ("resonance", 0).set ("depth", 0);
        const Signal h = pulse (u);
        double best = 1.0e9, notch = 0.0; for (double f = 150.0; f < 600.0; f *= 1.002) if (const double m = std::abs (at (h, f)); m < best) { best = m; notch = f; }
        within ("Bass: the notch of two stages at 750 Hz sits at, Hz", notch, 0.35 * 750.0, 3.0);
    }
    {
        Unit u ("studio-phaser");
        u.set ("mix", 0);
        near ("Effect Mix 0: 1 kHz, dB", db (std::abs (response (u, 1000.0))), 0.0, 0.001);
        u.set ("mix", 100).set ("resonance", 0).set ("depth", 0).set ("lowcut", 300);
        near ("Low Cut 300: 100 Hz, dB", db (std::abs (response (u, 100.0))), -19.1, 0.5);
        // The loudest a resonance can get stays in bounds with a full-scale tone at its peak.
        u.set ("lowcut", 20).set ("resonance", 100).set ("stages", 6).settle();
        between ("Resonance 100, 24 stages: gain at the centre, dB", db (std::abs (response (u, 750.0, 0.01, 1.0))), 10.0, 20.0);
    }
}
// The longest tail each of them can have, against what it tells the host.
void tails()
{
    std::printf ("--- tails\n");
    const auto longest = [] (Unit& u)
    {
        u.settle();
        Signal s = noise (24000, 0.3); s.resize (48000 * 6, 0.0f);
        const Signal y = u.run (s).l;
        double top = 0.0, last = 0.0;
        for (int i = 0; i < 600; ++i) { const double r = rms (y, i * 480, 480); if (i < 50) top = std::max (top, r); else if (r > 1.0e-3 * top) last = 0.01 * (i + 1) - 0.5; }
        return last;
    };
    Unit f ("studio-flanger"), p ("studio-phaser");
    f.set ("resonance", 100).set ("manual", 100).set ("depth", 0).set ("turbo", 1).set ("voicing", 1);
    const double a = longest (f);
    between ("flanger: seconds to -60 dB at its longest, against tailSeconds()", a / f.fx().tailSeconds(), 0.7, 1.0);
    p.set ("resonance", 100).set ("centre", 100).set ("depth", 0).set ("stages", 6).set ("biphase", 1);
    const double b = longest (p);
    between ("phaser: the same", b / p.fx().tailSeconds(), 0.7, 1.0);
}
} // namespace

int main()
{
    flanger();
    phaser();
    tails();
    return finish();
}
