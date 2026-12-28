// The three bucket-brigade choruses without a published circuit: published table and
// manual figures, routing, companding, and the sweeps line by line.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

double tri (double p) { p -= std::floor (p); return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); }
double loudest (const std::vector<double>& v)  { return *std::max_element (v.begin(), v.end()); }
double quietest (const std::vector<double>& v) { return *std::min_element (v.begin(), v.end()); }

// --- still water ----------------------------------------------------------------------
// Both filters around the lines, from the specification's list of the pedal version.
double waterPhase (double hz)
{
    static const Nodal way ("V p\nC p a 1u\nR a 0 100k\nR a fa 10k\nC fa 0 470p\nR fa fb 10k\nC fb e 1.8n\nR fb fc 10k\nC fc 0 220p\nF fc e\n");
    static const Nodal back ("V p\nC p a 22n\nR a 0 340k\nR a fa 10k\nC fa 0 470p\nR fa fb 10k\nC fb e 1.8n\nR fb fc 10k\nC fc 0 220p\nF fc e\n");
    const Complex cut = 1.0 / Complex (1.0, -80.0 / hz);
    return std::arg (way.at (hz, "e") * back.at (hz, "e") * cut * resampled (hz, { 2 }));
}
void buttons (Unit& u, std::initializer_list<int> down)
{
    for (int i = 1; i <= 4; ++i) u.set ("sw" + std::to_string (i), 0);
    for (int i : down) u.set ("sw" + std::to_string (i), 1);
}
// Delay of one line in ms, every 5 ms: in stereo with one side silent the other line has nothing to say.
std::vector<double> water (Unit& u, bool right, double seconds, double about)
{
    const double hz = 400.0;
    u.settle();
    const Signal s = sine ((int) ((seconds + 0.5) * kRate), kRate, hz, 0.05), none (s.size());
    const Stereo y = right ? u.run (none, s) : u.run (s, none);
    auto d = delays (follow (right ? y.r : y.l, kRate, hz, 2, 240, 24000), hz, waterPhase (hz), 0.001 * about);
    for (double& v : d) v *= 1000.0;
    return d;
}

void still()
{
    std::printf ("--- still-water-chorus\n");
    struct Mode { std::initializer_list<int> down; double rest, sweep, hz; const char* name; };
    const Mode modes[] { { { 1 }, 10.0, 2.0, 0.25, "button 1" }, { { 2 }, 7.5, 2.5, 0.25, "button 2" }, { { 3 }, 7.5, 1.5, 0.5, "button 3" }, { { 4 }, 7.5, 1.5, 0.5, "button 4" },
                         { { 2, 3 }, 7.5, 2.5, 0.5, "buttons 2 and 3" }, { { 1, 4 }, 7.5, 2.0, 0.5, "buttons 1 and 4" } };
    for (const auto& m : modes)
    {
        Unit u ("still-water-chorus");
        buttons (u, m.down);
        u.set ("mix", 100).set ("input", 1);
        const double seconds = 2.2 / m.hz;
        // The tone tells a delay only up to 2.5 ms, so the first value has to be about right.
        const double start = m.sweep * tri (0.5 * m.hz);
        const auto a = water (u, false, seconds, m.rest + start), b = water (u, true, seconds, m.rest - start);
        const auto s = swing (a, 0.005);
        const std::string name = m.name;
        within (name + ": resting delay, ms", 0.5 * (s.high + s.low), m.rest, 1.0);
        within (name + ": sweep to either side, ms", 0.5 * (s.high - s.low), m.sweep, 2.0);
        double up = 0.0, last = 0.0; int n = 0;                      // one turn from crossing to crossing
        for (size_t i = 1; i < a.size(); ++i) if (a[i - 1] < m.rest && a[i] >= m.rest) { last = (double) i; if (n++ == 0) up = last; }
        within (name + ": rate, Hz", (n - 1) / ((last - up) * 0.005), m.hz, 1.0);
        std::vector<double> sum; for (size_t i = 0; i < a.size(); ++i) sum.push_back (a[i] + b[i]);
        between (name + ": delay A plus delay B over the cycle, change in percent", 100.0 * (loudest (sum) - quietest (sum)) / loudest (sum), 0.0, 1.0);
    }
    {
        Unit u ("still-water-chorus");
        u.set ("mix", 100).set ("input", 1);
        const auto wet = [&u] (double hz, double amp)
        {
            u.settle();
            const int n = (int) (std::max (0.3, 24.0 / hz) * kRate);
            const Signal s = sine (24000 + n, kRate, hz, amp);
            return db (rms (u.run (s, Signal (s.size())).l, 24000, n) / rms (s, 24000, n)); // the delay moves: no steady tone
        };
        const double middle = wet (1000.0, 0.1);
        double corner = 200.0; while (wet (corner, 0.1) > middle - 3.01 && corner > 20.0) corner *= 0.98;
        within ("high-pass ahead of the lines, Hz (published 80)", corner, 80.0, 15.0);
        double worst = 0.0;
        for (double d = -60.0; d <= 0.0; d += 10.0) worst = std::max (worst, std::abs (wet (1000.0, fromDb (d)) - middle));
        between ("compander round trip at 1 kHz, -60 to 0 dBFS, worst dB", worst, 0.0, 0.5);
        // Between compressor and expander every loss counts twice: both filters of the pedal
        // version, solved from their parts, and the staircase of a clock around 51 kHz.
        const auto paper = [] (double hz)
        {
            static const Nodal filter ("V p\nR p fa 10k\nC fa 0 470p\nR fa fb 10k\nC fb e 1.8n\nR fb fc 10k\nC fc 0 220p\nF fc e\n");
            const double x = kPi * hz / 51.2e3;
            return db (0.85) + 4.0 * filter.gain (hz, "e") + 2.0 * db (std::sin (x) / x) + db (std::abs (resampled (hz, { 2 })));
        };
        for (double hz : { 1000.0, 4000.0, 9000.0 }) near (text ("one line against the direct sound at %.0f Hz, dB", hz), wet (hz, 0.05), paper (hz), hz > 5000.0 ? 0.8 : 0.4);
    }
    {
        // Mix 0 leaves the direct sound: own side, and the other one upside down.
        Unit u ("still-water-chorus");
        u.set ("mix", 0).set ("input", 1);
        const auto direct = [&u] (int button, double hz, bool other)
        {
            buttons (u, { button });
            u.settle();
            const Signal s = sine (48000, kRate, hz, 0.1);
            const Stereo y = u.run (s, Signal (s.size()));
            return tone (other ? y.r : y.l, 24000, 24000, kRate, hz) / 0.1;
        };
        near ("button 4: own direct sound against button 3, dB (published -10)", db (std::abs (direct (4, 1000.0, false))) - db (std::abs (direct (3, 1000.0, false))), -10.0, 0.1);
        const Complex cross = direct (1, 6000.0, true) / direct (1, 6000.0, false);
        near ("share of the other side at 6 kHz", std::abs (cross), 0.35 / std::abs (Complex (1.0, -0.1)), 0.01);
        near ("and its phase, degrees", std::abs (std::arg (cross)) * 180.0 / kPi, 180.0 - std::atan (0.1) * 180.0 / kPi, 2.0);
        near ("share of the other side at 100 Hz, dB", db (std::abs (direct (1, 100.0, true) / direct (1, 100.0, false))), db (0.35 / std::abs (Complex (1.0, -6.0))), 0.3);
    }
    {
        Unit u ("still-water-chorus");
        buttons (u, {});
        u.settle();
        const Signal in = noise (24000, 0.3, 5);
        const Stereo y = u.run (in);
        // Only the resampler of the block is left: a tone comes out as it went in.
        near ("no button: 3 kHz passes, dB", db (std::abs (response (u, 3000.0))), 0.0, 0.01);
        near ("no button: level of noise, dB", db (rms (y.l, 4800, 19200) / rms (in, 4800, 19200)), 0.0, 0.1);
        u.settle();
        const Stereo m = u.run (in, Signal (24000));
        double apart = 0.0; for (size_t i = 0; i < in.size(); ++i) apart = std::max (apart, (double) std::abs (m.l[i] - m.r[i]));
        between ("mono input: both sides get the sum, dB", db (apart), -400.0, -100.0);
        buttons (u, { 1 });
        u.set ("noise", 0).settle();
        between ("Noise 0, dBFS", db (rms (u.run (Signal (48000)).l, 24000, 24000)), -400.0, -110.0);
        u.set ("noise", 100).settle();
        between ("Noise 100, dBFS", db (rms (u.run (Signal (48000)).l, 24000, 24000)), -90.0, -40.0);
        // In mono hardly any pitch moves: the sum of both sides against one line alone.
        u.set ("noise", 0).set ("input", 0).set ("mix", 100);
        const auto drift = [&u] (bool sum)
        {
            u.settle();
            Stereo z = u.run (sine (240000, kRate, 100.0, 0.05), sum ? sine (240000, kRate, 100.0, 0.05) : Signal (240000));
            if (sum) for (size_t i = 0; i < z.l.size(); ++i) z.l[i] += z.r[i];
            const auto d = delays (follow (z.l, kRate, 100.0, 2, 480, 24000), 100.0, 0.0, 0.0); double most = 0.0;
            for (size_t i = 10; i < d.size(); ++i) most = std::max (most, std::abs (d[i] - d[i - 10]) / 0.1);
            return 1200.0 * std::log2 (1.0 + most);
        };
        const double both = drift (true);
        u.set ("input", 1);
        between ("100 Hz: pitch movement of both sides together, cents", both, 0.0, 0.3);
        within ("100 Hz: of one line alone, cents (4 x 0.25 Hz x 2 ms)", drift (false), 1200.0 * std::log2 (1.002), 5.0);
    }
}

// --- mirror -----------------------------------------------------------------------------
void mirror()
{
    std::printf ("--- mirror-chorus\n");
    {
        Unit u ("mirror-chorus");
        u.set ("mix", 100).set ("type", 1).set ("depth", 0);
        const auto wet = [&u] (double hz) { return db (std::abs (response (u, hz, 0.05))); };
        const double middle = wet (1000.0);
        double most = -100.0, least = 100.0; for (double hz : { 100.0, 150.0, 300.0, 700.0, 2000.0, 3500.0, 5000.0 }) { most = std::max (most, wet (hz) - middle); least = std::min (least, wet (hz) - middle); }
        between ("wet response 100 Hz to 5 kHz against 1 kHz: highest, dB (published +/-3)", most, -3.0, 3.0);
        between ("and lowest, dB", least, -3.0, 0.0);
        between ("one octave outside at 50 Hz, dB", wet (50.0) - middle, -20.0, -5.0);
        between ("one octave outside at 10 kHz, dB", wet (10000.0) - middle, -40.0, -12.0);
        const auto distortion = [&u] (double volts)
        {
            u.settle();
            const Signal y = u.run (sine (96000, kRate, 100.0, volts * std::sqrt (2.0) / kFull)).l;
            double sum = 0.0; for (int h = 2; h < 10; ++h) sum += std::norm (tone (y, 48000, 48000, kRate, 100.0 * h));
            return 100.0 * std::sqrt (sum) / std::abs (tone (y, 48000, 48000, kRate, 100.0));
        };
        double volts = 0.2; while (distortion (volts) < 1.0 && volts < 5.0) volts *= 1.02;
        within ("input for 1 % distortion at 100 Hz, V rms (published 1.1)", volts, 1.1, 20.0);
        u.set ("headroom", 6);
        double less = 0.1; while (distortion (less) < 1.0 && less < 5.0) less *= 1.02;
        near ("Headroom 6: that much less is needed, dB", db (volts / less), 6.0, 0.3);
        u.set ("headroom", 0).set ("type", 0).settle();
        // Noise of both lines in 20 kHz against the level of 1 % distortion.
        const Signal quiet = u.run (Signal (96000)).l;
        near ("signal to noise, fully wet, dB (published 82)", db (1.1 / (rms (quiet, 24000, 72000) * kFull)), 82.0, 5.0);
        u.set ("mix", 0);
        near ("dry gain at 1 kHz, dB (published 0)", db (std::abs (response (u, 1000.0))), 0.0, 0.05);
        u.set ("mix", 50).set ("type", 1);
        between ("Effect Level 50 keeps the dry signal: notches down to, dB", [&u] { double deepest = 100.0; for (double hz = 400.0; hz < 800.0; hz += 5.0) deepest = std::min (deepest, db (std::abs (response (u, hz, 0.02, 0.1)))); return deepest; }(), -20.0, -8.0);
    }
    {
        // Two lines whose clocks follow a triangle, up and down. What leaves now came in 512 periods of the clock ago.
        Unit u ("mirror-chorus");
        const double rate = 0.5, half = 3.5 / (1.0 + rate / 1.2);
        u.set ("mix", 100).set ("depth", 100).set ("rate", rate).settle();
        const int n = (int) (4.4 * kRate);
        constexpr double fine = 20.0e-6;
        std::vector<double> turns[2];
        for (int line = 0; line < 2; ++line) { double sum = 0.0; for (double t = 0.0; t < 4.5; t += fine) { turns[line].push_back (sum); sum += fine * 512.0e3 / (6.0 + (line == 0 ? half : -half) * tri (rate * (t + 0.5 * fine))); } }
        const auto lag = [&] (int line, double t)
        {
            const auto& y = turns[line];
            const double p = t / fine; const size_t k = (size_t) p;
            const double then = y[k] + (p - (double) k) * (y[k + 1] - y[k]) - 512.0;
            const size_t j = (size_t) (std::lower_bound (y.begin(), y.end(), then) - y.begin());
            return t - fine * ((double) j - (y[j] - then) / (y[j] - y[j - 1]));
        };
        std::vector<double> together ((size_t) (n / 48 - 520), 1.0);
        double worst = 0.0;
        for (double hz : { 700.0, 1100.0, 1700.0 })
        {
            u.settle();
            const Track t = follow (u.run (sine (n, kRate, hz, 0.02)).l, kRate, hz, 1, 48, 24000);
            double top = 0.0; for (const auto& v : t.v) top = std::max (top, std::abs (v));
            for (size_t i = 0; i < std::min (t.v.size(), together.size()); ++i)
            {
                const double at = t.first + (double) i * t.step;
                const double want = std::abs (std::cos (kPi * hz * (lag (0, at) - lag (1, at)))), got = std::abs (t.v[i]) / top;
                worst = std::max (worst, std::abs (got - want));
                together[i] = std::min (together[i], got);
            }
        }
        between ("Dual, fully wet: level of three tones against two mirrored lines, worst error", worst, 0.0, 0.04);
        // Only where the lines meet are all three at full height.
        int meetings = 0; bool inside = false;
        for (size_t i = 0; i < 2000; ++i) { const bool now = together[i] > 0.97; if (now && ! inside) ++meetings; inside = now; }
        yes ("the lines meet twice per cycle", meetings == 2);
    }
    {
        Unit u ("mirror-chorus");
        u.set ("mix", 100).set ("type", 1).set ("rate", 1).set ("depth", 60).settle();
        const auto s = swing (delays (follow (u.run (sine (48000 * 11, kRate, 300.0, 0.05)).l, kRate, 300.0, 1, 48, 24000), 300.0, 0.0, 0.006), 0.001);
        within ("Rate 1 Hz", s.hz, 1.0, 0.5);
        within ("Depth 60: whole sweep, ms", 1000.0 * (s.high - s.low), 0.6 * 7.0 / (1.0 + 1.0 / 1.2), 2.0);
        u.set ("spread", 180).settle();
        const Stereo y = u.run (sine (96000, kRate, 300.0, 0.05));
        const auto l = delays (follow (y.l, kRate, 300.0, 1, 48, 24000), 300.0, 0.0, 0.006), r = delays (follow (y.r, kRate, 300.0, 1, 48, 24000), 300.0, 0.0, 0.006);
        std::vector<double> sum; for (size_t i = 0; i < l.size(); ++i) sum.push_back (1000.0 * (l[i] + r[i]));
        between ("Spread 180: the sides move against each other, change of their sum in ms", loudest (sum) - quietest (sum), 0.0, 0.05);
    }
}

// --- three lines ----------------------------------------------------------------------------
// The left line alone: with the others at rest, left and right output give two equations.
std::vector<double> leftLine (Unit& u, double seconds, double start = 7.5)
{
    const double hz = 1000.0; // rests of 7.5 and 8.5 ms are one period apart
    u.set ("centre", 0).set ("right", 0).set ("mix", 100).set ("output", 1).settle();
    const Stereo y = u.run (sine ((int) ((0.5 + seconds) * kRate), kRate, hz, 0.02));
    const Track l = follow (y.l, kRate, hz, 1, 48, 24000), r = follow (y.r, kRate, hz, 1, 48, 24000);
    // Right output: centre and right line, both resting whole periods apart, so half of it is the centre line.
    Track only = l;
    for (size_t i = 0; i < only.v.size(); ++i) only.v[i] -= 0.5 * r.v[i];
    // What the centre line adds to 8.5 ms is the phase of the filters.
    const double filters = std::arg (r.v[0]) + 2.0 * kPi * hz * 0.0085;
    auto d = delays (only, hz, filters, 0.001 * start);
    for (double& v : d) v *= 1000.0;
    return d;
}

void three()
{
    std::printf ("--- three-line-chorus\n");
    for (auto [rate, seconds] : { std::pair (0.03, 70.0), std::pair (0.5, 10.0), std::pair (7.45, 3.0) })
    {
        Unit u ("three-line-chorus");
        u.set ("rate", rate).set ("left", 100);
        const double half = 2.5 / (1.0 + rate / 1.2);
        const auto s = swing (leftLine (u, seconds, 7.5 + half * std::sin (2.0 * kPi * rate * 0.5)), 0.001);
        within (text ("manual oscillator at %.2f, Hz", rate), s.hz, rate, 1.0);
        within (text ("at %.2f Hz: sweep to either side, ms", rate), 0.5 * (s.high - s.low), half, 2.0);
        within (text ("at %.2f Hz: resting delay, ms", rate), 0.5 * (s.high + s.low), 7.5, 1.0);
        between (text ("at %.2f Hz: delay stays above, ms", rate), s.low, 5.0 - 0.05, 12.0);
    }
    {
        // The fixed pair: 2.2 ms at 0.2 Hz and 0.12 ms at 5 Hz.
        Unit u ("three-line-chorus");
        u.set ("lfo", 1).set ("left", 100).set ("rate", 1.7);
        const auto d = leftLine (u, 20.0);
        const auto part = [&d] (double hz) { Complex c = 0.0; for (size_t i = 0; i < 20000; ++i) c += d[i] * std::polar (1.0, -2.0 * kPi * hz * 0.001 * (double) i); return std::abs (c) * 2.0 / 20000.0; };
        within ("Preset: sweep at 0.2 Hz, ms", part (0.2), 2.2, 2.0);
        within ("Preset: sweep at 5 Hz, ms", part (5.0), 0.12, 3.0);
        between ("Preset: nothing at the manual rate, ms", part (1.7), 0.0, 0.005);
        u.set ("lfo", 2);
        const auto both = leftLine (u, 20.0);
        const auto share = [&both] (double hz) { Complex c = 0.0; for (size_t i = 0; i < 20000; ++i) c += both[i] * std::polar (1.0, -2.0 * kPi * hz * 0.001 * (double) i); return std::abs (c) * 2.0 / 20000.0; };
        within ("Both: 0.7 of the slow sine, ms", share (0.2), 0.7 * 2.2, 2.0);
        within ("Both: and 0.7 of the manual one, ms", share (1.7), 0.7 * 2.5 / (1.0 + 1.7 / 1.2), 2.0);
        u.set ("lfo", 3);
        const auto still = leftLine (u, 3.0);
        between ("Off: the delay stands still, ms", loudest (still) - quietest (still), 0.0, 0.001);
    }
    {
        // Routing: move one line and look for it in the outputs.
        const auto residue = [] (const char* line, bool right, int output)
        {
            Stereo y[2]; int k = 0;
            for (double depth : { 0.0, 100.0 })
            {
                Unit u ("three-line-chorus");
                u.set ("left", 0).set ("centre", 0).set ("right", 0).set ("mix", 100).set ("rate", 2).set ("output", output).set (line, depth).settle();
                y[k++] = u.run (noise (48000, 0.2, 11));
            }
            const Signal &a = right ? y[0].r : y[0].l, &b = right ? y[1].r : y[1].l;
            double e = 0.0, p = 1.0e-30; for (size_t i = 0; i < a.size(); ++i) { e += std::pow ((double) a[i] - b[i], 2.0); p += std::pow ((double) a[i], 2.0); }
            return 10.0 * std::log10 (e / p + 1.0e-30);
        };
        between ("stereo: right line in the left output, dB (published: none)", residue ("right", false, 1), -300.0, -60.0);
        between ("stereo: left line in the right output, dB", residue ("left", true, 1), -300.0, -60.0);
        between ("stereo: left line in the left output, dB", residue ("left", false, 1), -10.0, 10.0);
        between ("stereo: centre line in the left output, dB", residue ("centre", false, 1), -10.0, 10.0);
        between ("stereo: centre line in the right output, dB", residue ("centre", true, 1), -10.0, 10.0);
        between ("mono: right line in the left output, dB", residue ("right", false, 0), -10.0, 10.0);
    }
    {
        Unit u ("three-line-chorus");
        u.set ("left", 0).set ("centre", 0).set ("right", 0).set ("mix", 100).set ("level", 0);
        const auto wet = [&u] (double hz, double amp) { u.settle(); return db (std::abs (tone (u.run (sine (48000, kRate, hz, amp)).l, 24000, 24000, kRate, hz)) / amp); };
        const double middle = wet (1000.0, 0.1);
        double worst = 0.0; for (double d = -60.0; d <= 0.0; d += 10.0) worst = std::max (worst, std::abs (wet (1000.0, fromDb (d)) - middle));
        between ("compander round trip at 1 kHz, -60 to 0 dBFS, worst dB", worst, 0.0, 0.5);
        const double plain = wet (6000.0, 0.02), low = wet (300.0, 0.02);
        u.set ("enhance", 3);
        const Complex j (0.0, 6000.0 / 3000.0);
        near ("Enhance All at 6 kHz, dB", wet (6000.0, 0.02) - plain, db (std::abs (1.0 + j / (1.0 + j))), 0.4);
        near ("Enhance All at 300 Hz, dB", wet (300.0, 0.02) - low, 0.0, 0.3);
        u.set ("enhance", 1);
        const double sides = wet (6000.0, 0.02) - plain;
        u.set ("enhance", 2);
        const double centre = wet (6000.0, 0.02) - plain;
        between ("Enhance Sides and Centre each lift one of the two lines, dB", std::min (sides, centre), 1.0, 5.0);
        Unit v ("three-line-chorus");
        v.set ("mix", 0).set ("level", 0).settle();
        const Signal a = noise (24000, 0.2, 1), b = noise (24000, 0.2, 2);
        const Stereo y = v.run (a, b);
        near ("Mix 0: the direct sound stays stereo, side against side", [&] { double c = 0.0, p = 0.0, q = 0.0; for (size_t i = 0; i < y.l.size(); ++i) { c += (double) y.l[i] * y.r[i]; p += (double) y.l[i] * y.l[i]; q += (double) y.r[i] * y.r[i]; } return c / std::sqrt (p * q); }(), 0.0, 0.03);
    }
}
} // namespace

int main()
{
    still();
    mirror();
    three();
    return finish();
}
