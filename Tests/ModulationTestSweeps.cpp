// Warp vibe, endless phaser, saucer warble, twin sweep and tumble filter: responses
// against formulas in s, and movement read back from tones that went through them.
#include "ModulationTestTools.h"

#include <array>
#include <tuple>

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// The sections use trapezoids, which squeeze the frequency axis near half the sample rate.
// Formulas are evaluated at the frequency the trapezoids really see.
double seen (double hz) { return kRate / kPi * std::tan (kPi * hz / kRate); }
Complex j() { return { 0.0, 1.0 }; }
// Band-pass with a gain of one at its centre; `ratio` is frequency over centre.
Complex band (double ratio, double q) { return j() * ratio / q / (1.0 - ratio * ratio + j() * ratio / q); }
double curvePeak (const std::vector<double>& v) { return *std::max_element (v.begin(), v.end()); }
double curveLow (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }

// Complex size of one harmonic of a curve sampled every `step` seconds, over whole cycles.
Complex harmonic (const std::vector<double>& y, double step, double hz)
{
    const int n = (int) std::lround (std::floor ((double) y.size() * step * hz) / (hz * step));
    double mean = 0.0; for (int i = 0; i < n; ++i) mean += y[(size_t) i] / n;
    Complex s = 0.0; for (int i = 0; i < n; ++i) s += (y[(size_t) i] - mean) * std::polar (2.0 / n, -2.0 * kPi * hz * i * step);
    return s;
}
double degreesApart (Complex a, Complex b) { return std::abs (std::arg (a / b)) * 180.0 / kPi; }

// --- warp vibe ---------------------------------------------------------------------------
constexpr double kFarads[] { 22.0e-9, 100.0e-9, 1.0e-9, 4.7e-9 };
Complex vibeStages (double hz, double ohms) { Complex h = 1.0; for (double c : kFarads) { const Complex s = j() * 2.0 * kPi * seen (hz) * ohms * c; h *= (s - 1.0) / (s + 1.0); } return h; }

// Resistance, in octaves around 47k, that explains the phase of a tone.
std::vector<double> octaves (const Signal& s, double hz, double from)
{
    const Track t = follow (s, kRate, hz, 4, 480, (int) (from * kRate));
    std::vector<double> y;
    double last = 0.0;
    for (const auto& v : t.v)
    {
        // The phase falls steadily with the resistance: look for it near the last answer.
        double best = 1.0e9, at = last;
        for (double x = last - 0.4; x <= last + 0.4; x += 0.02) { const double e = std::abs (std::arg (v / vibeStages (hz, 47.0e3 * std::exp2 (x)))); if (e < best) { best = e; at = x; } }
        for (double w = 0.01; w > 1.0e-5; w *= 0.5) for (double x : { at - w, at + w }) { const double e = std::abs (std::arg (v / vibeStages (hz, 47.0e3 * std::exp2 (x)))); if (e < best) { best = e; at = x; } }
        y.push_back (last = at);
    }
    return y;
}

void vibe()
{
    std::printf ("--- warp vibe\n");
    Unit u ("warp-vibe");
    u.set ("intensity", 0).set ("mix", 50).set ("level", 0);
    for (double hz : { 50.0, 120.0, 400.0, 1000.0, 2500.0, 7000.0 })
        near (text ("Intensity 0 at %.0f Hz against the four stages at 47k, dB", hz), db (std::abs (response (u, hz))), db (std::abs (1.0 + vibeStages (hz, 47.0e3)) / std::sqrt (2.0)), 0.1);
    u.set ("mix", 100).set ("intensity", 100).set ("rate", 0.25).set ("spread", 0).settle();
    // Slow, because the phase of the bass stage needs its time to follow the resistance.
    const double tone = 500.0, rate = 0.25;
    const Signal in = sine ((int) (17.5 * kRate), kRate, tone, 0.1);
    std::vector<double> w = octaves (u.run (in).l, tone, 1.0);
    near ("sweep at Intensity 100: octaves of resistance from end to end", curvePeak (w) - curveLow (w), 4.4, 0.08);
    within ("Rate 0.25: Hz (specification: 1 %)", swing (w, 0.01).hz, 0.25, 1.0);
    const double third = db (std::abs (harmonic (w, 0.01, 3.0 * rate) / harmonic (w, 0.01, rate)));
    near ("Warp 0: third harmonic of the oscillator, dB (specification)", third, -19.1, 0.5);
    between ("Warp 0: second harmonic, dB", db (std::abs (harmonic (w, 0.01, 2.0 * rate) / harmonic (w, 0.01, rate))), -400.0, -40.0);

    u.set ("spread", 10).settle();
    { const Stereo o = u.run (in); near ("Spread 10: phase between the sides, degrees (specification: 180 within 2)", degreesApart (harmonic (octaves (o.l, tone, 1.0), 0.01, rate), harmonic (octaves (o.r, tone, 1.0), 0.01, rate)), 180.0, 2.0); }
    u.set ("spread", 5).settle();
    { const Stereo o = u.run (in); near ("Spread 5: phase between the sides, degrees", degreesApart (harmonic (octaves (o.l, tone, 1.0), 0.01, rate), harmonic (octaves (o.r, tone, 1.0), 0.01, rate)), 90.0, 2.0); }

    // The shapes to both sides, by the spectrum of the sweep: harmonics 1 to 8.
    u.set ("spread", 0);
    std::vector<std::vector<double>> shapes;
    for (double warp : { -1.0, 0.0, 1.0 })
    {
        u.set ("warp", warp).settle();
        const std::vector<double> y = octaves (u.run (in).l, tone, 1.0);
        std::vector<double> h; double power = 0.0;
        for (int k = 1; k <= 8; ++k) { h.push_back (std::abs (harmonic (y, 0.01, k * rate))); power += h.back() * h.back(); }
        for (double& v : h) v /= std::sqrt (power);
        shapes.push_back (h);
        between (text ("Warp %.0f: still no further than Intensity allows, octaves", warp), curvePeak (y) - curveLow (y), 3.0, 4.5);
    }
    const auto apart = [&shapes] (size_t a, size_t b) { double d = 0.0; for (size_t k = 0; k < 8; ++k) d += std::pow (shapes[a][k] - shapes[b][k], 2.0); return std::sqrt (d); };
    between ("Warp -1 against 1: distance of their spectra (specification: different)", apart (0, 2), 0.3, 2.0);
    between ("Warp -1 against 0", apart (0, 1), 0.2, 2.0);
    between ("Warp 1 against 0", apart (1, 2), 0.3, 2.0);
}

// --- endless phaser ----------------------------------------------------------------------------
// The whole effect at rest, from its description: notches at 40 Hz times powers of two and
// `part` of an octave, faded with a raised cosine, inside a loop, mixed with its input.
Complex ladder (double hz, double part, double q, double feedback, double mix)
{
    Complex n = 1.0;
    for (int k = 0; k < 8; ++k)
    {
        const double centre = 40.0 * std::exp2 (part + k), depth = 0.5 - 0.5 * std::cos (2.0 * kPi * (part + k) / 8.0);
        n *= 1.0 - depth * band (seen (hz) / seen (centre), q);
    }
    const double dry = std::min (1.0, 2.0 - 0.02 * mix), wet = std::min (1.0, 0.02 * mix), fb = 0.009 * feedback;
    const Complex turned = 2.0 * n - 1.0;
    return 1.2 * std::sqrt (1.0 - fb * fb) / std::hypot (dry, wet) * (dry + wet * turned) / (1.0 - fb * turned);
}

struct Grid { std::vector<double> hz; Signal in; int size = 8192; };
Grid makeGrid (int samples, double from, double to, int perOctave)
{
    Grid g; g.in.assign ((size_t) samples, 0.0f);
    int k = 0;
    for (double f = from; f <= to; f = from * std::exp2 (++k / (double) perOctave))
    {
        g.hz.push_back (f);
        for (int i = 0; i < samples; ++i) g.in[(size_t) i] += (float) (0.01 * std::sin (2.0 * kPi * f * i / kRate + 2.4 * k * k));
    }
    return g;
}
// Gain in dB of every tone of the grid in the stretch that starts at `at`.
std::vector<double> gridGains (const Grid& g, const Signal& out, int at)
{
    std::vector<double> d;
    for (double f : g.hz) d.push_back (db (std::abs (tone (out, at, g.size, kRate, f)) / 0.01));
    return d;
}
// Where the pattern stands, in octaves modulo one: the phase of the gain curve over the
// logarithm of frequency, for whole octaves.
double stand (const std::vector<double>& gain, int perOctave)
{
    Complex s = 0.0; const size_t n = gain.size() / (size_t) perOctave * (size_t) perOctave;
    for (size_t k = 0; k < n; ++k) s += std::max (gain[k], -30.0) * std::polar (1.0, -2.0 * kPi * (double) k / perOctave);
    return -std::arg (s) / (2.0 * kPi);
}

void endless()
{
    std::printf ("--- endless phaser\n");
    Unit u ("endless-phaser");
    // Almost standing still: the loop and the notches against the formula.
    u.set ("speed", 0.01);
    for (auto [feedback, mix, width] : { std::array { 0.0, 50.0, 60.0 }, std::array { 40.0, 50.0, 60.0 }, std::array { 100.0, 50.0, 0.0 }, std::array { 40.0, 100.0, 100.0 } })
    {
        u.set ("feedback", feedback).set ("mix", mix).set ("width", width);
        const double q = 6.0 * std::pow (0.8 / 6.0, width / 100.0);
        double worst = 0.0;
        for (double hz : { 60.0, 111.0, 200.0, 333.0, 512.0, 900.0, 1500.0, 3000.0, 6000.0, 12000.0 })
        {
            const double seconds = 0.4 + 0.5 * std::max (0.1, 8.0 / hz); // middle of the stretch response() looks at
            const double got = db (std::abs (response (u, hz))), want = db (std::abs (ladder (hz, 0.01 * seconds, q, feedback, mix)));
            worst = std::max (worst, std::abs (got - want));
        }
        between (text ("Feedback %.0f, Mix %.0f, Width %.0f: largest distance from the formula, dB", feedback, mix, width), worst, 0.0, 0.25);
    }

    // Thirty seconds of sweep, looked at ten times a second through 170 ms.
    u.set ("feedback", 40).set ("mix", 50).set ("width", 60).set ("speed", 0.25);
    const int per = 12, frames = 295, hop = 4800;
    const Grid g = makeGrid (frames * hop + 9600, 250.0, 250.0 * 15.5, per);
    for (int direction = 0; direction < 3; ++direction)
    {
        u.set ("direction", direction).settle();
        const Stereo out = u.run (g.in);
        for (int side = 0; side < 2; ++side)
        {
            const bool falls = direction == 1 || (direction == 2 && side == 1);
            const Signal& s = side == 0 ? out.l : out.r;
            std::vector<double> before = gridGains (g, s, 0); std::vector<double> marks { stand (before, per) };
            // Every single dip of the curve, followed from frame to frame.
            const auto dips = [] (const std::vector<double>& y)
            {
                std::vector<double> d;
                for (size_t k = 1; k + 1 < y.size(); ++k)
                    if (y[k] < y[k - 1] && y[k] <= y[k + 1]) d.push_back (((double) k + 0.5 * (y[k - 1] - y[k + 1]) / (y[k - 1] - 2.0 * y[k] + y[k + 1])) / per);
                return d;
            };
            std::vector<double> old = dips (before);
            int back = 0, followed = 0; double least = 1.0e9, most = 0.0;
            for (int f = 1; f < frames; ++f)
            {
                const std::vector<double> now = gridGains (g, s, f * hop);
                double step = stand (now, per) - marks.back(); step -= std::round (step);
                marks.push_back (marks.back() + step);
                const std::vector<double> fresh = dips (now);
                for (double a : old) for (double b : fresh) if (std::abs (a - b) < 0.3) { const double way = falls ? a - b : b - a; ++followed; back += way <= 0.0; least = std::min (least, way); most = std::max (most, way); }
                old = fresh;
            }
            const char* names[] { "Up", "Down", "Stereo" };
            const std::string who = std::string (names[direction]) + (side == 0 ? ", left" : ", right");
            near (who + ": notches that went back in 30 s, of " + std::to_string (followed) + " looks (specification: never)", back, 0.0, 0.0);
            within (who + ": octaves per second", (marks.back() - marks.front()) / ((frames - 1) * hop / kRate), falls ? -0.25 : 0.25, 1.0);
            if (direction == 0 && side == 0)
            {
                between ("slowest step of a notch in a tenth of a second, octaves (even would be 0.025)", least, 0.001, 0.025);
                const std::vector<double> a = gridGains (g, s, 48000), b = gridGains (g, s, 48000 + 192000);
                double worst = 0.0; for (size_t k = 0; k < a.size(); ++k) worst = std::max (worst, std::abs (a[k] - b[k]));
                between ("spectrum after one period, largest change, dB (specification: 0.5)", worst, 0.0, 0.5);
                between ("depth of the pattern, dB", curvePeak (a) - curveLow (a), 12.0, 60.0);
            }
        }
    }
}

// --- saucer warble ----------------------------------------------------------------------------------
void warble()
{
    std::printf ("--- saucer warble\n");
    Unit u ("warble-filter");
    // At rest: two all-pass pairs with the direct sound beside them, no loop, no delay but the one sample.
    u.set ("depth", 0);
    for (auto [q, mix] : { std::pair (2.0, 100.0), std::pair (0.5, 70.0), std::pair (12.0, 100.0) })
    {
        u.set ("q", q).set ("mix", mix);
        double worst = 0.0;
        for (double hz : { 100.0, 350.0, 600.0, 700.0, 850.0, 1400.0, 5000.0 })
        {
            const Complex a = 1.0 - 2.0 * band (seen (hz) / seen (700.0), q), late = std::polar (1.0, -2.0 * kPi * hz / kRate);
            const double dry = std::min (1.0, 2.0 - 0.02 * mix), wet = std::min (1.0, 0.02 * mix);
            const double want = std::abs (dry + wet * 1.1 / 1.2 * late * (1.0 + 0.2 * a * a)) / std::hypot (dry, wet);
            worst = std::max (worst, std::abs (db (std::abs (response (u, hz))) - db (want)));
        }
        between (text ("Depth 0, Q %.1f, Mix %.0f: largest distance from the formula, dB", q, mix), worst, 0.0, 0.1);
    }
    u.set ("q", 2).set ("mix", 100).set ("depth", 60);
    const auto ripple = [&u] (double hz, double speed)
    {
        u.settle();
        const Track t = follow (u.run (sine ((int) ((1.0 + 2.2 / speed) * kRate), kRate, hz, 0.05)).l, kRate, hz, 2, 48, (int) kRate);
        std::vector<double> g; for (const auto& v : t.v) g.push_back (db (std::abs (v) / 0.05));
        return g;
    };
    for (double hz : { 0.5, 1.5, 12.0 })
    {
        u.set ("speed", hz).settle();
        const Track t = follow (u.run (sine ((int) ((0.5 + 20.6 / hz) * kRate), kRate, 3000.0, 0.05)).l, kRate, 3000.0, 6, 24, (int) (0.5 * kRate));
        // A tone above the filter is weakest when the filter comes nearest, once per turn.
        std::vector<double> g; for (const auto& v : t.v) g.push_back (std::arg (v));
        for (size_t i = 1; i < g.size(); ++i) g[i] += 2.0 * kPi * std::round ((g[i - 1] - g[i]) / (2.0 * kPi));
        within (text ("Speed %.1f: rate over 20 cycles, Hz (specification: 1 %%)", hz), swing (g, 24.0 / kRate).hz, hz, 1.0);
    }
    u.set ("speed", 1.5);
    double mild = 0.0, wild = 1.0e9;
    for (double hz : { 350.0, 500.0, 700.0, 1000.0, 1400.0 })
    {
        u.set ("depth", 10); { const auto g = ripple (hz, 1.5); mild = std::max (mild, curvePeak (g) - curveLow (g)); }
        u.set ("depth", 100); { const auto g = ripple (hz, 1.5); wild = std::min (wild, curvePeak (g) - curveLow (g)); }
    }
    between ("Depth 10: largest ripple of five tones over a cycle, dB (specification: below 6)", mild, 0.5, 6.0);
    between ("Depth 100: smallest ripple of the same tones, dB (specification: above 15)", wild, 15.0, 80.0);
    // Pitch: a tone far above a narrow filter is only moved by the delay.
    for (auto [speed, depth, want] : { std::tuple (3.0, 100.0, 35.0), std::tuple (3.0, 50.0, 35.0 / 4.0) })
    {
        u.set ("freq", 150).set ("q", 12).set ("speed", speed).set ("depth", depth).settle();
        const Track t = follow (u.run (sine ((int) (2.0 * kRate), kRate, 3000.0, 0.05)).l, kRate, 3000.0, 6, 48, (int) (0.5 * kRate));
        double top = 0.0; for (size_t i = 2; i < t.v.size(); ++i) top = std::max (top, std::abs (std::arg (t.v[i] / t.v[i - 2])) / (2.0 * kPi * 0.002 * 3000.0));
        within (text ("Depth %.0f: largest change of pitch, cents", depth), 1200.0 * std::log2 (1.0 + top), want, 5.0);
    }
}

// --- twin sweep ------------------------------------------------------------------------------------------
// Centre of a band-pass from the phase of a tone below it.
std::vector<double> centres (const Signal& s, double hz, double q, int cycles, int hop, int from)
{
    std::vector<double> y;
    for (const auto& v : follow (s, kRate, hz, cycles, hop, from).v)
    {
        // Phase of the band-pass: atan (q (1 / x - x)), x being the frequency over the centre.
        const double t = std::tan (std::clamp (std::arg (v), -1.55, 1.55)) / q, x = 0.5 * (std::sqrt (t * t + 4.0) - t);
        y.push_back (std::log2 (seen (hz) / x));
    }
    return y;
}

void twin()
{
    std::printf ("--- twin sweep\n");
    Unit u ("twin-sweep");
    u.set ("mix", 100).set ("q", 0.7).set ("depth", 50).set ("level", 0);
    const Signal in = sine ((int) (21.6 / 2.0 * kRate), kRate, 800.0, 0.1);
    u.set ("speed", 2).settle();
    const Stereo o = u.run (in);
    const std::vector<double> l = centres (o.l, 800.0, 0.7, 2, 48, 4800), r = centres (o.r, 800.0, 0.7, 2, 48, 4800);
    within ("Speed 2: rate over 20 cycles, Hz (specification: 1 %)", swing (l, 0.001).hz, 2.0, 1.0);
    near ("phase between the centres of left and right, degrees (specification: 180 within 2)", degreesApart (harmonic (l, 0.001, 2.0), harmonic (r, 0.001, 2.0)), 180.0, 2.0);
    near ("Depth 50: octaves from end to end, left", curvePeak (l) - curveLow (l), 2.0, 0.03);
    near ("Depth 50: octaves from end to end, right", curvePeak (r) - curveLow (r), 2.0, 0.03);
    near ("middle of the sweep, octaves from 800 Hz", 0.5 * (curvePeak (l) + curveLow (l)) - std::log2 (seen (800.0)), 0.0, 0.03);
    for (double hz : { 0.2, 12.0 })
    {
        u.set ("speed", hz).settle();
        within (text ("Speed %.1f: rate, Hz", hz), swing (centres (u.run (sine ((int) ((hz < 1.0 ? 3.2 : 20.6) / hz * kRate), kRate, 800.0, 0.1)).l, 800.0, 0.7, 2, 48, 0), 0.001).hz, hz, 1.0);
    }
    u.set ("depth", 0);
    for (double q : { 0.7, 4.0, 15.0 })
    {
        u.set ("q", q);
        const double top = std::abs (response (u, 800.0));
        const auto corner = [&] (double a, double b) { for (int i = 0; i < 30; ++i) { const double m = std::sqrt (a * b); (std::abs (response (u, m)) > top / std::sqrt (2.0) ? a : b) = m; } return a; };
        within (text ("Q %.1f: bandwidth at 800 Hz, Hz (specification at Q 4: centre / 4 within 5 %%)", q), corner (800.0, 8000.0) - corner (800.0, 80.0), 800.0 / q, 5.0);
    }
}

// --- tumble filter ------------------------------------------------------------------------------------------
void tumble()
{
    std::printf ("--- tumble filter\n");
    Unit u ("tumble-filter");
    u.set ("q", 0.7).set ("depth", 70).set ("mix", 100);
    // The phase of a tone behind the low-pass says where its corner is.
    const auto corners = [&u] (double seconds, int hop)
    {
        u.settle();
        std::vector<double> y;
        for (const auto& v : follow (u.run (sine ((int) (seconds * kRate), kRate, 700.0, 0.1)).l, kRate, 700.0, 1, hop).v)
        {
            double phase = -std::arg (v); if (phase < 0.0) phase += 2.0 * kPi; // 0 to 180 degrees behind
            const double t = 0.7 / std::tan (phase), x = std::sqrt (t * t + 1.0) - t; // cot = q (1 - x x) / x
            y.push_back (std::log2 (seen (700.0) / x));
        }
        return y;
    };
    for (double speed : { 1.0, 4.0, 16.0 })
    {
        u.set ("speed", speed).set ("glide", 3);
        const std::vector<double> y = corners (12.0 / speed + 0.1, 24);
        std::vector<double> steps;
        for (size_t i = 4; i < y.size(); ++i) if (std::abs (y[i] - y[i - 4]) > 0.02 && (steps.empty() || (double) i / 2000.0 - steps.back() > 0.6 / speed)) steps.push_back ((double) i / 2000.0);
        within (text ("Speed %.0f: mean time between two steps, s (specification: 1 %%)", speed), (steps.back() - steps.front()) / std::round ((steps.back() - steps.front()) * speed), 1.0 / speed, 1.0);
        between (text ("Speed %.0f: steps found in twelve", speed), (double) steps.size(), 9.0, 13.0);
    }
    // Inside a step, from the end of the glide and the tone's own settling on.
    u.set ("speed", 2);
    {
        const std::vector<double> y = corners (10.0, 24);
        double worst = 0.0;
        for (int s = 0; s < 19; ++s) { double lo = 1.0e9, hi = -1.0e9; for (int i = s * 1000 + 60; i < s * 1000 + 990; ++i) { lo = std::min (lo, y[(size_t) i]); hi = std::max (hi, y[(size_t) i]); } worst = std::max (worst, hi - lo); }
        between ("frequency inside one step, change in percent (specification: 1)", 100.0 * (std::exp2 (worst) - 1.0), 0.0, 1.0);
    }
    // A hundred steps at the highest speed: even over 3.5 octaves around 700 Hz?
    u.set ("speed", 16);
    const std::vector<double> y = corners (400.0 / 16.0, 48);
    std::vector<double> x; for (int s = 0; s < 400; ++s) x.push_back ((y[(size_t) ((s + 0.8) * 62.5)] - std::log2 (seen (700.0))) / 3.5 + 0.5);
    between ("lowest of 400 throws, share of the range", curveLow (x), -0.005, 0.03);
    between ("highest of 400 throws, share of the range", curvePeak (x), 0.97, 1.005);
    for (int part = 0; part < 4; ++part)
    {
        std::array<int, 10> bins {}; for (int i = 0; i < 100; ++i) ++bins[(size_t) std::clamp ((int) (10.0 * x[(size_t) (part * 100 + i)]), 0, 9)];
        double chi = 0.0; for (int b : bins) chi += (b - 10.0) * (b - 10.0) / 10.0;
        between (text ("steps %.0f to %.0f in ten equal bins: chi-square (99 %% of even draws stay below 21.7)", part * 100 + 1.0, part * 100 + 100.0), chi, 0.5, 21.7);
    }
    double run = 0.0; for (int i = 1; i < 400; ++i) run += (x[(size_t) i] - 0.5) * (x[(size_t) i - 1] - 0.5) * 12.0 / 399.0;
    near ("one throw says nothing about the next: correlation", run, 0.0, 0.15);
    // Locked to a song that runs at another tempo than the clock started with, no step is lost or doubled.
    Unit s ("tumble-filter");
    s.set ("note", 7).set ("q", 0.7).tempo (100.0, true).settle(); // eighths at 100 bpm: 0.3 s
    s.run (Signal (9600));
    const Stereo o = s.run (sine ((int) (6.0 * kRate), kRate, 700.0, 0.1));
    std::vector<double> phase; for (const auto& v : follow (o.l, kRate, 700.0, 1, 48).v) phase.push_back (std::arg (v));
    std::vector<double> at; for (size_t i = 4; i < phase.size(); ++i) if (std::abs (std::remainder (phase[i] - phase[i - 4], 2.0 * kPi)) > 0.02 && (at.empty() || (double) i / 1000.0 - at.back() > 0.05)) at.push_back ((double) i / 1000.0);
    double off = 0.0; for (double t : at) if (t > 1.5) { const double beats = (t + 0.2) / 0.3; off = std::max (off, std::abs (beats - std::round (beats))); }
    between ("synchronised at 100 bpm: farthest step from its eighth, eighths", off, 0.0, 0.03);
    // The clock has just stepped when the song jumps to a place before that step. It is pulled
    // back over the edge and comes to it again: that is no new step.
    Unit p ("tumble-filter");
    p.set ("note", 13).set ("q", 0.7).tempo (60.0, true).settle(); // two beats, 2 s
    const Signal in = sine ((int) (8.0 * kRate), kRate, 700.0, 0.1);
    const int jump = (int) (4.08 * kRate);
    p.run (Signal (in.begin(), in.begin() + jump));
    p.tempo (48.24, true);                                         // 4.08 s are now 1.64 steps instead of 2.04
    std::vector<double> held; for (const auto& v : follow (p.run (Signal (in.begin() + jump, in.end())).l, kRate, 700.0, 1, 48).v) held.push_back (std::arg (v));
    double moved = 0.0; for (size_t i = 0; i < 1900; ++i) moved = std::max (moved, std::abs (std::remainder (held[i] - held[0], 2.0 * kPi)));
    between ("pulled back over an edge: change of the filter before the next one, radians", moved, 0.0, 0.01);
    double later = 0.0; for (size_t i = 1900; i < held.size(); ++i) later = std::max (later, std::abs (std::remainder (held[i] - held[0], 2.0 * kPi)));
    between ("  and the next one does change it", later, 0.05, 4.0);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "vibe") vibe();
    if (only.empty() || only == "endless") endless();
    if (only.empty() || only == "warble") warble();
    if (only.empty() || only == "twin") twin();
    if (only.empty() || only == "tumble") tumble();
    return finish();
}
