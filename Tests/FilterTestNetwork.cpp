// The family's circuit solver against closed formulas and against core/Circuit.
#include "bench/AllocationHooks.h"
#include "bench/Measure.h"
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/Network.h"

using namespace filtertest;
using namespace mr;

namespace
{
constexpr double kFs = 96000.0, kVt = 0.02585;

// Largest difference between two networks fed with the same signal, against the peak.
template <typename A, typename B>
double apartDb (A&& a, B&& b, double amp, int n = 48000)
{
    const Signal in = noise (n, amp, 21);
    double worst = 0.0, top = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double x = in[(size_t) i] + 0.5 * amp * std::sin (0.013 * i), p = a (x), q = b (x);
        worst = std::max (worst, std::abs (p - q)); top = std::max (top, std::abs (q));
    }
    return db (worst / top);
}
} // namespace

int main()
{
    std::puts ("--- linear parts");
    {
        // Series R and C into L parallel R, against the transfer function with the frequency
        // axis bent as the trapezoidal rule bends it.
        filter::Netlist n;
        n.input ("in"); n.R ("in", "a", 1.0e3); n.C ("a", "b", 100.0e-9); n.L ("b", "0", 0.5); n.R ("b", "0", 4.7e3); n.output ("b");
        filter::Network net;
        yes ("network with a coil is accepted", net.prepare (n, kFs));
        Signal h (96000);
        for (size_t i = 0; i < h.size(); ++i) h[i] = (float) net.process (i == 0 ? 1.0 : 0.0);
        const Response r (h, kFs);
        double worst = 0.0;
        for (double hz : { 50.0, 300.0, 700.0, 712.0, 1500.0, 6000.0, 20000.0 })
        {
            const Complex s (0.0, 2.0 * kFs * std::tan (kPi * hz / kFs));
            const Complex zl = s * 0.5 * 4700.0 / (s * 0.5 + 4700.0), want = zl / (zl + 1000.0 + 1.0 / (s * 100.0e-9));
            worst = std::max (worst, std::abs (db (std::abs (r.at (hz) / want))));
        }
        between ("coil, capacitor and resistors against the formula, dB", worst, 0.0, 0.001);
    }
    {
        // Three resistors moved at once must equal a network that was built that way.
        const auto build = [] (filter::Netlist& n, double a, double b, double c)
        {
            n.input ("in"); n.R ("in", "x", 10.0e3); n.C ("x", "y", 4.7e-9); n.L ("y", "z", 0.3); n.C ("z", "0", 22.0e-9);
            n.movable ("x", "0", a); n.movable ("y", "z", b); n.movable ("x", "z", c); n.output ("z");
        };
        filter::Netlist one, two; build (one, 5.0e3, 5.0e3, 5.0e3); build (two, 120.0, 900.0e3, 33.0e3);
        filter::Network moved, fresh; moved.prepare (one, kFs); fresh.prepare (two, kFs);
        moved.setOhms (0, 120.0); moved.setOhms (1, 900.0e3); moved.setOhms (2, 33.0e3);
        between ("three moved resistors against a fresh network, dB", apartDb ([&] (double x) { return moved.process (x); }, [&] (double x) { return fresh.process (x); }, 1.0), -400.0, -180.0);
    }

    std::puts ("--- transconductance amplifier");
    {
        // A capacitor discharged by I tanh (v / 2 Vt) has a closed solution:
        //   sinh (v / 2 Vt) = sinh (v0 / 2 Vt) exp (-I t / (2 Vt C))
        filter::Netlist n;
        n.input ("in"); n.C ("in", "v", 1.0e-9); n.C ("v", "0", 9.0e-9); n.ota ("0", "v", "v", 2.0e-6); n.output ("v");
        filter::Network net; net.prepare (n, 4.0 * kFs);
        double worst = 0.0;
        const double start = 0.2, unit = 2.0 * kVt;      // a step of 2 V shared by 1 and 9 nF
        // The trapezoidal rule spreads the step over half a sample on either side.
        double first = 0.0, t0 = 0.0;
        for (int i = 0; i < 4000; ++i)
        {
            const double v = net.process (2.0);
            if (i == 40) { first = v; t0 = i / (4.0 * kFs); }
            if (i > 40) worst = std::max (worst, std::abs (v - unit * std::asinh (std::sinh (first / unit) * std::exp (-2.0e-6 * (i / (4.0 * kFs) - t0) / (unit * 10.0e-9)))));
        }
        between ("voltage after the step, V", first, start - 0.03, start);
        between ("discharge against the closed solution, V", worst, 0.0, 2.0e-6);
        net.setBias (0, 0.0); const double held = net.process (2.0);
        for (int i = 0; i < 1000; ++i) net.process (2.0);
        between ("without bias current the voltage stays, V", std::abs (net.out (0) - held), 0.0, 1.0e-5);
    }

    std::puts ("--- junctions, transistors and rails against core/Circuit");
    for (double amp : { 0.02, 1.0, 20.0 })
    {
        filter::Netlist n; circuit::Circuit c;
        n.input ("in"); n.R ("in", "x", 2.2e3); n.C ("x", "0", 10.0e-9); n.diodePair ("x", "0", {}, { 2.52e-9, 3.504 }); n.output ("x");
        c.input ("in"); c.R ("in", "x", 2.2e3); c.C ("x", "0", 10.0e-9); c.diodePair ("x", "0", {}, { 2.52e-9, 3.504 }); c.output ("x");
        filter::Network net; net.prepare (n, kFs); c.prepare (kFs);
        between ("lopsided diode pair at " + std::to_string (amp).substr (0, 5) + " V, dB", apartDb ([&] (double x) { return net.process (x); }, [&] (double x) { return c.process (x); }, amp), -400.0, -80.0);
    }
    for (double amp : { 0.01, 1.0, 10.0 })
    {
        const auto stage = [] (auto& n) { n.input ("in"); n.R ("in", "a", 10.0e3); n.C ("a", "b", 1.0e-6); n.R ("vcc", "b", 100.0e3); n.R ("b", "0", 22.0e3); n.R ("vcc", "c", 4.7e3); n.R ("e", "0", 1.0e3); n.C ("e", "0", 10.0e-6); n.C ("c", "o", 1.0e-6); n.R ("o", "0", 47.0e3); n.output ("o"); };
        filter::Netlist n; circuit::Circuit c;
        n.supply ("vcc", 9.0); n.npn ("c", "b", "e", { 1.0e-14, 200.0, 2.0 }); stage (n);
        c.supply ("vcc", "0", 9.0); c.bjt ("c", "b", "e", {}); stage (c);
        filter::Network net; net.prepare (n, kFs); c.prepare (kFs);
        between ("transistor stage at " + std::to_string (amp).substr (0, 5) + " V, dB", apartDb ([&] (double x) { return net.process (x); }, [&] (double x) { return c.process (x); }, amp), -400.0, -70.0);
        between ("  samples without a solution", (double) net.stats().failures, 0, 0);
    }
    {
        filter::Netlist n;
        n.input ("in"); n.R ("in", "m", 10.0e3); n.R ("m", "o", 100.0e3); n.opampWithRails ("0", "m", "o", -8.0, 8.0); n.output ("o");
        filter::Network net; net.prepare (n, kFs);
        between ("inverting op-amp, gain", net.process (0.5) / 0.5, -10.005, -9.99);
        between ("driven into its rail, V", net.process (5.0), -8.3, -7.9);
        between ("the other rail, V", net.process (-5.0), 7.9, 8.3);
        between ("back at once, V", net.process (0.1), -1.001, -0.998);
    }

    std::puts ("--- robustness");
    {
        filter::Netlist n;
        n.input ("in"); n.supply ("vcc", 9.0); n.R ("in", "b", 100.0); n.npn ("c", "b", "e", { 1.0e-14, 300.0, 2.0 }); n.R ("vcc", "c", 1.0e3); n.R ("e", "0", 10.0);
        n.npn ("vcc", "c", "f", { 1.0e-14, 300.0, 2.0 }); n.R ("f", "0", 100.0); n.C ("f", "b", 1.0e-9); n.output ("f");
        filter::Network net; net.prepare (n, kFs);
        const Signal wild = noise (200000, 60.0, 77);
        double top = 0.0;
        for (float x : wild) top = std::max (top, std::abs (net.process (x)));
        between ("two transistors in a loop under 60 V of noise: failures", (double) net.stats().failures, 0, 0);
        between ("  highest output, V", top, 0.0, 200.0);
        net.process (std::nan (""));
        between ("a NaN restores the resting state", (double) net.stats().notFinite, 1, 1);
        yes ("  and the next sample is sound", std::isfinite (net.process (0.1)));
        filter::Netlist bad; bad.input ("in"); bad.R ("in", "a", 1.0e3); bad.opamp ("a", "b", "c"); bad.output ("c");
        yes ("an op-amp without feedback is refused or stays finite", ! net.prepare (bad, kFs) || std::isfinite (net.process (0.1)));
    }
    {
        filter::Netlist n;
        n.input ("in"); n.R ("in", "x", 1.0e3); n.C ("x", "0", 1.0e-7); n.movable ("x", "0", 1.0e4); n.diodePair ("x", "0", {}, {}); n.output ("x");
        filter::Network a, b; a.prepare (n, kFs); b.prepare (n, kFs);
        long long used = 0;
        {
            const bench::AllocationWatch watch;
            for (int i = 0; i < 1000; ++i) { a.setOhms (0, 1.0e3 + i); a.process (0.1); if (i % 100 == 0) b = a; }
            a.reset();
            used = watch.count();
        }
        between ("allocations while running, turning and copying", (double) used, 0, 0);
        double apart = 0.0; b = a;
        for (int i = 0; i < 1000; ++i) { const double x = std::sin (0.1 * i); apart = std::max (apart, std::abs (a.process (x) - b.process (x))); }
        between ("a copy goes on exactly like the original", apart, 0.0, 0.0);
    }
    return finish();
}
