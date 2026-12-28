// Checks the circuit solver against closed-form or independently solved answers.
#include "../Source/dsp/core/Circuit.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>

using namespace mr::circuit;

namespace
{
constexpr double kPi = 3.14159265358979323846;
int failed = 0, total = 0;

void check (const char* name, double got, double want, double tolerance)
{
    const bool ok = std::isfinite (got) && std::abs (got - want) <= tolerance;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-46s got %-13.6g want %-13.6g tol %.2g\n", ok ? "ok  " : "FAIL", name, got, want, tolerance);
}

void checkRange (const char* name, double got, double lo, double hi) { check (name, got, 0.5 * (lo + hi), 0.5 * (hi - lo)); }

// Amplitude of the fundamental after the start-up transient.
double gainAt (Circuit& c, double fs, double f, double amp)
{
    c.reset();
    const int settle = (int) (fs * 0.25), cycles = 40;
    const int n = (int) std::lround (fs * cycles / f);
    double re = 0.0, im = 0.0;
    for (int i = 0; i < settle + n; ++i)
    {
        const double ph = 2.0 * kPi * f * i / fs;
        const double y = c.process (amp * std::sin (ph));
        if (i >= settle) { re += y * std::sin (ph); im += y * std::cos (ph); }
    }
    return 2.0 * std::sqrt (re * re + im * im) / n / amp;
}

double bisect (const std::function<double (double)>& f, double lo, double hi)
{
    for (int i = 0; i < 200; ++i) { const double m = 0.5 * (lo + hi); ((f (m) > 0.0) == (f (hi) > 0.0) ? hi : lo) = m; }
    return 0.5 * (lo + hi);
}
double warped (double fs, double f) { return 2.0 * fs * std::tan (kPi * f / fs); }
} // namespace

int main()
{
    const double fs = 96000.0;

    {
        Circuit c; c.input ("in"); c.R ("in", "out", 10.0e3); c.C ("out", "0", 10.0e-9); c.output ("out");
        check ("RC netlist solves", c.prepare (fs), 1, 0);
        for (double f : { 200.0, 1591.5, 8000.0 })
            check ("RC low-pass gain", gainAt (c, fs, f, 1.0), 1.0 / std::hypot (1.0, warped (fs, f) * 1.0e-4), 1.0e-3);
    }
    {
        Circuit c; c.input ("in"); c.R ("in", "out", 1.0e3); c.L ("out", "0", 0.1); c.output ("out");
        c.prepare (fs);
        const double x = warped (fs, 1000.0) * 0.1;
        check ("RL high-pass gain", gainAt (c, fs, 1000.0, 1.0), x / std::hypot (1.0e3, x), 1.0e-3);
    }
    {
        Circuit c; c.input ("in"); const int p = c.pot ("0", "out", "in", 100.0e3, Taper::linear, 0.5); c.output ("out"); c.R ("out", "0", 1.0e9);
        c.prepare (fs);
        check ("pot at half", c.process (1.0), 0.5, 1.0e-3);
        c.setPot (p, 0.25); check ("pot at a quarter", c.process (1.0), 0.25, 1.0e-3);
    }
    {
        const DiodeModel d;
        Circuit c; c.input ("in"); c.R ("in", "out", 2.2e3); c.diode ("out", "0", d); c.diode ("0", "out", d); c.output ("out");
        c.prepare (fs);
        for (double vin : { 0.05, 0.5, 4.5, -9.0 })
        {
            const double want = bisect ([&] (double v) { return (v - vin) / 2.2e3 + 2.0 * d.is * std::sinh (v / (d.n * kVt)); }, -1.5, 1.5);
            check ("antiparallel diode clipper", c.process (vin), want, 1.0e-5);
        }
        check ("diode clipper failures", (double) c.stats().failures, 0, 0);
    }
    {
        // Base fed from the supply through 1 M, collector through 2.2 k.
        const BjtModel q { 1.0e-14, 200.0, 2.0, false };
        const double vbe = bisect ([&] (double v) { return q.is / q.bf * (std::exp (v / kVt) - 1.0) - (9.0 - v) / 1.0e6; }, 0.0, 0.9);
        const double vc = 9.0 - 2.2e3 * q.is * std::exp (vbe / kVt);
        Circuit c; c.input ("in"); c.C ("in", "b", 1.0e-6); c.supply ("vcc", "0", 9.0);
        c.R ("vcc", "b", 1.0e6); c.R ("vcc", "c", 2.2e3); c.bjt ("c", "b", "0", q); c.output ("c");
        check ("NPN stage solves", c.prepare (fs), 1, 0);
        check ("NPN collector bias", c.process (0.0), vc, 0.01);
        const double gm = q.is * std::exp (vbe / kVt) / kVt;
        check ("NPN small-signal gain", gainAt (c, fs, 1000.0, 1.0e-4), gm * 2.2e3, gm * 2.2e3 * 0.01);

        BjtModel pq = q; pq.pnp = true;
        Circuit p; p.input ("in"); p.C ("in", "b", 1.0e-6); p.supply ("vee", "0", -9.0);
        p.R ("vee", "b", 1.0e6); p.R ("vee", "c", 2.2e3); p.bjt ("c", "b", "0", pq); p.output ("c");
        p.prepare (fs);
        check ("PNP mirrors NPN bias", p.process (0.0), -vc, 0.01);
    }
    {
        const JfetModel j { 5.0e-3, -2.0, 0.0, false };
        const double id = bisect ([&] (double i) { const double ov = 2.0 - 470.0 * i; return i - (ov > 0 ? j.idss * ov * ov / 4.0 : 0.0); }, 0.0, 4.0e-3);
        Circuit c; c.input ("g"); c.supply ("vdd", "0", 9.0); c.R ("vdd", "d", 1.0e3); c.R ("s", "0", 470.0); c.jfet ("d", "g", "s", j); c.output ("d");
        c.prepare (fs);
        check ("JFET self-bias drain voltage", c.process (0.0), 9.0 - 1.0e3 * id, 1.0e-3);
    }
    {
        Circuit c; c.input ("in"); c.R ("in", "m", 10.0e3); c.R ("m", "out", 100.0e3); c.opampIdeal ("0", "m", "out"); c.output ("out");
        c.prepare (fs); check ("ideal op-amp, gain -10", c.process (0.1), -1.0, 1.0e-6);

        Circuit r; r.input ("in"); r.R ("in", "m", 10.0e3); r.R ("m", "out", 100.0e3); r.opamp ("0", "m", "out", { 2.0e4, 4.5, -4.5 }); r.output ("out");
        r.prepare (fs);
        check ("op-amp with rails, small signal", r.process (0.1), -1.0, 2.0e-3);
        check ("op-amp with rails, clipped", r.process (3.0), -4.5, 0.15);
        check ("op-amp recovers from clipping", r.process (-0.1), 1.0, 2.0e-3);
    }
    {
        SlewOpAmpModel m; m.gbw = 1.0e6; m.slew = 0.3e6; m.hi = 15.0; m.lo = -15.0;
        Circuit c; c.input ("in"); c.opampSlew ("in", "out", "out", m); c.output ("out"); c.R ("out", "0", 10.0e3);
        check ("slewing follower solves", c.prepare (fs), 1, 0);
        for (int i = 0; i < 2000; ++i) c.process (-4.0);
        c.process (4.0); const double a = c.process (4.0), b = c.process (4.0);
        check ("slew rate, V/us", (b - a) * fs * 1.0e-6, 0.3, 0.005);
    }
    {
        Circuit c; c.input ("in"); c.C ("in", "g", 22.0e-9); c.R ("g", "0", 1.0e6); c.supply ("b", "0", 300.0);
        c.R ("b", "p", 100.0e3); c.R ("k", "0", 1.5e3); c.C ("k", "0", 22.0e-6); c.triode ("p", "g", "k", {}); c.output ("p");
        check ("triode stage solves", c.prepare (fs), 1, 0);
        checkRange ("12AX7 plate voltage", c.process (0.0), 160.0, 230.0);
        checkRange ("12AX7 stage gain", gainAt (c, fs, 1000.0, 0.01), 50.0, 70.0);
    }
    {
        // Stress: a diode clipper around an op-amp, swept hard, controls moving.
        Circuit c; c.input ("in"); c.C ("in", "p", 1.0e-6); c.R ("p", "0", 10.0e3);
        c.opamp ("p", "m", "out", { 2.0e4, 4.5, -4.5 }); c.R ("m", "z", 4.7e3); c.C ("z", "0", 47.0e-9);
        c.R ("m", "d", 51.0e3); const int drive = c.rheostat ("d", "out", 500.0e3, Taper::audio, 0.5); c.C ("m", "out", 51.0e-12);
        c.diodePair ("m", "out", {}, {}); c.output ("out");
        c.prepare (fs);
        const int n = (int) fs * 4; double peak = 0.0;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i)
        {
            if (i % 64 == 0) c.setPot (drive, 0.5 + 0.5 * std::sin (i * 1.0e-4));
            peak = std::max (peak, std::abs (c.process (2.0 * std::sin (2.0 * kPi * (80.0 + i * 0.02) * i / fs))));
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        check ("feedback clipper failures", (double) c.stats().failures, 0, 0);
        check ("feedback clipper non-finite", c.stats().nonFinite, 0, 0);
        checkRange ("feedback clipper peak output", peak, 0.5, 4.6);
        std::printf ("      mean iterations %.2f, worst %d, %.1f x real time at %.0f Hz\n",
                     (double) c.stats().iterations / (double) c.stats().samples, c.stats().maxIterations, n / fs / secs, fs);
    }

    const auto stress = [&] (const char* name, Circuit& c, double amp, const std::function<void (int)>& control)
    {
        check (name, c.prepare (fs), 1, 0);
        for (double v : c.operatingPoint()) std::printf ("      port at rest %.4f V\n", v);
        const int n = (int) fs * 2;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i)
        {
            if (i % 64 == 0) control (i);
            c.process (amp * std::sin (2.0 * kPi * (80.0 + i * 0.04) * i / fs) * (0.6 + 0.4 * std::sin (i * 7.0e-4)));
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        check ("   failures under stress", (double) c.stats().failures, 0, 0);
        check ("   non-finite under stress", c.stats().nonFinite, 0, 0);
        std::printf ("      ports %d, mean iterations %.2f, worst %d, %.1f x real time\n", c.numPorts(),
                     (double) c.stats().iterations / (double) c.stats().samples, c.stats().maxIterations, n / fs / secs);
    };
    {
        // Slew-limited op-amp at very high gain into hard clipping diodes.
        Circuit c; c.input ("in"); c.supply ("vcc", "0", 9.0); c.supply ("ref", "0", 4.5);
        c.C ("in", "p", 22.0e-9); c.R ("p", "ref", 1.0e6);
        SlewOpAmpModel m; m.gbw = 1.0e6; m.slew = 0.3e6; m.hi = 8.0; m.lo = 1.0;
        c.opampSlew ("p", "m", "o", m); const int g = c.rheostat ("m", "o", 100.0e3, Taper::linear, 1.0); c.C ("m", "o", 100.0e-12);
        c.R ("m", "a", 47.0); c.C ("a", "0", 2.2e-6); c.R ("m", "b", 560.0); c.C ("b", "0", 4.7e-6);
        c.C ("o", "q", 4.7e-6); c.R ("q", "y", 1.0e3); c.diodePair ("y", "0", {}, {}); c.output ("y"); c.R ("y", "0", 1.0e6);
        stress ("high-gain slewing clipper solves", c, 1.0, [&] (int i) { c.setPot (g, 0.5 + 0.5 * std::cos (i * 9.0e-5)); });
    }
    {
        // Two transistors with shared feedback bias: strongly coupled junctions.
        const BjtModel q { 1.0e-14, 110.0, 2.0, false };
        Circuit c; c.input ("in"); c.supply ("vcc", "0", 9.0); c.C ("in", "b1", 2.2e-6);
        c.R ("vcc", "c1", 33.0e3); c.bjt ("c1", "b1", "0", q); c.bjt ("c2", "c1", "e2", q);
        c.R ("vcc", "t", 470.0); c.R ("t", "c2", 8.2e3); c.R ("b1", "e2", 100.0e3);
        const int fuzz = c.pot ("0", "w", "e2", 1.0e3, Taper::linear, 1.0); c.C ("w", "0", 22.0e-6);
        c.C ("t", "o", 10.0e-9); c.R ("o", "0", 500.0e3); c.output ("o");
        stress ("two-transistor fuzz solves", c, 0.5, [&] (int i) { c.setPot (fuzz, 0.5 + 0.5 * std::cos (i * 9.0e-5)); });
    }

    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed == 0 ? 0 : 1;
}
