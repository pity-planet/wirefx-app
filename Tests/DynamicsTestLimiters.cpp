// The FET limiters, the tube leveler and the bus compressor against netlists of their
// circuits, published voltages, published curves and published times.
#include "DynamicsTestTools.h"
#include "../Source/dsp/effects/dynamics/BusVca.h"
#include "../Source/dsp/effects/dynamics/FetLimiter.h"
#include "../Source/dsp/effects/dynamics/OpticalLeveler.h"

using namespace dyntest;
using circuit::Circuit;
using circuit::Taper;
using dynamics::FetLoop;

namespace
{
const char* const kMonoRatio[5] { "4:1", "8:1", "12:1", "20:1", "All" };

// --- discrete amplifiers of the mono unit ------------------------------------------------
void monoAmplifiers()
{
    section ("Iron Needle: the two amplifiers of the drawing, transistor by transistor");
    const circuit::BjtModel q { 2.0e-14, 300.0, 2.0 };
    {
        Circuit c;
        c.input ("in"); c.supply ("v", "0", 25.8); c.supply ("v30", "0", 30.3);
        c.C ("in", "a", 1e-6); c.R ("a", "b2", 1e3); c.C ("b2", "0", 27e-12);
        c.R ("v", "c2", 1e6); c.bjt ("c2", "b2", "e2", q); c.R ("e2", "t", 180); c.R ("t", "0", 180);
        c.R ("e2", "n", 180.0); c.R ("n", "out", 7.5e3);                                  // R15 and the trimmer R16 where the FET bends least, R21
        c.R ("v", "c3", 22e3); c.bjt ("c3", "c2", "e3", q); c.R ("e3", "x", 82); c.R ("x", "0", 1.8e3); c.C ("x", "0", 100e-6); c.R ("x", "b2", 560e3);
        c.bjt ("v30", "c3", "out", q); c.C ("out", "l", 47e-6); c.R ("l", "0", 74e3);
        for (const char* n : { "b2", "c2", "c3", "out", "l" }) c.output (n);
        yes ("preamp solves", c.prepare (192000));
        c.process (0.0);
        close ("Q2 base, V (published 1.02)", c.out (0), 1.02, 0.102);
        close ("Q2 collector, V (published 1.76)", c.out (1), 1.76, 0.176);
        close ("Q3 collector, V (published 11.98)", c.out (2), 11.98, 1.198);
        close ("Q4 emitter, V (published 11.5)", c.out (3), 11.5, 1.15);
        Samples y; double hi = 0, lo = 0;
        for (int i = 0; i < 38400; ++i) { c.process (1.0e-3 * std::sin (2 * kPi * 1000 * i / 192000.0)); if (i % 4 == 0) y.push_back ((float) c.out (4)); }
        const double gain = db (level (y, 1000, 0.05, 0.2) / 1.0e-3);
        close ("preamp gain, dB, against the block's constant", gain, db (dynamics::monoFetUnit().gain), 0.7);
        close ("preamp gain, dB (specification 27.0)", db (dynamics::monoFetUnit().gain), 27.0, 0.7);
        c.reset();
        for (int i = 0; i < 38400; ++i) { c.process (3.0 * std::sin (2 * kPi * 1000 * i / 192000.0)); if (i > 1000) { hi = std::max (hi, c.out (3)); lo = std::min (lo == 0 ? 99.0 : lo, c.out (3)); } }
        close ("largest output swing upwards, V", hi - 11.5, dynamics::monoFetUnit().high, 2.0);
        close ("largest output swing downwards, V", lo - 11.5, dynamics::monoFetUnit().low, 2.0);
    }
    {
        Circuit c;
        c.input ("in"); c.supply ("v", "0", 27.8); c.supply ("v30", "0", 30.3);
        c.C ("in", "b", 1e-6); c.R ("b", "c12", 1e6); c.R ("b", "0", 470e3); c.R ("v", "c12", 47e3); c.bjt ("c12", "b", "e12", q);
        c.bjt ("v30", "c12", "e13", q); c.R ("e13", "m", 2.4e3); c.R ("m", "0", 270); c.R ("e12", "m", 4.7e3);
        c.R ("e13", "b14", 182e3); c.R ("b14", "0", 38.3e3); c.R ("v", "c14", 44.2e3); c.bjt ("c14", "b14", "e14", q); c.R ("e14", "0", 7.68e3);
        c.bjt ("v30", "c14", "e15", q); c.R ("e15", "0", 2.58e3); c.R ("e15", "e12", 47e3);
        for (const char* n : { "c12", "e13", "c14", "e15" }) c.output (n);
        yes ("control amplifier solves", c.prepare (192000));
        c.process (0.0);
        const double want[4] { 15.1, 14.54, 17.25, 16.72 }; const char* name[4] { "Q12 collector", "Q13 emitter", "Q14 collector", "Q15 emitter" };
        for (int i = 0; i < 4; ++i) share (std::string (name[i]) + ", V (published)", c.out (i), want[i], 0.10);
        Samples a, b;
        for (int i = 0; i < 38400; ++i) { c.process (0.05 * std::sin (2 * kPi * 1000 * i / 192000.0)); if (i % 4 == 0) { a.push_back ((float) c.out (1)); b.push_back ((float) c.out (3)); } }
        share ("gain to the first output against the block's constant", level (a, 1000, 0.05, 0.2) / 0.05, dynamics::monoFetUnit().controlGain, 0.05);
        share ("gain to the second output against the block's constant", level (b, 1000, 0.05, 0.2) / 0.05, dynamics::monoFetUnit().controlGain * dynamics::monoFetUnit().controlBalance, 0.05);
        const Cx p = line (a, 1000, 0.05, 0.2) / line (b, 1000, 0.05, 0.2);
        close ("the two outputs are opposite, degrees", std::abs (std::arg (p)) * 180 / kPi, 180, 3);
    }
}

// --- ladders -----------------------------------------------------------------------------
void ladders()
{
    section ("Ratio networks against the listed values");
    const double tap[5] { 0.166, 0.364, 0.562, 0.802, 0.456 }, bias[5] { -0.31, -1.27, -2.42, -5.49, -0.64 };
    for (int i = 0; i < 5; ++i)
    {
        share (std::string ("mono, side chain tap ") + kMonoRatio[i], dynamics::monoTap (i), tap[i], 0.02);
        share (std::string ("mono, diode bias counted from 0 V, ") + kMonoRatio[i], -10.0 * dynamics::monoLadder (i), bias[i], 0.03);
    }
    const double g[4] { 0.758, 1.758, 2.499, 4.373 };
    for (int i = 0; i < 4; ++i)
    {
        share (std::string ("stereo, rectifier gain ") + kMonoRatio[i], dynamics::stereoGain (i), g[i], 0.02);
        // The listed offsets take the summing node at 0 V and the ladder loaded by one channel.
        const double low = i == 1 ? 910 : 1470, th = 18 * low / 2970, rs = low * (2970 - low) / 2970;
        const double listed = 18 / 270e3 * 4.7e3 + (i == 0 ? 0 : (i == 3 ? 18 / 18e3 : th / (18e3 + rs)) * 4.7e3);
        within (std::string ("stereo, the block's offset is smaller because the node sits on a diode, ") + kMonoRatio[i], listed - dynamics::stereoOffset (i), 0.0, 0.25);
    }
    close ("stereo preamp gain, dB", db (dynamics::stereoFetUnit().gain), 27.3, 0.5);
    share ("mono release, slowest, s", dynamics::monoRelease (0) * 0.22e-6, 1.1, 0.15);
    share ("mono release, fastest, s", dynamics::monoRelease (1) * 0.22e-6, 0.050, 0.15);
}

// The attenuator alone, by bisection on the channel current with the square law written out.
void attenuators()
{
    section ("Attenuators with the FET part way, half way and fully open");
    for (int unit = 0; unit < 2; ++unit)
    {
        const auto u = unit == 0 ? dynamics::monoFetUnit() : dynamics::stereoFetUnit();
        dynamics::FetStage s; s.fet = dynamics::Jfet::of (u.idss, u.pinch); s.load = u.load; s.gateShare = u.gateShare; s.tap = u.tap; s.gain = u.gain; s.forward = u.forward; s.high = u.high; s.low = u.low;
        double worst = 0;
        for (double open : { 0.02, 0.2, 1.0 }) for (double e : { -0.4, -0.01, 0.02, 0.5 })
        {
            const double rest = u.pinch + open;
            const auto law = [&] (double vgs, double vds) { const bool turned = vds < 0; if (turned) { vgs -= vds; vds = -vds; } const double v = vgs - u.pinch; if (v <= 0) return 0.0; const double b = u.idss / (u.pinch * u.pinch), i = (vds < v ? b * (2 * v * vds - vds * vds) : b * v * v) * (1 + 0.01 * vds); return turned ? -i : i; };
            double lo = -0.1, hi = 0.1, vd = 0;
            for (int n = 0; n < 80; ++n)
            {
                const double id = 0.5 * (lo + hi);
                vd = (e / u.series - id) / (1 / u.series + u.load);
                const double vs = 0.5 * vd + u.tap * id;
                (law (rest + u.gateShare * vd - vs, vd - vs) > id ? lo : hi) = id;
            }
            double slope; const double want = u.gain * vd - u.forward * (e - vd), got = s.solve (e, u.series, rest, slope);
            worst = std::max (worst, std::abs (got - std::clamp (want, u.low, u.high)));
            const double next = s.solve (e, u.series, rest + 1e-6, slope); worst = std::max (worst, 0.01 * std::abs ((next - got) / 1e-6 - slope));
        }
        within (std::string (unit == 0 ? "mono" : "stereo") + ": preamp output and its slope, twelve points, worst error, V", worst, 0, 1e-4);
    }
}

// --- the mono loop as one netlist -----------------------------------------------------------
void setMono (FetLoop<1>& l, double rate, int ratio, double attack, double release)
{
    const auto u = dynamics::monoFetUnit();
    l.prepare (rate);
    auto& s = l.side[0]; auto& c = l.control;
    s.junction = u.junction; s.source = 27e3; s.cut.set (rate, 20);
    s.stage.fet = dynamics::Jfet::of (u.idss, u.pinch); s.stage.load = u.load; s.stage.gateShare = u.gateShare; s.stage.tap = u.tap; s.stage.gain = u.gain; s.stage.high = u.high; s.stage.low = u.low;
    c.memory = u.memory; c.gateFeed = u.gateFeed; c.gateBlock = u.gateBlock; c.couple = u.couple; c.feed = u.feed; c.kickC = u.kick; c.limit = u.controlLimit; c.balance = u.controlBalance;
    c.gateLift = -s.stage.restFor (u.idleDb, 27e3);
    c.gain = u.controlGain * dynamics::monoTap (ratio);
    c.offset = (c.gateLift - 10) * dynamics::monoLadder (ratio);
    const double start = 25e3 * (1 - attack) + 1;
    c.attackA = start * 470 / (start + 470); c.attackB = 25e3 * attack + 1;
    c.release = dynamics::monoRelease (release);
    l.reset();
}

void monoLoop()
{
    section ("Iron Needle: the loop against the complete netlist");
    const auto u = dynamics::monoFetUnit();
    for (int ratio : { 0, 3 }) for (double attack : { 0.0, 0.5 })
    {
        // Attack here counts the resistance: 0 is the fast end.
        const double rate = 768000.0;
        FetLoop<1> l; setMono (l, rate, ratio, attack, 1.0);
        const double q = -l.control.gateLift;                                      // Q-bias voltage
        Circuit c;
        c.input ("in"); c.supply ("q", "0", q); c.supply ("low", "0", -10.0);
        c.R ("in", "d", 27e3); c.R ("d", "0", 560e3);
        c.jfet ("d", "g", "s", { u.idss, u.pinch, 0.01 });
        c.C ("s", "tap", 100e-6); c.R ("s", "0", 10e3);
        // Preamp as an ideal amplifier with the drawing's feedback chain.
        c.opampIdeal ("d", "e", "out"); c.R ("e", "tap", 180); c.R ("tap", "0", 180); c.R ("e", "fb", 180); c.R ("fb", "out", 7.5e3);
        c.C ("fb", "x5", 0.22e-6); c.R ("x5", "g", 2.2e6); c.C ("x5", "g", 200e-12); c.R ("g", "w", 2.2e6); c.C ("g", "w", 200e-12);
        // Side chain ladder, then two ideal amplifiers of -9.7 and +8.8.
        const double k = dynamics::monoTap (ratio);
        c.R ("out", "t", 283e3 * (1 - k)); c.R ("t", "0", 283e3 * k); c.opampIdeal ("t", "tb", "tb");
        c.R ("tb", "n1", 1e3); c.R ("n1", "o1", u.controlGain * 1e3); c.opampIdeal ("0", "n1", "o1");
        c.R ("o1", "n2", 1e3); c.R ("n2", "o2", u.controlBalance * 1e3); c.opampIdeal ("0", "n2", "o2");
        c.R ("low", "bias", 4880 * (1 - dynamics::monoLadder (ratio))); c.R ("bias", "q", 4880 * dynamics::monoLadder (ratio) + 1e-3); c.C ("bias", "0", 100e-6);
        c.C ("o1", "a1", 6.8e-6); c.R ("a1", "bias", 47e3); c.diode ("a1", "y", { 1.0e-13, 1.0 });
        c.C ("o2", "a2", 6.8e-6); c.R ("a2", "bias", 47e3); c.diode ("a2", "y", { 1.0e-13, 1.0 });
        c.R ("y", "wip", 470); c.C ("y", "wip", 22e-9); c.R ("y", "wip", 25e3 * (1 - attack) + 1); c.R ("wip", "w", 25e3 * attack + 1);
        c.C ("w", "0", 0.22e-6); c.R ("w", "q", dynamics::monoRelease (1.0));
        c.output ("out"); c.output ("w"); c.output ("g");
        yes ("reference solves", c.prepare (rate));
        c.process (0.0);
        const double w0 = c.out (1);
        double e1 = 0, p1 = 0, e2 = 0, p2 = 0, worst = 0;
        for (int i = 0; i < (int) (0.06 * rate); ++i)
        {
            const double t = i / rate, x = (t < 0.005 ? 0.005 : (t < 0.03 ? 0.4 : 0.02)) * std::sin (2 * kPi * 2000 * t);
            l.side[0].e = x; l.tick (1); c.process (x);
            const double y = l.side[0].out, z = c.out (0);
            if (t > 0.005 && t < 0.007) { e1 += (y - z) * (y - z); p1 += z * z; }
            if (t > 0.007) { e2 += (y - z) * (y - z); p2 += z * z; }
            if (t > 0.005) worst = std::max (worst, std::abs ((l.memoryVolts() - l.control.rest) - (c.out (1) - w0)));
        }
        const std::string s = std::string (", ") + kMonoRatio[ratio] + (attack == 0 ? ", fastest attack" : ", half attack");
        within ("difference in the first 2 ms of a loud tone, dB" + s, 10 * std::log10 (e1 / p1), -200, -26);
        within ("difference after that, dB" + s, 10 * std::log10 (e2 / p2), -200, -30);
        within ("largest difference of the control voltage, mV" + s, 1e3 * worst, 0, 45);
        yes ("no solver failures", l.failures() == 0 && c.stats().failures == 0);
    }

    section ("Iron Needle: times, thresholds, ratios");
    // At 1.5 MHz, so that a step is short against 20 us. A square wave has no quiet moments.
    const auto times = [] (int ratio, double attack, double release, double hold, double& up, double& down)
    {
        const double rate = 1536000.0;
        FetLoop<1> l; setMono (l, rate, ratio, attack, release);
        std::vector<double> g;
        for (int i = 0; i < (int) (hold * rate); ++i) { l.side[0].e = (i % 40) < 20 ? 0.10 : -0.10; l.tick (1); g.push_back (l.reduction (0)); }
        const double from = g.front() < 1.2 ? 1.0 : g.front(), to = *std::max_element (g.begin(), g.end());
        size_t k = 0; while (k + 1 < g.size() && ! (g[k] >= from + 0.632 * (to - from))) ++k;
        up = 1.0e6 * (double) k / rate;
        const double top = l.memoryVolts(); int n = 0;
        while (l.memoryVolts() - l.control.rest > (top - l.control.rest) * std::exp (-1.0) && n < 6000000) { l.side[0].e = 0; l.tick (1); ++n; }
        down = 1.0e3 * n / rate;
    };
    double up, down, slowest;
    times (3, 0.0, 1.0, 0.002, up, down);
    close ("attack, fastest, us (published 20)", up, 20, 10);
    close ("release, fastest, ms, after a short peak (published 50)", down, 50, 7.5);
    times (0, 1.0, 0.0, 0.02, slowest, down);
    close ("attack, slowest, us (published 800)", slowest, 800, 400);
    // After a short peak the gate network, 4.4M into a capacitor that is still empty, drains the memory as
    // well. With that capacitor charged only the release resistor is left: 5M x 0.22 uF.
    const double both = 0.22e-6 / (1 / dynamics::monoRelease (0) + 1 / 4.4e6);
    within ("release, slowest, ms, after a short peak: the two paths together or slower", down, 1e3 * both, 1100);
    {
        const double rate = 48000; FetLoop<1> l; setMono (l, rate, 0, 1.0, 0.0);
        for (int i = 0; i < (int) (8 * rate); ++i) { l.side[0].e = (i % 40) < 20 ? 0.10 : -0.10; l.tick (1); }
        const double v = l.memoryVolts() - l.control.rest; l.side[0].e = 0; l.tick (1);
        const double fall = (v - (l.memoryVolts() - l.control.rest)) * rate;
        share ("release, slowest, ms, after eight seconds: voltage over its first slope (published 1100)", 1e3 * v / fall, 1100, 0.15);
    }

    {
        // After long limiting the capacitor behind the gate's two 2.2M is charged as well and lets go
        // long after the memory: the fall of the gate voltage, by hand with the drawing's values.
        const double rate = 48000; FetLoop<1> l; setMono (l, rate, 0, 0.5, 1.0);
        for (int i = 0; i < (int) (5 * rate); ++i) { l.side[0].e = (i % 40) < 20 ? 0.10 : -0.10; l.tick (1); }
        double memory = l.memoryVolts(), behind = 2 * (l.gateRest() + l.control.gateLift) - memory;
        const double top = memory + behind, dt = 1 / (16 * rate); int mine = 0, hand = 0;
        while (l.gateRest() + l.control.gateLift > 0.125 * top && mine < 300000) { l.side[0].e = 0; l.tick (1); ++mine; }
        while (memory + behind > 0.25 * top) { const double i = (memory - behind) / 4.4e6; memory -= dt / 0.22e-6 * (memory / dynamics::monoRelease (1) + i); behind += dt / 0.22e-6 * i; ++hand; }
        share ("gate voltage down to a quarter after five seconds of limiting, fastest release, ms", 1e3 * mine / rate, 1e3 * hand * dt, 0.03);
    }

    Rig r ("dynamics.fet-limiter");
    double start[5] {}, ratios[5] {};
    for (int i = 0; i < 5; ++i)
    {
        r.set ("ratio", i).set ("input", 7).set ("attack", 7).set ("release", 7);
        const auto at = [&r] (double reduction)
        {
            double lo = -70, hi = 0;
            for (int n = 0; n < 14; ++n) { const double m = 0.5 * (lo + hi); r.fx->reset(); (r.run (sine (1000, dbToGain (m), 0.4)).shown.back() < reduction ? lo : hi) = m; }
            return lo;
        };
        start[i] = at (1.0);
        const double a = at (5.0), b = at (15.0);
        ratios[i] = (b - a) / (b - a - 10.0);
        std::printf ("      %-5s 1 dB of reduction at %.1f dBFS, ratio between 5 and 15 dB %.1f\n", kMonoRatio[i], start[i], ratios[i]);
    }
    close ("threshold of All against 4:1, dB", start[4] - start[0], -5.8, 1.5);
    const double label[4] { 4, 8, 12, 20 };
    for (int i = 0; i < 4; ++i) within (std::string ("measured ratio over its label, ") + kMonoRatio[i], ratios[i] / label[i], 0.75, 1.4);
    yes ("a higher ratio starts later", start[0] < start[1] && start[1] < start[2] && start[2] < start[3]);

    r.set ("ratio", 0).set ("input", 10).set ("output", 10).set ("attack", 0);
    const auto o = r.run (sine (1000, 1e-4, 0.5));
    close ("total gain, dB (published 45), idle reduction of 1 dB included", db (level (o.l, 1000, 0.2, 0.5) / 1e-4), 45, 1.0);
    const auto loud = r.run (sine (1000, 0.02, 0.5));
    close ("Attack at 0 switches limiting off, reduction in dB", loud.shown.back(), 0.0, 0.05);
    r.set ("attack", 5).set ("release", 0).set ("input", 6).set ("output", 5);
    const auto d = r.run (sine (1000, dbToGain (-18), 1.5));
    within ("distortion with limiting at the slowest release, % (published 0.5)", 100 * thd (d.l, 1000, 1.0, 1.5), 0, 0.5);
}

// --- the stereo unit ------------------------------------------------------------------------------
void stereoLimiter()
{
    section ("Twin Needle: static curves printed in the manual");
    // Output in dB against input in dB at -25, -20, -15 and -10; below the threshold the output is 27.5 dB
    // above the input. Read from the graph to about 0.2 dB. One input offset for all sixteen points.
    const double in[4] { -25, -20, -15, -10 }, graph[4][4] { { -0.2, 0.7, 1.6, 2.6 }, { 1.2, 1.75, 2.2, 2.85 }, { 2.0, 2.4, 2.7, 3.1 }, { 2.5, 3.45, 3.6, 3.8 } };
    Rig r ("dynamics.fet-limiter-stereo");
    r.set ("input", 10).set ("output", 5).set ("attack", 10).set ("release", 10);
    const double unity = db (level (r.run (sine (1000, 1e-4, 0.3)).l, 1000, 0.1, 0.3) / 1e-4), offset = -11.2;
    double worst = 0;
    for (int i = 0; i < 4; ++i)
    {
        r.set ("ratio", i);
        std::printf ("      %-5s", kMonoRatio[i]);
        for (int k = 0; k < 4; ++k)
        {
            r.fx->reset();
            const auto o = r.run (sine (1000, dbToGain (in[k] + offset), 1.0));
            const double y = db (level (o.l, 1000, 0.7, 1.0)) - unity - offset + 27.5;
            std::printf ("  %5.2f (%5.2f)", y, graph[i][k]);
            worst = std::max (worst, std::abs (y - graph[i][k]));
        }
        std::printf ("\n");
    }
    within ("largest difference from the graph, dB", worst, 0, 1.2);

    section ("Twin Needle: gain, times, link");
    r.set ("ratio", 0).set ("output", 10).set ("attack", 0);
    const auto o = r.run (sine (1000, 1e-4, 0.5));
    close ("maximum gain, dB (published 45), idle reduction of 3 dB included", db (level (o.l, 1000, 0.2, 0.5) / 1e-4), 45, 1.0);
    // The loop alone at a high rate.
    const auto unit = dynamics::stereoFetUnit();
    const auto times = [&unit] (int ratio, double attack, double release, double hold, double& up, double& down)
    {
        const double rate = 1536000.0;
        FetLoop<1> l; l.prepare (rate);
        auto& s = l.side[0]; auto& c = l.control;
        s.junction = unit.junction; s.source = unit.series; s.cut.set (rate, 20);
        s.stage.fet = dynamics::Jfet::of (unit.idss, unit.pinch); s.stage.load = unit.load; s.stage.gateShare = unit.gateShare; s.stage.tap = unit.tap;
        s.stage.gain = unit.gain; s.stage.forward = unit.forward; s.stage.high = unit.high; s.stage.low = unit.low;
        c.memory = unit.memory; c.gateFeed = unit.gateFeed; c.gateBlock = unit.gateBlock; c.gateBleed = unit.gateBleed; c.limit = unit.controlLimit;
        c.gateLift = -s.stage.restFor (unit.idleDb, unit.series);
        c.gain = dynamics::stereoGain (ratio); c.offset = 0.32 - dynamics::stereoOffset (ratio);
        c.attackB = 25e3 * (1 - attack) + 68; c.release = dynamics::stereoRelease (release);
        l.reset();
        std::vector<double> g;
        for (int i = 0; i < (int) (hold * rate); ++i) { s.e = (i % 40) < 20 ? 0.2 : -0.2; l.tick (1); g.push_back (l.reduction (0)); }
        const double to = *std::max_element (g.begin(), g.end());
        size_t k = 0; while (k + 1 < g.size() && ! (g[k] >= 3.0 + 0.632 * (to - 3.0))) ++k;
        up = 1.0e6 * (double) k / rate;
        int n = 0; const double top = l.memoryVolts();
        while (l.memoryVolts() > top * std::exp (-1.0) && n < 6000000) { s.e = 0; l.tick (1); ++n; }
        down = 1.0e3 * n / rate;
    };
    double fast, quick, slow, late;
    times (3, 1, 1, 0.002, fast, quick); times (2, 0, 0, 0.02, slow, late);
    // The loop shortens 68 ohm x 1 uF by its gain, which grows with the ratio. With ideal op-amps it is
    // faster than the 20 us of the manual; at the block's own rate a step is 5 us.
    within ("attack, fastest, us: not slower than the published 20", fast, 0, 20);
    close ("attack, slowest, us, at 12:1 (published 800)", slow, 800, 400);
    share ("release, fastest, ms: 47k and the gate network with 1 uF, 46 (published 50)", quick, 1e3 * 1e-6 / (1 / 47e3 + 1 / 2.0e6), 0.10);
    share ("release, slowest, ms: 5.05M and the gate network, 1430 to 1540 (published 1100)", late, 1.54e3, 0.12);

    r.set ("input", 7).set ("output", 5).set ("attack", 7).set ("release", 5).set ("ratio", 1);
    const auto both = r.run (sine (1000, 0.25, 0.5), sine (1000, 0.02, 0.5));
    const double gl = db (level (both.l, 1000, 0.3, 0.5) / 0.25), gr = db (level (both.r, 1000, 0.3, 0.5) / 0.02);
    close ("Stereo: gain of the quiet right side against the loud left one, dB", gr - gl, 0.0, 1.0);
    r.set ("link", 0);
    const auto apart = r.run (sine (1000, 0.25, 0.5), sine (1000, 0.02, 0.5));
    within ("Link off: the quiet side keeps more gain, dB", db (level (apart.r, 1000, 0.3, 0.5) / 0.02) - db (level (apart.l, 1000, 0.3, 0.5) / 0.25), 6, 40);
    r.set ("link", 1).set ("release", 0).set ("input", 6).set ("ratio", 0);
    const auto d = r.run (sine (1000, dbToGain (-18), 1.5));
    within ("distortion with limiting at the slowest release, % (published 0.5)", 100 * thd (d.l, 1000, 1.0, 1.5), 0, 0.5);
    // Reduction that starts: preamp output for 1 dB, ratio against ratio, from the manual's threshold table.
    double start[4];
    for (int i = 0; i < 4; ++i)
    {
        r.set ("ratio", i).set ("attack", 10).set ("release", 10);
        double lo = -60, hi = 0;
        for (int n = 0; n < 14; ++n) { const double m = 0.5 * (lo + hi); r.fx->reset(); (r.run (sine (1000, dbToGain (m), 0.3)).shown.back() < 1.0 ? lo : hi) = m; }
        start[i] = lo;
    }
    const double table[4] { -30, -26, -25, -24 };
    double mean = 0; for (int i = 0; i < 4; ++i) mean += (start[i] - table[i]) / 4;
    for (int i = 0; i < 4; ++i) close (std::string ("input at threshold against the table, common offset removed, dB, ") + kMonoRatio[i], start[i] - mean, table[i], 2.0);
}

// --- tube leveler -------------------------------------------------------------------------------------
void leveler()
{
    section ("Glow Cell: operating points against the voltages printed on the factory drawing");
    {
        dynamics::OpticalModel m; m.prepare (96000);
        const auto v = m.volts();
        share ("V1A plate, V", v.plate1, 110, 0.20);
        share ("V1A cathode, V", v.cathode1, 1.2, 0.20);
        share ("V1B plate, V", v.plate2, 120, 0.10);
        share ("V1B cathode, V", v.cathode2, 1.1, 0.15);
        share ("feedback node, V", v.feedback, 27, 0.15);
        share ("V3 plate, V", v.plate3, 105, 0.05);
        share ("V3 cathode, V (0.75 and 0.9 on the drawing)", v.cathode3, 0.82, 0.12);
    }

    section ("Glow Cell: attenuator and output amplifier against their netlist");
    int cell = 0;
    const auto reference = [&cell] (bool limit)
    {
        // Both stages with their feedback in core/Circuit, with an ideal output follower.
        auto c = std::make_unique<Circuit>();
        c->input ("e"); c->supply ("v", "0", 205); c->supply ("dc", "0", 130);
        c->R ("e", "tap", 68e3); c->R ("tap", "0", 100e3); c->R ("tap", "node", limit ? 2.7e3 : 1.0); cell = c->variable ("node", "0", 1e12);
        // The Gain pot fully up; what the block takes off for the published 40 dB stands in front of the grid.
        c->R ("node", "0", 100e3); c->opampIdeal ("node", "b", "b"); c->R ("b", "g1", (1.0 / 0.555 - 1.0) * 1e4); c->R ("g1", "0", 1e4);
        const circuit::TriodeModel t {};
        c->triode ("p1", "g1", "k1", t); c->R ("k1", "0", 1.5e3); c->R ("p1", "v", 220e3); c->C ("p1", "g2", 20e-9); c->R ("g2", "0", 470e3);
        c->triode ("p2", "g2", "k2", t); c->R ("k2", "0", 2.7e3); c->R ("p2", "v", 220e3); c->C ("p2", "g3", 0.1e-6); c->R ("g3", "dc", 470e3 * 15);
        c->opampIdeal ("g3", "o", "o"); c->R ("o", "f", 100e3); c->R ("f", "0", 33e3); c->C ("f", "0", 200e-12); c->R ("f", "k1", 68e3); c->output ("o");
        yes ("reference solves", c->prepare (96000));
        c->process (0.0);
        return c;
    };
    for (bool limit : { false, true }) for (double loud : { 0.0, 1.0 })
    {
        // Without reduction, then with the side chain at work: the netlist gets the resistance the cell has in every sample.
        dynamics::OpticalModel m; m.prepare (96000); m.setGain (1.0); m.setReduction (loud > 0 ? 1.0 : 0.0); m.setTrim (1.0); m.setLimit (limit); m.reset();
        const double amplitude = loud > 0 ? 0.06 : 0.02;
        auto c = reference (limit); const double rest = c->out (0);
        Samples a, b;
        for (int i = 0; i < 19200; ++i)
        {
            const double x = amplitude * std::sin (2 * kPi * 1000 * i / 96000.0);
            if (loud > 0) c->setVariable (cell, std::min (m.cellOhms(), 1e12));
            a.push_back ((float) m.tick (x)); b.push_back ((float) (0.2 * (c->process (10.0 * x) - rest)));
        }
        // line() counts in 48 kHz samples: the same tone at half the frequency.
        const std::string s = std::string (limit ? ", Limit" : ", Compress") + (loud > 0 ? ", " + std::to_string ((int) std::lround (m.reduction())) + " dB of reduction" : ", at rest");
        close ("level against the netlist, dB" + s, db (level (a, 500, 0.2, 0.4) / level (b, 500, 0.2, 0.4)), 0.0, 0.1);
        yes ("no solver failures", m.failures() == 0 && c->stats().failures == 0);
    }
    Rig r ("dynamics.optical-leveler");
    r.set ("gain", 10).set ("peakReduction", 0);
    const auto o = r.run (sine (1000, 1e-4, 0.5));
    close ("gain with both controls open, no reduction, dB (published 40)", db (level (o.l, 1000, 0.2, 0.5) / 1e-4), 40, 1.0);
    // +10 dBm is 2.45 V rms.
    const double a10 = 2.449 * std::sqrt (2.0) / kFullScaleVolts, in10 = a10 / dbToGain (40);
    const auto d = r.run (sine (1000, in10, 0.5));
    within ("distortion at +10 dBm, % (published: less than 0.35)", 100 * thd (d.l, 1000, 0.2, 0.5), 0, 0.35);
    const auto d16 = r.run (sine (1000, in10 * 2, 0.5));
    within ("distortion at +16 dBm, % (published: less than 0.75)", 100 * thd (d16.l, 1000, 0.2, 0.5), 0, 0.75);
    const auto low = r.run (sine (30, 1e-4, 1.0));
    close ("response at 30 Hz against 1 kHz, dB (published 0.1, plus the coupling capacitors)", db (level (low.l, 30, 0.4, 1.0) / level (o.l, 1000, 0.2, 0.5)), 0.0, 0.4);

    section ("Glow Cell: the light cell in the loop");
    r.set ("gain", 1.5).set ("peakReduction", 4);
    const auto level3 = [&r] (double db3) { r.fx->reset(); const auto q = r.run (sine (1000, dbToGain (db3), 1.0)); double s = 0; for (int i = 0; i < 100; ++i) s += q.shown[q.shown.size() - 1 - (size_t) i] / 100; return s; };
    const auto find = [&level3] (double reduction) { double lo = -60, hi = 30; for (int n = 0; n < 16; ++n) { const double m = 0.5 * (lo + hi); (level3 (m) < reduction ? lo : hi) = m; } return lo; };
    const auto ratio = [&find] (double reduction) { const double a = find (reduction - 0.5), b = find (reduction + 0.5); return (b - a) / (b - a - 1.0); };
    r.set ("type", 0);
    const double gentle = ratio (2), deep = ratio (20);
    close ("ratio in Compress at 2 dB (forum estimate 2.7)", gentle, 2.7, 0.7);
    close ("ratio in Compress at 20 dB (forum estimate 3.3)", deep, 3.3, 0.7);
    // Limit follows from the wiring alone: the side chain hears the signal before R7. The maker's
    // later manuals give 3:1 against infinity:1, or 4:1 against 12:1.
    r.set ("type", 1);
    within ("ratio in Limit at 14 dB (published 12 or more)", ratio (14), 8, 40);
    r.set ("peakReduction", 10);
    within ("output in Limit for 12 dB more input, deep in reduction, dB", (level3 (-24) - level3 (-12)) + 12, -4, 0.5);
    r.set ("type", 0);
    close ("largest reduction, dB (published 40)", level3 (12), 40, 3);
    r.set ("peakReduction", 4);

    const auto burst = [&r] (double loud, double hold) { r.fx->reset(); return r.run (steps (1000, { { 1e-3, 0.1 }, { dbToGain (loud), hold }, { 1e-3, 7.0 } }), 16); };
    const auto back = [] (const Rig::Out& q, double end, double part) { const double top = q.shownAt (end - 0.002); for (size_t i = at (end) / 16; i < q.shown.size(); ++i) if (q.shown[i] <= part * top) return 16.0 * (double) i / kFs - end; return -1.0; };
    const auto s = burst (-12, 0.2), l = burst (-12, 6.0);
    std::printf ("      %.1f dB after 0.2 s, %.1f dB after 6 s\n", s.shownAt (0.298), l.shownAt (6.098));
    close ("attack, ms (published 10)", 1e3 * timeTo (s, 0.1, 0.298, 0.632), 10, 5);
    share ("release to half, ms (published 40 to 80)", 1e3 * back (s, 0.3, 0.5), 60, 0.35);
    within ("complete release after a short note, s (published 0.5 to 5)", back (s, 0.3, 0.02), 0.5, 5);
    within ("complete release after a long one, s", back (l, 6.1, 0.02), 0.5, 5);
    within ("the long one takes longer by", back (l, 6.1, 0.1) / back (s, 0.3, 0.1), 1.3, 10);
    // Tone burst of 12 dB as measured on six units: settling of the peak envelope.
    r.set ("peakReduction", 2);
    r.fx->reset();
    const auto b = r.run (steps (1000, { { dbToGain (-18), 1.5 }, { dbToGain (-6), 0.5 }, { dbToGain (-18), 4.0 } }), 16);
    std::vector<double> env; for (size_t i = 0; i + 48 <= b.l.size(); i += 48) { double p = 0; for (size_t k = i; k < i + 48; ++k) p = std::max (p, (double) std::abs (b.l[k])); env.push_back (p); }
    const auto settle = [&env] (int from, int to, double f) { double end = 0, most = 0; int last = from; for (int i = to - 100; i < to; ++i) end += env[(size_t) i] / 100; for (int i = from; i < to; ++i) most = std::max (most, std::abs (env[(size_t) i] - end)); for (int i = from; i < to; ++i) if (std::abs (env[(size_t) i] - end) > f * most) last = i; return (double) (last - from); };
    within ("attack settles to 1 %, ms (measured units 33 to 81)", settle (1500, 2000, 0.01), 33, 90);
    within ("release settles to 0.1 %, ms (measured units 449 to 1670)", settle (2000, 6000, 0.001), 449, 1670);
    r.set ("peakReduction", 4); r.fx->reset();
    const auto h = r.run (sine (1000, dbToGain (-12), 2.0));
    within ("third harmonic during compression, dBc (measured units -28 to -41)", db (level (h.l, 3000, 1.0, 2.0) / level (h.l, 1000, 1.0, 2.0)), -41, -28);

    // Emphasis: R37 at full with C12 into R3. The panel voltage of a 60 Hz tone halves, 6 dB.
    const auto heard = [&r] (double hz, double e) { r.set ("emphasis", e); return r.run (sine (hz, dbToGain (-12), 1.0)).shown.back(); };
    within ("full emphasis takes less of a 60 Hz tone, dB", heard (60, 0) - heard (60, 10), 2, 8);
    close ("and as much of a 5 kHz tone, dB", heard (5000, 0) - heard (5000, 10), 0, 0.6);
}

// --- bus compressor ----------------------------------------------------------------------------------------
void busCompressor()
{
    section ("Console Hinge: rectifier and ratio network against the netlist");
    const circuit::OpAmpModel amp { 2.0e5, 13.0, -13.0 };
    const char* names[3] { "2:1", "4:1", "10:1" };
    double worst = 0;
    for (int n = 0; n < 3; ++n)
    {
        Circuit c;
        c.input ("x"); c.supply ("low", "0", -12); c.supply ("high", "0", 12);
        c.R ("x", "m6", 20e3); c.opamp ("0", "m6", "o6", amp); c.R ("m6", "a", 20e3); c.diode ("o6", "a", {}); c.diode ("m6", "o6", {});
        c.R ("a", "m7", 10e3); c.R ("x", "m7", 20e3); c.opamp ("0", "m7", "o7", amp); c.R ("m7", "f", 1e6); c.diode ("f", "o7", {}); c.diode ("o7", "m7", {});
        const char* node4 = n == 1 ? "m7" : "n4"; const char* node2 = n == 0 ? "m7" : "n2";
        c.R ("f", node4, 510e3); c.R (node4, "low", 1.5e6); c.R ("f", node2, 270e3); c.R (node2, "low", 3.9e6);
        c.R ("f", "bend", 68e3); c.R ("bend", "high", 620e3); c.diode (node2, "bend", {});
        c.R (n == 2 ? "m7" : "n10", "low", 1.2e6); c.R ("n10", "0", 1e6); c.R ("n4", "0", 1e12); c.R ("n2", "0", 1e12);
        c.R ("o7", "0", 1e6);
        c.output ("f"); c.output ("o7");
        yes (std::string ("reference solves, ") + names[n], c.prepare (48000));
        dynamics::BusSideChain s; s.prepare (96000); s.setRatio (n + 1);
        double start = 0;
        for (double x = 0.02; x < 0.7; x += 0.01) for (double sign : { 1.0, -1.0 })
        {
            for (int i = 0; i < 40; ++i) c.process (sign * x);
            const double f = -c.out (0), mine = s.drive (x);
            if (mine > 0.05 && f < 11.5) worst = std::max (worst, std::abs (mine - f));
            if (start == 0 && f > 0.0) start = x;
        }
        const double k = dynamics::BusSideChain::ratio (n + 1).feedback / 20e3, bias = 12 * dynamics::BusSideChain::ratio (n + 1).feedback / dynamics::BusSideChain::ratio (n + 1).bias;
        close (std::string ("rectifier level where F leaves zero, V, ") + names[n], start, bias / k, 0.012);
        const double local = 1 + bias * std::log (10.0) / 20 / 0.1, label[3] { 2, 4, 10 };
        share (std::string ("local ratio at the threshold against the label, ") + names[n], local, label[n], 0.30);
    }
    within ("largest difference of F between -0.7 and 0.7 V, V", worst, 0, 0.05);

    section ("Console Hinge: times");
    for (int n = 0; n < 6; ++n)
    {
        // A steady rectified level far above the threshold, no loop: the capacitor charges through the attack resistor.
        dynamics::BusSideChain s; const double rate = 768000; s.prepare (rate); s.setRatio (2); s.setAttack (n); s.setRelease (3); s.reset();
        double last = 0; for (int i = 0; i < (int) rate; ++i) last = s.tick (0.5);
        s.reset(); int k = 0; while (s.volts() < 0.632 * last) { s.tick (0.5); ++k; }
        const double ohm[6] { 820, 2.7e3, 8.2e3, 27e3, 82e3, 270e3 }, load = 1 / (1 / 1.2e6 + 1 / 3.3e6);
        share ("open-loop attack, ms, step " + std::to_string (n + 1), 1e3 * k / rate, 0.47e-3 * ohm[n] * load / (ohm[n] + load), 0.12);
    }
    const double release[4] { 80, 117, 225, 414 };
    for (int n = 0; n < 4; ++n)
    {
        dynamics::BusSideChain s; s.prepare (96000); s.setRatio (2); s.setAttack (0); s.setRelease (n); s.reset();
        for (int i = 0; i < 96000; ++i) s.tick (0.5);
        const double top = s.volts(); int k = 0; while (s.volts() > top * std::exp (-1.0)) { s.tick (0); ++k; }
        share ("release, ms, step " + std::to_string (n + 1), 1e3 * k / 96000, release[n], 0.05);
    }
    {
        // Auto: after a short peak nearly everything sits on the small capacitor, after a long one on the large.
        const auto tail = [] (double hold, double& early, double& late)
        {
            dynamics::BusSideChain s; s.prepare (96000); s.setRatio (2); s.setAttack (0); s.setRelease (4); s.reset();
            for (int i = 0; i < (int) (hold * 96000); ++i) s.tick (0.5);
            const double top = s.volts(); for (int i = 0; i < 9600; ++i) s.tick (0); early = s.volts() / top;
            const double a = s.volts(); for (int i = 0; i < 96000; ++i) s.tick (0); late = 1.0 / std::log (a / s.volts());
        };
        double e, l, e2, l2; tail (0.003, e, l); tail (20, e2, l2);
        within ("Auto after 3 ms: left after 0.1 s", e, 0, 0.35);
        within ("Auto after 20 s: left after 0.1 s", e2, 0.6, 1.0);
        share ("Auto: slow part, s: 750k and the buffer's 3.3M with 6.8 uF", l2, 6.8e-6 * 750e3 * 3.3e6 / 4.05e6, 0.08);
        // What the small capacitor holds after a peak of 3 ms leaves with its own 91k.
        dynamics::BusSideChain s; s.prepare (96000); s.setRatio (2); s.setAttack (0); s.setRelease (4); s.reset();
        for (int i = 0; i < 288; ++i) s.tick (0.5);
        const double a = s.volts(); for (int i = 0; i < 960; ++i) s.tick (0);
        share ("Auto: fast part, ms: 91k with 0.47 uF", 10.0 / std::log (a / s.volts()), 43, 0.15);
    }

    section ("Console Hinge: the block");
    Rig r ("dynamics.bus-vca");
    r.set ("makeup", 0).set ("attack", 2).set ("release", 0);
    const auto below = r.run (sine (1000, dbToGain (-18.5), 0.5)), above = r.run (sine (1000, dbToGain (-16.5), 0.5));
    close ("4:1, threshold 0: nothing at -18.5 dBFS, dB", below.shown.back(), 0, 0.02);
    within ("and a little at -16.5 dBFS, dB", above.shown.back(), 0.2, 2);
    const auto onset = [&r] (int ratio) { r.set ("ratio", ratio); double lo = -50, hi = 0; for (int n = 0; n < 14; ++n) { const double m = 0.5 * (lo + hi); r.fx->reset(); (r.run (sine (1000, dbToGain (m), 0.3)).shown.back() < 0.2 ? lo : hi) = m; } return lo; };
    const double t2 = onset (1), t4 = onset (2), t10 = onset (3);
    close ("2:1 starts earlier than 10:1 by 12 V x 20k over the bias resistors, dB", t10 - t2, db (3.9 / 1.2), 1.2);
    close ("4:1 against 10:1, dB", t10 - t4, db (1.5 / 1.2), 1.0);
    r.set ("ratio", 2);
    const auto one = r.run (sine (1000, 0.5, 0.5), Samples (at (0.5), 0.0f)), pair = r.run (sine (1000, 0.5, 0.5), sine (3000, 0.05, 0.5));
    within ("left only: compresses, dB", one.shown.back(), 1, 20);
    close ("left loud, right quiet: gains differ, dB", db (level (pair.l, 1000, 0.3, 0.5) / 0.5) - db (level (pair.r, 3000, 0.3, 0.5) / 0.05), 0, 0.05);
    const auto soft = r.run (sine (1000, dbToGain (-15), 1.0));
    within ("distortion at low reduction, dB (replica -75, upper limit -60)", db (thd (soft.l, 1000, 0.5, 1.0)), -200, -60);
    r.set ("makeup", 20);
    close ("make-up at maximum, dB", db (level (r.run (sine (1000, 0.01, 0.3)).l, 1000, 0.1, 0.3) / 0.01), 20, 0.1);
}
} // namespace

int main()
{
    monoAmplifiers();
    ladders();
    attenuators();
    monoLoop();
    stereoLimiter();
    leveler();
    busCompressor();
    return finish();
}
