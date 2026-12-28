// The filters that move by themselves: random steps, a clocked photocell, and two
// mirrored band-passes. Circuits are measured standing still; the movement is
// measured from the sound.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/DiceCircuit.h"

using namespace filtertest;
using namespace mr;

namespace
{
Signal ring (filter::Network& net, int output, double fs, double amp = 1.0e-3)
{
    net.reset();
    Signal h ((size_t) fs);
    for (size_t i = 0; i < h.size(); ++i) { net.process (i == 0 ? amp : 0.0); h[i] = (float) (net.out (output) / amp); }
    return h;
}
// Impulses at a steady distance; the pitch of each answer tells where the filter is.
Signal clicks (int n, int apart, double amp) { Signal s ((size_t) n, 0.0f); for (int i = 0; i < n; i += apart) s[(size_t) i] = (float) amp; return s; }
double centreOf (const Signal& s, int from, int n, double lo, double hi)
{
    // Coarse search, then a parabola through the three highest points.
    double best = -1.0, x = 0.0;
    const double step = 0.02;
    const auto level = [&] (double t) { return db (std::abs (transform (s, 48000.0, std::exp (t), from, n))); };
    for (double t = std::log (lo); t < std::log (hi); t += step) { const double v = std::abs (transform (s, 48000.0, std::exp (t), from, n)); if (v > best) { best = v; x = t; } }
    const double a = level (x - step), b = level (x), c = level (x + step);
    return std::exp (x + 0.5 * step * (a - c) / (a - 2.0 * b + c));
}
double correlation (const std::vector<double>& a, const std::vector<double>& b)
{
    double ma = 0.0, mb = 0.0, ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t i = 0; i < a.size(); ++i) { ma += a[i] / (double) a.size(); mb += b[i] / (double) a.size(); }
    for (size_t i = 0; i < a.size(); ++i) { ab += (a[i] - ma) * (b[i] - mb); aa += (a[i] - ma) * (a[i] - ma); bb += (b[i] - mb) * (b[i] - mb); }
    return ab / std::sqrt (aa * bb);
}

void dice()
{
    std::puts ("--- filter.dice: the circuit standing still");
    const double fs = 192000.0;
    const auto still = [&] (double amps, double ohms, int output)
    {
        filter::Netlist list; const auto parts = filter::describeDice (list);
        filter::Network net; net.prepare (list, fs);
        net.setOhms (parts.resonance, ohms); net.setBias (parts.first, amps); net.setBias (parts.second, amps);
        return Response (ring (net, output, fs), fs);
    };
    for (double ua : { 3.0, 10.0, 60.0 })
    {
        const auto p = still (ua * 1.0e-6, 1.0e6, 0).peak (60.0 * ua, 140.0 * ua);
        share ("centre per microampere at " + std::to_string ((int) ua) + " uA, Hz", p.hz / ua, 95.8, 3.0);
        near ("  peak gain, dB", p.db, 19.7, 0.4);
        share ("  Q", p.q, 9.6, 6.0);
    }
    share ("Q with 330 k", still (10.0e-6, 330.0e3, 0).peak (500.0, 1800.0).q, 3.2, 8.0);
    share ("Q with 3.3 M", still (10.0e-6, 3.3e6, 0).peak (800.0, 1150.0).q, 31.2, 8.0);
    {
        // The whole curve from the nodes: s C3 q = gm (lp - x), s C5 lp = -gm y.
        const Response r = still (10.0e-6, 1.0e6, 0);
        double worst = 0.0;
        for (double hz : { 100.0, 500.0, 900.0, 958.0, 1050.0, 3000.0, 9000.0 })
        {
            const Complex s (0.0, 2.0 * kPi * hz);
            const double gm = 10.0e-6 / (2.0 * 0.02585), y = 3.3e3 / 103.3e3, sum = 1.0e-5 + 1.0 / 3.3e3 + 1.0e-6;
            const Complex v = s * 47.0e-9 * 100.0e3 / (1.0 + s * 47.0e-9 * 100.0e3);           // up to the follower
            const Complex load = 1.0 / (1.0 / 100.0e3 + 1.0 / 103.2e3);                          // track and divider behind 0.15 uF
            const Complex v1 = v * load / (load + 1.0 / (s * 0.15e-6));
            const Complex q = -gm * v1 * 1.0e-5 / sum / (s * 1.0e-9 + gm * 1.0e-6 / sum + gm * gm * y / (s * 33.0e-9));
            const Complex out = q * 100.0e3 / (100.0e3 + 3.3e3 + 1.0 / (s * 0.15e-6));
            worst = std::max (worst, std::abs (r.gainDb (hz) - db (std::abs (out))));
        }
        between ("curve at 10 uA against the node equations, dB", worst, 0.0, 0.1);
    }

    std::puts ("--- filter.dice: the block");
    Subject u ("filter.dice");
    u.set ("level", 0.0).set ("source", 1).set ("range", 0.0);
    share ("Envelope without a signal: centre, Hz", Response (u, false, 1.0, 2.0e-4).peak (250.0, 650.0).hz, 402.0, 6.0);
    {
        // LP and HP are derived: unity in their pass bands, the same peak as Q asks for.
        const Response lp (u.set ("output", 0), false, 1.0, 2.0e-4), hp (u.set ("output", 2), false, 1.0, 2.0e-4), bp (u.set ("output", 1), false, 1.0, 2.0e-4);
        // Below the pass band the two coupling capacitors take their share: 47 nF into 100 k,
        // 0.15 uF into the range pot beside the divider.
        const auto coupled = [] (double hz, double ohms, double farads) { const double x = 2.0 * kPi * hz * ohms * farads; return x / std::sqrt (1.0 + x * x); };
        const double u2 = (60.0 / 402.0) * (60.0 / 402.0);
        near ("LP at 60 Hz, dB", lp.gainDb (60.0), db (coupled (60.0, 100.0e3, 47.0e-9) * coupled (60.0, 1.0 / (1.0 / 100.0e3 + 1.0 / 103.2e3), 0.15e-6) / (1.0 - u2)), 0.3);
        near ("HP at 6 kHz, dB", hp.gainDb (6000.0), 0.0, 0.3);
        between ("LP two octaves above, dB", lp.gainDb (1608.0), -25.0, -22.0);
        between ("HP two octaves below, dB", hp.gainDb (100.0), -25.0, -22.0);
        near ("LP and BP peaks agree, dB", lp.peak (300.0, 550.0).db, bp.peak (300.0, 550.0).db, 0.6);
    }
    {
        // A steady tone holds the envelope at a voltage, and 22 k and the two amplifiers turn
        // that into a current: 95.8 Hz for every microampere on top of the idle one.
        constexpr double range = 0.5, amp = 0.006;
        filter::DiceDetector alone; alone.prepare (192000.0);
        double volts = 0.0;
        for (int i = 0; i < 192000 * 3; ++i) volts = alone.process (amp * kVolts * std::sin (2.0 * kPi * 300.0 * i / 192000.0), range);
        const double want = 95.8e6 * (4.2e-6 + 0.5 * volts / 22.0e3);
        Subject v ("filter.dice");
        v.set ("source", 1).set ("range", 10.0 * range);
        const Signal pilot = sine (144000 + 9600, 48000.0, 300.0, amp);
        Signal both = pilot; both[144000] += 1.0e-4f;
        const Signal a = v.settle().run (both).l, b = v.settle().run (pilot).l;
        Signal h (9600); for (size_t i = 0; i < h.size(); ++i) h[i] = (a[i + 144000] - b[i + 144000]) / 1.0e-4f;
        share ("a tone that holds the envelope at " + std::to_string (volts).substr (0, 5) + " V: centre, Hz", Response (h, 48000.0).peak (want * 0.6, want * 1.6).hz, want, 4.0);
    }
    {
        // Louder is brighter, and the sensitivity knob does it.
        const auto brightness = [&] (double range)
        {
            u.set ("output", 1).set ("range", range).settle();
            const Signal out = u.run (noise (48000, 0.2, 12)).l;
            double low = 0.0, high = 0.0;
            for (double hz = 100.0; hz < 12000.0; hz *= 1.06) (hz < 1200.0 ? low : high) += std::norm (transform (out, 48000.0, hz, 24000, 24000));
            return 10.0 * std::log10 (high / low);
        };
        between ("Filter Range 10 against 0 on the same signal, dB brighter", brightness (10.0) - brightness (0.0), 10.0, 80.0);
        filter::DiceDetector d; d.prepare (48000.0);
        int n = 0; while (d.value() < 8.0 * 0.6321 && n < 48000) { d.process (-1.0, 1.0); ++n; }
        share ("detector attack to 63 %, ms", n / 48.0, 15.5, 5.0);
        d.setValue (8.0); n = 0; while (d.value() > 8.0 / std::exp (1.0) && n < 96000) { d.process (0.0, 1.0); ++n; }
        share ("detector release to 37 %, ms", n / 48.0, 470.0, 5.0);
    }
    {
        // Random source: 1000 steps at 20 per second, one impulse in the middle of each.
        u.set ("source", 0).set ("freq", 5.0).set ("q", 7.0).set ("speed", 20.0).settle();
        constexpr int steps = 1000, size = 2400;
        std::vector<double> hz;
        Signal in ((size_t) (steps * size), 0.0f);
        for (int k = 0; k < steps; ++k) in[(size_t) (k * size + 300)] = 2.0e-4f;
        const Signal out = u.run (in).l;
        for (int k = 0; k < steps; ++k) hz.push_back (centreOf (out, k * size + 300, 1800, 150.0, 2600.0));
        double lowest = 1.0e9, highest = 0.0, mean = 0.0; int bins[5] {};
        for (double f : hz) { lowest = std::min (lowest, f); highest = std::max (highest, f); mean += f / steps; ++bins[std::clamp ((int) ((f - 250.0) / 300.0), 0, 4)]; }
        near ("lowest of 1000 steps, Hz", lowest, 250.0, 15.0);
        near ("highest of 1000 steps, Hz", highest, 1750.0, 60.0);
        near ("mean, Hz: even in hertz", mean, 1000.0, 45.0);
        double chi = 0.0; for (int b : bins) chi += (b - 200.0) * (b - 200.0) / 200.0;
        between ("spread over five equal ranges, chi square with 4 degrees", chi, 0.0, 13.3);
        std::vector<double> a (hz.begin(), hz.end() - 1), b (hz.begin() + 1, hz.end());
        between ("correlation of neighbouring steps", std::abs (correlation (a, b)), 0.0, 0.1);
        // Two impulses inside one step find the same centre: no glide.
        in.assign (48000, 0.0f); for (int k = 0; k < 20; ++k) in[(size_t) (k * size + 40)] = in[(size_t) (k * size + 1300)] = 2.0e-4f;
        const Signal twice = u.settle().run (in).l;
        double drift = 0.0;
        for (int k = 0; k < 20; ++k) drift = std::max (drift, std::abs (std::log2 (centreOf (twice, k * size + 1300, 1050, 150.0, 2600.0) / centreOf (twice, k * size + 40, 1050, 150.0, 2600.0))));
        between ("start and end of a step apart by, octaves", drift, 0.0, 0.06);
        // Number of steps in ten seconds at 6 per second, from the changes of pitch.
        u.set ("speed", 6.0).settle();
        const Signal slow = u.run (clicks (480000, 480, 2.0e-4)).l;
        int changes = 0; double last = 0.0;
        for (int k = 0; k + 2 < 1000; ++k) { const double f = centreOf (slow, k * 480, 480, 150.0, 2600.0); if (last > 0.0 && std::abs (std::log2 (f / last)) > 0.02) { ++changes; last = 0.0; } else last = f; }
        between ("steps heard in ten seconds at 6 per second", changes, 54, 60);
    }
    {
        Subject d ("filter.dice");
        d.set ("source", 1).set ("range", 0.0).set ("freq", 8.0);
        between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
        d.set ("range", 4.0).set ("freq", 5.0);
        between ("  with the envelope moving the filter", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
        Subject c ("filter.dice");
        between ("share of one core, %", cost (c), 0.0, 6.0);
    }
}

void stepWah()
{
    std::puts ("--- filter.step-wah: against a second copy of the circuit in core/Circuit");
    // Peaks of the specification for five resistances of the photocell.
    const auto build = [] (circuit::Circuit& c, double cell)
    {
        circuit::BjtModel q; q.is = 1.0e-14; q.bf = 180.0; q.br = 2.0;
        c.input ("in"); c.supply ("vcc", "0", 9.0); c.R ("in", "0", 1.0e6); c.C ("in", "a", 1.0e-7); c.R ("a", "b", 330.0e3); c.bjt ("c", "b", "0", q); c.R ("b", "c", 2.7e6);
        c.R ("vcc", "s", 470.0); c.C ("s", "0", 1.0e-5); c.R ("s", "c", 1.0e4); c.C ("c", "t", 1.0e-7); c.R ("b", "m", 180.0e3); c.R ("m", "t", 180.0e3); c.C ("m", "r", 1.5e-8); c.R ("r", "0", 33.0e3);
        c.C ("b", "n", 2.2e-9); c.C ("n", "t", 1.5e-8); c.R ("n", "0", cell); c.C ("c", "x", 1.0e-7); c.R ("x", "o", 1.0e5); c.C ("x", "o", 2.2e-9); c.R ("o", "0", 470.0e3);
        c.output ("o"); c.output ("c"); return c.prepare (96000.0);
    };
    Subject u ("filter.step-wah");
    u.set ("level", 0.0).set ("speed", 0.5).set ("q", 5.0);
    // Pattern "rise" starts at the 10 k end; "fall" at 470 ohm. The cell starts settled.
    const auto first = [&] (double pattern) { return Response (u.set ("freq", pattern), false, 0.5, 2.0e-3).peak (250.0, 2200.0); };
    const auto low = first (0.0), high = first (1.5);
    share ("photocell at 10 k: peak, Hz", low.hz, 389.0, 4.0);  near ("  dB", low.db, 13.6, 0.5);
    share ("photocell at 470 ohm: peak, Hz", high.hz, 1454.0, 4.0); near ("  dB", high.db, 9.4, 0.5);
    for (const auto& [ohms, hz, gain] : { std::tuple (470.0, 1454.0, 9.4), std::tuple (1000.0, 1093.0, 11.5), std::tuple (2200.0, 776.0, 13.3), std::tuple (4700.0, 549.0, 14.2), std::tuple (10000.0, 389.0, 13.6) })
    {
        circuit::Circuit c; if (! build (c, ohms)) { yes ("core circuit", false); return; }
        Signal h (48000); for (size_t i = 0; i < h.size(); ++i) h[i] = (float) (c.process (i == 0 ? 0.01 : 0.0) / 0.01);
        const auto p = Response (std::move (h), 96000.0).peak (250.0, 2200.0);
        share ("reference circuit, " + std::to_string ((int) ohms) + " ohm: peak, Hz", p.hz, hz, 4.0);
        near ("  dB", p.db, gain, 0.5);
        if (ohms == 470.0)
        {
            c.reset(); c.process (0.0); near ("collector at rest, V", c.out (1), 5.55, 0.2);
            // A loud tone through block and reference while the cell stands still.
            const Signal in = sine (24000, 48000.0, 330.0, 0.25);
            const Signal got = u.settle().run (in).l;
            dsp::Oversampler over; over.setFactor (2);
            c.reset(); double error = 0.0, power = 0.0;
            for (size_t i = 0; i < in.size(); ++i) { const double want = over.process (in[i] * kVolts, [&] (double x) { return c.process (x); }) / kVolts; error += (got[i] - want) * (got[i] - want); power += want * want; }
            between ("loud tone, block against the reference, dB", 10.0 * std::log10 (error / power), -400.0, -60.0);
        }
        if (ohms == 2200.0) { c.reset(); Signal s (48000); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (c.process (i == 0 ? 0.01 : 0.0) / 0.01); near ("  gain at 100 Hz, dB", Response (std::move (s), 96000.0).gainDb (100.0), 0.0, 0.4); }
    }

    std::puts ("--- filter.step-wah: the clock");
    // Impulses every 10 ms: the pitch of the peak draws the pattern.
    const auto trace = [&] (double speed, int steps, double pattern, double seconds, double q = 10.0)
    {
        u.set ("speed", speed).set ("steps", steps).set ("freq", pattern).set ("q", q).settle();
        const Signal out = u.run (clicks ((int) (seconds * 48000.0), 480, 2.0e-3)).l;
        std::vector<double> t; for (int at = 0; at + 480 <= (int) out.size(); at += 480) t.push_back (std::log2 (centreOf (out, at, 480, 250.0, 2400.0)));
        return t;
    };
    for (int steps : { 2, 5, 9 })
    {
        // The sequence repeats after `steps` steps: the smallest shift that maps it onto itself.
        const auto t = trace (10.0, steps, 0.0, 5.0);           // 10 readings per step
        int found = 0;
        for (int shift = 1; shift <= 12 && found == 0; ++shift)
        {
            double worst = 0.0;
            for (size_t i = 100; i + (size_t) shift * 10 < t.size(); ++i) worst = std::max (worst, std::abs (t[i] - t[i + (size_t) shift * 10]));
            if (worst < 0.12) found = shift;
        }
        near ("sequence length with Steps at " + std::to_string (steps), found, steps, 0.0);
    }
    {
        // Rate: distance between the first drop back to the lowest step and the last one.
        const auto t = trace (6.0, 4, 0.0, 20.0);               // one round every 2/3 s, 66.7 readings
        std::vector<double> drops;
        for (size_t i = 1; i < t.size(); ++i) if (t[i - 1] > std::log2 (560.0) && t[i] <= std::log2 (560.0)) drops.push_back ((double) (i - 1) + (t[i - 1] - std::log2 (560.0)) / (t[i - 1] - t[i]));
        share ("step rate at 6 per second", 4.0 * ((double) drops.size() - 1.0) / ((drops.back() - drops.front()) * 0.01), 6.0, 0.5);
        // Up in 3 ms, down in 20: count the readings half way between two far steps.
        const auto s = trace (2.0, 2, 4.0, 8.0, 5.0);                // lowest and highest in turn, half a second each
        int up = 0, down = 0;
        const double lo = std::log2 (430.0), hi = std::log2 (1300.0);
        for (size_t i = 1; i < s.size(); ++i) if (s[i] > lo && s[i] < hi) (s[i] > s[i - 1] ? up : down)++;
        between ("readings on the way down over those on the way up", (double) down / std::max (up, 1), 3.0, 100.0);
    }
    Subject d ("filter.step-wah");
    d.set ("speed", 0.5);
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
    Subject c ("filter.step-wah");
    between ("share of one core, %", cost (c.set ("speed", 20.0)), 0.0, 6.0);
}

void mirror()
{
    std::puts ("--- filter.mirror-wah: each filter standing still");
    // The article's circuit solved by hand: centre 1 / (2 pi C sqrt (R2 Rp)), Rp = 47 k
    // beside the pot's end, Q = sqrt (R2 / Rp) / 2, gain R2 / (2 47 k).
    for (const auto& [end, a, b, q] : { std::tuple (1.0e3, 7419.0, 1902.0, 10.95), std::tuple (25.0e3, 1817.0, 466.0, 2.68), std::tuple (50.0e3, 1491.0, 382.0, 2.2) })
        for (int side : { 0, 1 })
        {
            filter::Netlist n;
            const double farads = side == 0 ? 1.0e-9 : 3.9e-9, want = side == 0 ? a : b;
            n.input ("in"); n.movable ("in", "x", 47.0e3); n.movable ("x", "0", 15.0e3); n.C ("x", "m", farads); n.C ("x", "o", farads); n.movable ("m", "o", 470.0e3); n.opampWithRails ("0", "m", "o", -8.0, 8.0); n.output ("o");
            filter::Network net; net.prepare (n, 192000.0); net.setOhms (1, end);
            const auto p = Response (ring (net, 0, 192000.0), 192000.0).peak (want * 0.6, want * 1.6);
            const std::string who = std::string (side == 0 ? "A" : "B") + ", pot end at " + std::to_string ((int) (end / 1000.0)) + " k: ";
            share (who + "centre, Hz", p.hz, want, 3.0); share (who + "Q", p.exactQ, q, 4.0); near (who + "gain, dB", p.db, 14.0, 0.2);
        }

    std::puts ("--- filter.mirror-wah: the block");
    Subject u ("filter.mirror-wah");
    u.set ("level", 0.0).set ("sensitivity", 0.0).set ("speed", 0.5).settle();
    {
        // One cycle of two seconds, an impulse every 20 ms.
        const Pair out = u.run (clicks (96000, 960, 2.0e-3));
        std::vector<double> a, b;
        for (int at = 0; at + 960 <= 96000; at += 960) { a.push_back (std::log (centreOf (out.l, at, 960, 900.0, 6000.0))); b.push_back (std::log (centreOf (out.r, at, 960, 250.0, 1600.0))); }
        between ("left and right centres over one cycle, correlation on a log axis", correlation (a, b), -1.0, -0.9);
        const auto [a0, a1] = std::minmax_element (a.begin(), a.end()); const auto [b0, b1] = std::minmax_element (b.begin(), b.end());
        // Pot ends of 4.5 k and 45.5 k: sqrt (Rp) from the same formula.
        const auto centre = [] (double farads, double end) { return 1.0 / (2.0 * kPi * farads * std::sqrt (470.0e3 * 47.0e3 * end / (47.0e3 + end))); };
        share ("left, lowest, Hz", std::exp (*a0), centre (1.0e-9, 45.5e3), 4.0);  share ("left, highest, Hz", std::exp (*a1), centre (1.0e-9, 4.5e3), 4.0);
        share ("right, lowest, Hz", std::exp (*b0), centre (3.9e-9, 45.5e3), 4.0); share ("right, highest, Hz", std::exp (*b1), centre (3.9e-9, 4.5e3), 4.0);
    }
    const auto cycles = [&] (double speed, double sensitivity, double amp)
    {
        // Impulses every 10 ms show the left centre; count how often it rises through 2.2 kHz.
        u.set ("speed", speed).set ("sensitivity", sensitivity).settle();
        const Signal out = u.run (clicks (960000, 480, amp)).l;
        std::vector<double> up;
        double last = 0.0;
        for (int at = 0; at + 480 <= 960000; at += 480)
        {
            const double now = centreOf (out, at, 480, 900.0, 6000.0);
            if (last > 0.0 && last < 2200.0 && now >= 2200.0) up.push_back (at + 480.0 * (2200.0 - last) / (now - last));
            last = now;
        }
        return up.size() < 2 ? 0.0 : 48000.0 * ((double) up.size() - 1.0) / (up.back() - up.front());
    };
    share ("sweeps per second, Speed 0.8, Sensitivity 0", cycles (0.8, 0.0, 0.002), 0.8, 0.5);
    share ("sweeps per second, Speed 2, Sensitivity 0", cycles (2.0, 0.0, 0.002), 2.0, 0.5);
    const double soft = cycles (0.8, 100.0, 0.002), loud = cycles (0.8, 100.0, 0.25);
    share ("Sensitivity 100, a tone of -12 dBFS: four times the speed", cycles (0.5, 100.0, 0.25), 2.0, 4.0);
    between ("Sensitivity 100: loud playing sweeps faster than soft playing by", loud / soft, 2.0, 5.5);
    {
        const auto peak = [&] (double freq, double q) { u.set ("speed", 0.05).set ("sensitivity", 0.0).set ("freq", freq).set ("q", q); return Response (u, false, 0.25, 2.0e-3).peak (500.0, 8000.0); };
        const auto middle = peak (5.0, 5.0), low = peak (0.0, 5.0), high = peak (10.0, 5.0);
        share ("Frequency at 0 halves the centre", low.hz / middle.hz, 0.5, 2.0);
        share ("Frequency at 10 doubles it", high.hz / middle.hz, 2.0, 2.0);
        share ("Q at 0: 220 k", peak (5.0, 0.0).q / middle.q, std::sqrt (220.0 / 470.0), 4.0);
        share ("Q at 10: 1 M", peak (5.0, 10.0).q / middle.q, std::sqrt (1000.0 / 470.0), 4.0);
    }
    u.set ("freq", 5.0).set ("q", 5.0);
    {
        // Each side hears its own input only.
        const Signal in = noise (48000, 0.1, 6), none ((size_t) 48000, 0.0f);
        const Pair out = u.settle().run (in, none);
        between ("right side with an input on the left only, dBFS", db (peakOf (out.r)), -400.0, -120.0);
        const Signal tone = u.settle().run (sine (48000, 48000.0, 1800.0, 0.9)).l;
        between ("op-amp rail reached by a loud tone, V", peakOf (tone, 24000) * kVolts, 7.5, 12.0);
    }
    Subject d ("filter.mirror-wah");
    d.set ("speed", 0.05).set ("sensitivity", 0.0);
    between ("folded harmonics of 1 kHz at -20 dBFS, dB", aliasDb (d, 1000.0, -20.0), -400.0, -80.0);
    Subject c ("filter.mirror-wah");
    between ("share of one core, %", cost (c), 0.0, 6.0);
}
} // namespace

int main()
{
    dice(); stepWah(); mirror();
    for (const char* id : { "filter.dice", "filter.step-wah", "filter.mirror-wah" }) contract (id);
    return finish();
}
