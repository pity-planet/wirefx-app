// The circuit solver of the family: against answers worked out by hand, against the
// shared solver of the project, and what it can do beyond that one.
#include "FuzzTestTools.h"
#include "../Source/dsp/effects/fuzz/Wide.h"

using namespace fuzztest;
using mr::fuzz::Net;
using mr::fuzz::Taper;

namespace
{
constexpr double kVt = 0.02585;

// Gain of a sine through input 0 to output 0.
template <class Circuit>
double gainOf (Circuit& c, double fs, double hz, double volts, double seconds = 0.2)
{
    const int n = (int) std::lround (fs / hz), settle = (int) (seconds * hz) + 4, periods = 4;
    Complex s;
    for (int i = 0; i < n * (settle + periods); ++i) { const double p = 2.0 * kPi * (i % n) / n, y = c.process (volts * std::sin (p)); if (i >= n * settle) s += y * std::polar (1.0, -p); }
    return db (2.0 * std::abs (s) / (n * periods) / volts);
}

void byHand()
{
    title ("by hand");
    const double fs = 384000.0;
    double most = 0.0;
    {
        std::vector<double> x, value (4), slope (4);
        for (double a = -650.0; a < 59.0; a += 0.773)
        {
            const double in[4] { a, a + 0.1, a + 0.2, a + 0.3 };
            mr::fuzz::exponentials (in, value.data(), slope.data(), 4);
            for (int k = 0; k < 4; ++k) take (most, value[(size_t) k] / std::exp (in[k]) - 1.0);
        }
        between ("exponential, largest relative error", most, 0, 1.0e-9);
        const double in[4] { 60.0, 61.0, 100.0, -900.0 };
        mr::fuzz::exponentials (in, value.data(), slope.data(), 4);
        near ("exponential beyond 60 goes on as a straight line", value[2] / std::exp (60.0), 41.0, 1.0e-6);
        near ("and very far down it is nothing", value[3], 0, 1.0e-300);
    }
    {
        Net n; n.input ("in"); n.R ("in", "out", 1.0e4); n.C ("out", "0", 1.0e-8); n.output ("out"); n.prepare (fs);
        const double f = fs / 241.0; // 1593 Hz, by the corner at 1591.5 Hz
        near ("low-pass near its corner, dB", gainOf (n, fs, f, 1.0), -10.0 * std::log10 (1.0 + std::pow (f / 1591.549, 2.0)), 0.002);
    }
    {
        // Coil and capacitor: resonance at 5033 Hz, there only the resistor is left.
        Net n; n.input ("in"); n.L ("in", "a", 0.1); n.C ("a", "out", 1.0e-8); n.R ("out", "0", 2000.0); n.output ("out"); n.prepare (fs);
        const double f = fs / 200.0, w = 2.0 * kPi * f, x = w * 0.1 - 1.0 / (w * 1.0e-8);
        near ("series resonance, dB", gainOf (n, fs, f, 1.0), db (2000.0 / std::hypot (2000.0, x)), 0.02);
    }
    {
        // Ratio 2, loaded with 8 k: the primary sees 2 k behind its 1 k source.
        Net n; n.input ("in"); n.R ("in", "p", 1000.0); n.transformer ("p", "0", "s", "0", 2.0); n.R ("s", "0", 8000.0); n.output ("s"); n.prepare (fs);
        near ("transformer with load", n.process (1.0), 2.0 * 2000.0 / 3000.0, 1.0e-6);
    }
    {
        // 1 V through 1 k into a silicon diode: (1 - v) / 1000 = Is (exp (v / nVt) - 1).
        double v = 0.5;
        for (int k = 0; k < 50; ++k) { const double e = 2.52e-9 * std::exp (v / (1.752 * kVt)); v -= (e - 2.52e-9 - (1.0 - v) / 1000.0) / (e / (1.752 * kVt) + 0.001); }
        Net n; n.input ("in"); n.R ("in", "out", 1000.0); n.diode ("out", "0", {}); n.output ("out"); n.prepare (fs);
        near ("diode at 1 V behind 1 k, V", n.process (1.0), v, 1.0e-6);
        for (int k = 0; k < 5; ++k) n.process (-1.0);
        near ("and reversed, V", n.out (0), -1.0 + 1000.0 * 2.52e-9, 1.0e-6);
    }
    {
        // Emitter degeneration: the collector current is what the base divider leaves over
        // the emitter resistor.
        Net n; n.input ("in"); n.supply ("v", "0", 9.0); n.C ("in", "b", 1.0e-5); n.R ("v", "b", 100.0e3); n.R ("b", "0", 22.0e3); n.R ("v", "c", 4.7e3); n.R ("e", "0", 1000.0);
        n.bjt ("c", "b", "e", { 1.0e-14, 200.0, 3.0 }); n.output ("c"); n.prepare (fs);
        const double thevenin = 9.0 * 22.0 / 122.0, source = 100.0e3 * 22.0 / 122.0;
        double ie = 1.0e-3;
        for (int k = 0; k < 200; ++k) ie = 0.5 * ie + 0.5 * (thevenin - kVt * std::log (ie * 200.0 / 201.0 / 1.0e-14)) / (1000.0 + source / 201.0);
        near ("collector of a biased transistor, V", n.voltage ("c"), 9.0 - 4.7e3 * ie * 200.0 / 201.0, 0.002);
        const double re = kVt / (ie * 200.0 / 201.0) * 200.0 / 201.0;
        near ("its gain, dB", gainOf (n, fs, 1000.0, 1.0e-4, 0.4), db (4.7e3 * 200.0 / 201.0 / (1000.0 + re)), 0.02);
    }
}

// The shared solver and this one take the same calls.
template <class N> void feedbackPair (N& c)
{
    const mr::circuit::BjtModel a { 1.0e-6, 75.0, 1.2 }, b { 1.0e-6, 125.0, 1.2 };
    c.input ("in"); c.R ("in", "jack", 1.0e3); c.supply ("v", "0", 9.0); c.C ("jack", "b1", 2.2e-6); c.bjt ("c1", "b1", "0", a); c.R ("v", "c1", 33.0e3);
    c.bjt ("c2", "c1", "e2", b); c.R ("v", "t", 470.0); c.R ("t", "c2", 8.2e3); c.R ("b1", "e2", 100.0e3); c.pot ("0", "w", "e2", 1.0e3, Taper::linear, 0.8); c.C ("w", "0", 20.0e-6);
    c.C ("t", "o", 10.0e-9); c.pot ("0", "out", "o", 500.0e3, Taper::audio, 1.0); c.output ("out");
}
template <class N> void clippers (N& c)
{
    const mr::circuit::BjtModel q { 1.0e-14, 220.0, 3.0 };
    c.input ("in"); c.supply ("v", "0", 9.0); c.R ("in", "a", 8.2e3); c.C ("a", "b", 100.0e-9);
    const auto stage = [&] (const char* b, const char* o, const char* e, const char* d) { c.R (b, "0", 100.0e3); c.R (b, o, 470.0e3); c.C (b, o, 500.0e-12); c.R ("v", o, 10.0e3); c.bjt (o, b, e, q); c.R (e, "0", 100.0); c.C (b, d, 100.0e-9); c.diodePair (d, o, {}, {}); };
    stage ("b", "c", "e", "d"); c.C ("c", "f", 100.0e-9); c.R ("f", "b2", 8.2e3); stage ("b2", "c2", "e2", "d2"); c.C ("c2", "out", 1.0e-6); c.R ("out", "0", 1.0e5); c.output ("out");
}
template <class N> void opAmps (N& c)
{
    c.input ("in"); c.supply ("vref", "0", 4.5); c.C ("in", "p", 1.0e-6); c.R ("p", "vref", 10.0e3);
    c.opamp ("p", "m", "x", { 2.0e4, 8.0, 1.5 }); c.R ("m", "g", 1.0e3); c.C ("g", "0", 1.0e-6); c.R ("m", "x", 200.0e3);
    c.R ("x", "n", 10.0e3); c.opampSlew ("vref", "n", "out", { 1.0e6, 0.5e6, 1.0e5, 8.0, 1.0 }); c.R ("n", "out", 47.0e3); c.output ("out");
}
template <class N> void jfets (N& c)
{
    const mr::circuit::JfetModel j { 4.0e-3, -0.55, 0.01 };
    c.input ("in"); c.supply ("v", "0", 9.0); c.C ("in", "g", 1.0e-7); c.R ("g", "0", 1.0e6); c.jfet ("d", "g", "s", j); c.R ("v", "d", 2.2e3); c.R ("s", "0", 330.0); c.C ("s", "0", 1.0e-5); c.C ("d", "out", 1.0e-6); c.R ("out", "0", 1.0e5); c.output ("out");
}

template <class F, class G>
void compare (const char* name, F shared, G own, double volts)
{
    mr::circuit::Circuit a; shared (a);
    Net b; own (b);
    const double fs = 384000.0;
    if (! a.prepare (fs) || ! b.prepare (fs)) { yes (std::string (name) + ": both circuits start", false); return; }
    double most = 0.0, smooth = 0.0;
    uint32_t s = 5;
    for (int i = 0; i < 76800; ++i)
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        smooth += 0.05 * ((double) s / 2147483648.0 - 1.0 - smooth);
        const double x = volts * (std::sin (2.0 * kPi * 196.0 * i / fs) + 2.0 * smooth), y = a.process (x), z = b.process (x);
        most = std::max (most, std::abs (y - z));
    }
    between (std::string (name) + ": largest difference to the shared solver, V", most, 0, 2.0e-4);
    between ("  failures of either", (double) (a.stats().failures + b.stats().failures), 0, 0);
}

void beyond()
{
    title ("what the shared solver does not do");
    const double fs = 384000.0;
    {
        // A capacitor keeps its voltage and a coil its current when their size changes.
        Net n; n.input ("in"); n.R ("in", "a", 1000.0); const int c = n.C ("a", "0", 1.0e-6); n.output ("a"); n.prepare (fs);
        for (int i = 0; i < 40000; ++i) n.process (1.0);
        for (int i = 0; i < 100; ++i) n.process (0.0);
        const double before = n.out (0);
        n.setFarads (c, 2.0e-6);
        n.process (0.0);
        near ("capacitor doubled while discharging: next sample", n.out (0) / before, std::exp (-1.0 / (fs * 2.0e-3)), 1.0e-4);
        Net m; m.input ("in"); m.R ("in", "a", 1000.0); const int l = m.L ("a", "out", 0.5); m.R ("out", "0", 1.0); m.output ("out"); m.prepare (fs);
        for (int i = 0; i < 40000; ++i) m.process (1.0);
        const double current = m.out (0);
        m.setHenries (l, 1.0);
        m.process (1.0);
        near ("coil doubled with a steady current: next sample", m.out (0) / current, 1, 1.0e-6);
    }
    {
        // Rest after a change of controls: what reset() finds against waiting for it.
        Net n; feedbackPair (n); n.prepare (fs);
        n.setLeakage (0, 6.0); n.setPot (0, 0.3);
        for (int i = 0; i < 400000; ++i) n.process (0.0);
        const double waited = n.voltage ("c2");
        n.reset();
        near ("operating point after a change, found and waited for, V", n.voltage ("c2"), waited, 1.0e-4);
        Net battery; battery.input ("in"); const int v = battery.supply ("v", "0", 9.0); battery.R ("v", "a", 1000.0); battery.R ("a", "in", 1000.0); battery.output ("a"); battery.prepare (fs);
        battery.setVolts (v, 6.0);
        near ("supply changed while running, V", battery.process (0.0), 3.0, 1.0e-5);
    }
    {
        // A transistor with one junction where the other never conducts.
        Net full, single; clippers (full);
        single.input ("in"); single.supply ("v", "0", 9.0); single.R ("in", "a", 8.2e3); single.C ("a", "b", 100.0e-9);
        const auto stage = [&] (const char* b, const char* o, const char* e, const char* d) { single.R (b, "0", 100.0e3); single.R (b, o, 470.0e3); single.C (b, o, 500.0e-12); single.R ("v", o, 10.0e3); single.bjtForward (o, b, e, { 1.0e-14, 220.0, 3.0 }); single.R (e, "0", 100.0); single.C (b, d, 100.0e-9); single.diodePair (d, o, {}, {}); };
        stage ("b", "c", "e", "d"); single.C ("c", "f", 100.0e-9); single.R ("f", "b2", 8.2e3); stage ("b2", "c2", "e2", "d2"); single.C ("c2", "out", 1.0e-6); single.R ("out", "0", 1.0e5); single.output ("out");
        full.prepare (fs); single.prepare (fs);
        double most = 0.0;
        for (int i = 0; i < 76800; ++i) { const double x = 0.3 * std::sin (2.0 * kPi * 196.0 * i / fs); most = std::max (most, std::abs (full.process (x) - single.process (x))); }
        between ("clipping stages with one-junction transistors: difference, V", most, 0, 1.0e-4);
        between ("  and fewer ports", full.numPorts() - single.numPorts(), 2, 2);
    }
    {
        // Edge resolution: a comparator-like stage driven hard. Its mean over a step against
        // the same circuit at 64 times the rate.
        const auto build = [] (Net& n) { n.input ("in"); n.R ("in", "a", 1000.0); n.diodePair ("a", "0", {}, {}); n.R ("a", "out", 1.0e4); n.C ("out", "0", 1.0e-10); n.output ("out"); };
        Net coarse, plain, fine; build (coarse); build (plain); build (fine);
        const double rate = 192000.0; const int parts = 64;
        coarse.resolveEdges (0.02);
        coarse.prepare (rate); plain.prepare (rate); fine.prepare (rate * parts);
        double withEdges = 0.0, without = 0.0, last = 0.0, lastPlain = 0.0; int count = 0;
        const double hz = 1731.0;
        for (int i = 1; i < 19200; ++i)
        {
            double mean = 0.0;
            for (int k = 1; k <= parts; ++k)
            {
                // The coarse circuits see a straight line between two samples.
                const double x0 = 100.0 * std::sin (2.0 * kPi * hz * (i - 1) / rate), x1 = 100.0 * std::sin (2.0 * kPi * hz * i / rate);
                const double y = fine.process (x0 + (x1 - x0) * k / parts);
                mean += 0.5 * (last + y) / parts; last = y;
            }
            const double x = 100.0 * std::sin (2.0 * kPi * hz * i / rate);
            const double a = coarse.processResolved (x), b = plain.process (x), c = 0.5 * (b + lastPlain);
            lastPlain = b;
            if (i > 1000) { withEdges += (a - mean) * (a - mean); without += (c - mean) * (c - mean); ++count; }
        }
        between ("resolving edges brings the mean over a step closer to the truth by, dB", 10.0 * std::log10 (without / withEdges), 15, 100);
        between ("  remaining error, V rms", std::sqrt (withEdges / count), 0, 5.0e-3);
    }
}
} // namespace

int main()
{
    byHand();
    title ("against the shared solver, sine with noise");
    compare ("germanium feedback pair, 0.1 V", feedbackPair<mr::circuit::Circuit>, feedbackPair<Net>, 0.1);
    compare ("germanium feedback pair, 1 V", feedbackPair<mr::circuit::Circuit>, feedbackPair<Net>, 1.0);
    compare ("two diode clipping stages, 0.2 V", clippers<mr::circuit::Circuit>, clippers<Net>, 0.2);
    compare ("op-amps with rails and slew rate, 0.05 V", opAmps<mr::circuit::Circuit>, opAmps<Net>, 0.05);
    compare ("JFET stage, 0.5 V", jfets<mr::circuit::Circuit>, jfets<Net>, 0.5);
    beyond();
    return finish();
}
