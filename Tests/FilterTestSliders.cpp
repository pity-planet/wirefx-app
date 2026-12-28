// The two graphic equalisers that are circuits. Expected curves: the numbers of the
// specification, and the node equations of an ideal amplifier with ten or five series
// resonances, solved here by hand. Loud signals: the solver in core/Circuit with a second
// copy of the parts.
#include "FilterTestMotion.h"
#include "../Source/dsp/effects/filter/SliderCircuits.h"

using namespace filtertest;
using namespace mr;

namespace
{
// Between the amplifier's inputs, both at voltage v, every slider is two resistors: r1 to
// the source side, r2 to the feedback side. The branch draws v / (r1 || r2 + Z); the
// share r2 / (r1 + r2) comes from the source side, the rest from the feedback side.
using Impedance = std::function<Complex (int band, Complex s)>;
double curveDb (double hz, const std::vector<double>& position, double ohms, const Impedance& z)
{
    const Complex s (0.0, 2.0 * kPi * hz);
    Complex in = 1.0, out = 1.0;
    for (size_t k = 0; k < position.size(); ++k)
    {
        const double r1 = 50.0e3 * position[k] + 1.0, r2 = 50.0e3 * (1.0 - position[k]) + 1.0;
        const Complex i = 1.0 / (r1 * r2 / (r1 + r2) + z ((int) k, s));
        in += ohms * i * r2 / (r1 + r2); out += ohms * i * r1 / (r1 + r2);
    }
    return db (std::abs (out / in));
}
Complex gyrator (int band, Complex s)
{
    static constexpr double parts[10][3] { { 4.7e-6, 1.0e-7, 1.0e5 }, { 2.2e-6, 4.7e-8, 1.2e5 }, { 1.0e-6, 3.3e-8, 1.0e5 }, { 6.8e-7, 1.5e-8, 9.1e4 }, { 3.3e-7, 1.0e-8, 6.8e4 },
                                           { 1.5e-7, 6.8e-9, 5.1e4 }, { 6.8e-8, 4.7e-9, 4.3e4 }, { 3.3e-8, 3.3e-9, 3.3e4 }, { 2.2e-8, 1.5e-9, 2.7e4 }, { 2.2e-8, 0.0, 0.0 } };
    const auto& p = parts[band];
    // The follower sees the voltage across R behind C2 and drives the node through 470 ohm.
    return 1.0 / (s * p[0]) + 470.0 * (1.0 + s * p[2] * p[1]) / (1.0 + s * 470.0 * p[1]);
}
// Ohm of the coils' windings as a parts dealer states them. The specification calculated
// with 1 ohm everywhere, which lifts its lowest band by 0.2 dB.
constexpr double kWire[5] { 15.0, 5.0, 4.0, 2.0, 1.0 };
Complex coil (int band, Complex s)
{
    static constexpr double parts[5][3] { { 470.0, 1.0, 3.3e-6 }, { 470.0, 0.39, 4.7e-7 }, { 470.0, 0.22, 2.2e-7 }, { 1000.0, 0.068, 1.5e-7 }, { 1000.0, 0.033, 3.3e-8 } };
    return parts[band][0] + kWire[band] + s * parts[band][1] + 1.0 / (s * parts[band][2]);
}
// Highest point and width of a curve, on the grid of the specification.
Response::Peak peakOnPaper (const std::vector<double>& position, double ohms, const Impedance& z, double lo, double hi)
{
    double best = -1.0e9, x = 0.0;
    for (double t = std::log (lo); t < std::log (hi); t += 0.0005) { const double v = curveDb (std::exp (t), position, ohms, z); if (v > best) { best = v; x = t; } }
    const auto edge = [&] (double dir) { double t = x; while (curveDb (std::exp (t), position, ohms, z) >= best - 3.0103) t += dir * 0.0005; return std::exp (t); };
    const double q = std::exp (x) / (edge (1.0) - edge (-1.0));
    return { std::exp (x), best, q, q };
}
// The same circuits as netlists for the core solver, sliders at `position`.
void netlist (circuit::Circuit& c, bool coils, const std::vector<double>& position)
{
    const auto name = [] (const char* n, size_t k) { return n + std::to_string (k); };
    const double ohms = coils ? 3.3e3 : 2.4e3;
    if (coils)
    {
        // With its resting voltages: bias, two junctions as a current through 10 k, supply.
        c.supply ("vee", "0", -23.0); c.input ("in"); c.C ("in", "base", 1.0e-7); c.R ("vee", "base", 470.0e3); c.R ("base", "0", 1.0e6);
        c.supply ("far", "0", -12000.0); c.R ("far", "lift", 1.0e8); c.R ("lift", "e", 1.0e4); c.opampIdeal ("base", "lift", "e"); c.R ("e", "p", ohms);
    }
    else { c.input ("in"); c.R ("in", "p", ohms); }
    c.R ("m", "o", ohms);
    for (size_t k = 0; k < position.size(); ++k)
    {
        const std::string w = name ("w", k), a = name ("a", k), b = name ("b", k), g = name ("g", k);
        c.R ("p", w.c_str(), 5.0e4 * position[k] + 1.0); c.R (w.c_str(), "m", 5.0e4 * (1.0 - position[k]) + 1.0);
        if (coils) { const auto& x = filter::kCoils[k]; c.R (w.c_str(), a.c_str(), x.ohms + kWire[k]); c.L (a.c_str(), b.c_str(), x.henries); c.C (b.c_str(), "0", x.farads); continue; }
        const auto& x = filter::kGyrators[k];
        c.C (w.c_str(), a.c_str(), x.first);
        if (x.ohms > 0.0) { c.C (a.c_str(), b.c_str(), x.second); c.R (b.c_str(), "0", x.ohms); c.opampIdeal (b.c_str(), g.c_str(), g.c_str()); c.R (g.c_str(), a.c_str(), 470.0); }
        else c.R (a.c_str(), "0", 470.0);
    }
    circuit::OpAmpModel amp; amp.gain = 1.0e6; amp.lo = coils ? -22.5 : -13.5; amp.hi = coils ? -0.2 : 13.5;
    c.opamp ("p", "m", "o", amp);
    if (coils) { c.C ("o", "out", 1.0e-6); c.R ("out", "0", 1.0e6); c.output ("out"); c.output ("base"); }
    c.output ("o");
}
// Difference between the block and the reference for the same input, in dB of the reference.
double againstCore (Subject& u, bool coils, const std::vector<double>& position, const Signal& in)
{
    circuit::Circuit c; netlist (c, coils, position);
    if (! c.prepare (u.fs() * 4.0)) return 0.0;
    dsp::Oversampler over; over.setFactor (4);
    const Signal got = u.settle().run (in).l;
    double error = 0.0, power = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
    {
        const double want = over.process (in[i] * kVolts, [&c] (double x) { return c.process (x); }) / kVolts;
        error += (got[i] - want) * (got[i] - want); power += want * want;
    }
    return 10.0 * std::log10 (error / power);
}

const double kSpots[] { 25.0, 60.0, 130.0, 300.0, 700.0, 1500.0, 3300.0, 6000.0, 9000.0, 13000.0, 16000.0, 20000.0 };

void gyratorTen()
{
    std::puts ("--- filter.eq-gyrator10");
    Subject u ("filter.eq-gyrator10");
    static constexpr double hz[] { 33.5, 65.4, 127.1, 239.5, 488.7, 1020.3, 1991.0, 3902.0, 7872.5 }, boost[] { 13.58, 13.16, 12.74, 12.53, 12.25, 12.11, 12.11, 12.19, 12.73 };
    static constexpr double q[] { 1.98, 2.16, 2.4, 1.89, 1.89, 1.95, 2.16, 2.2, 1.7 }, label[] { 31.2, 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 };
    const auto all = [&u] (double v) { for (int k = 1; k <= 10; ++k) u.set ("b" + std::to_string (k), v); };
    for (int k = 0; k < 9; ++k)
    {
        const std::string id = "b" + std::to_string (k + 1), who = "band " + std::to_string (k + 1);
        const auto p = Response (u.set (id, 12.0), false, 2.0).peak (hz[k] / 2.0, std::min (hz[k] * 2.0, 18000.0));
        share (who + " full up: centre, Hz", p.hz, hz[k], 2.0);
        near ("  boost, dB", p.db, boost[k], 0.3);
        share ("  Q", p.q, q[k], 6.0);
        share ("  against the label", p.hz, label[k], 9.0);
        const double down = Response (u.set (id, -12.0), false, 2.0).gainDb (hz[k]);
        near ("  full down is the mirror image, dB", down, -boost[k], 0.3);
        const double three = Response (u.set (id, 6.0), false, 2.0).gainDb (hz[k]);      // 0.75 of the travel
        between ("  three quarters of the way, dB", three, 0.55, 0.85);
        u.set (id, 0.0);
    }
    {
        const Response top (u.set ("b10", 12.0));
        static constexpr double at[] { 5000.0, 10000.0, 16000.0, 20000.0 }, want[] { 4.1, 8.3, 10.8, 11.7 };
        for (int k = 0; k < 4; ++k) near ("16 kHz band full up at " + std::to_string ((int) at[k]) + " Hz, dB", top.gainDb (at[k]), want[k], 0.5);
        yes ("  a shelf: it still rises towards 20 kHz", top.gainDb (20000.0) > top.gainDb (16000.0));
        u.set ("b10", 0.0);
    }
    all (12.0); near ("all sliders full up at 1 kHz, dB", Response (u, false, 2.0).gainDb (1000.0), 16.9, 0.4);
    all (0.0);
    double worst = 0.0;
    { const Response flat (u); for (double f = 20.0; f <= 20000.0; f *= 1.05) worst = std::max (worst, std::abs (flat.gainDb (f))); }
    between ("all sliders in the middle: off 0 dB between 20 Hz and 20 kHz by", worst, 0.0, 0.05);

    // Three settings against the equations on paper.
    static constexpr double settings[3][10] { { 12, -12, 6, 11, -9, 3, 12, -12, 9, -12 }, { -3, 9, 11.5, -11.5, 10, -10, 0, 8, -8, 12 }, { -12, -12, -12, 12, 12, 12, 0, 0, 12, 12 } };
    for (const auto& set : settings)
    {
        std::vector<double> position;
        for (int k = 0; k < 10; ++k) { u.set ("b" + std::to_string (k + 1), set[k]); position.push_back (0.5 + set[k] / 24.0); }
        const Response r (u, false, 2.0);
        double below = 0.0, above = 0.0;
        for (double f : kSpots) (f < 10000.0 ? below : above) = std::max (f < 10000.0 ? below : above, std::abs (r.gainDb (f) - curveDb (f, position, 2.4e3, gyrator)));
        between ("mixed setting against the node equations, 25 Hz to 9 kHz, dB", below, 0.0, 0.15);
        between ("  13 to 20 kHz, dB", above, 0.0, 0.25);
        between ("  noise at -20 dBFS against the core solver, difference in dB", againstCore (u, false, position, noise (12000, 0.1, 7)), -400.0, -80.0);
    }
    {
        // The amplifier's rail: a loud tone with its band full up.
        all (0.0); u.set ("b6", 12.0).settle();
        const Signal out = u.run (sine (24000, 48000.0, 1020.0, 0.99)).l;
        std::vector<double> position (10, 0.5); position[5] = 1.0;
        between ("loud tone in a full band against the core solver, difference in dB", againstCore (u, false, position, sine (12000, 48000.0, 1020.0, 0.99)), -400.0, -25.0);
        between ("  its peak, V", peakOf (out, 12000) * kVolts, 13.0, 15.5);
        u.set ("b6", 0.0).settle();
        const Signal clean = u.run (sine (24000, 48000.0, 1000.0, 0.99)).l;
        between ("the same tone with flat sliders: third harmonic, dB", db (amplitude (clean, 12000, 12000, 48000.0, 3000.0) / 0.99), -400.0, -110.0);
    }
    {
        // Sliders thrown while a tone plays: no step, nothing far from the tone.
        Subject v ("filter.eq-gyrator10", 48000.0, 480);
        Signal s = sine (48000, 48000.0, 200.0, 0.2), t = s;
        for (int at = 0; at < 48000; at += 480) { v.set ("b4", 12.0 * std::sin (at * 0.0004)); v.run (s.data() + at, t.data() + at, 480); }
        double high = 0.0; for (double f = 6000.0; f < 20000.0; f += 173.0) high = std::max (high, amplitude (s, 4800, 38400, 48000.0, f));
        between ("a slider moved for a second under a 200 Hz tone: anything above 6 kHz, dB", db (high / 0.2), -400.0, -80.0);
    }
    between ("share of one core, %", cost (u), 0.0, 6.0);
}

void coilFive()
{
    std::puts ("--- filter.eq-coil5");
    Subject u ("filter.eq-coil5");
    static constexpr double hz[] { 85.4, 370.0, 723.0, 1626.3, 4999.4 }, boost[] { 16.12, 15.39, 15.25, 10.32, 10.86 }, q[] { 1.14, 1.86, 2.03, 0.56, 0.86 };
    static constexpr double ninety[] { 3.08, 2.65, 2.59, 2.47, 2.67 }, label[] { 80.0, 240.0, 750.0, 2200.0, 6600.0 }, alone[] { 87.6, 371.7, 723.4, 1576.0, 4823.0 };
    // The coupling capacitor in front sees 470 k beside 1 M: 5 Hz. The one behind sees 1 M.
    const auto coupled = [] (double f) { const double a = 2.0 * kPi * f * 1.0e-7 * 1.0 / (1.0 / 470.0e3 + 1.0e-6), b = 2.0 * kPi * f * 1.0e-6 * 1.0e6; return db (a / std::sqrt (1.0 + a * a) * b / std::sqrt (1.0 + b * b)); };
    for (int k = 0; k < 5; ++k)
    {
        const std::string id = "b" + std::to_string (k + 1), who = "band " + std::to_string (k + 1);
        const double lo = k == 3 ? 700.0 : hz[k] / 2.2, hi = k == 3 ? 4000.0 : hz[k] * 2.2;
        const auto p = Response (u.set (id, 100.0), false, 2.0).peak (lo, hi);
        share (who + " full up: centre, Hz", p.hz, hz[k], 2.0);
        near ("  boost, dB", p.db, boost[k], 0.3);
        std::vector<double> position (5, 0.5); position[(size_t) k] = 1.0;
        const auto paper = peakOnPaper (position, 3.3e3, coil, k == 3 ? 700.0 : lo, hi);
        share ("  Q against the equations on paper", Response (u, false, 2.0).peak (lo / 1.5, std::min (hi * 2.5, 21000.0)).exactQ, paper.q, 6.0);
        share ("  Q of the paper against the specification", paper.q, q[k], 6.0);
        near ("  full down is the mirror image, dB", Response (u.set (id, -100.0), false, 2.0).gainDb (hz[k]), -boost[k], 0.3);
        near ("  at 90 % of the travel, dB", Response (u.set (id, 80.0), false, 2.0).peak (lo, hi).db, ninety[k], 0.3);
        u.set (id, 0.0);
        const auto& c = filter::kCoils[k];
        share ("  coil and capacitor alone, Hz", 1.0 / (2.0 * kPi * std::sqrt (c.henries * c.farads)), alone[k], 1.0);
    }
    const auto all = [&u] (double v) { for (int k = 1; k <= 5; ++k) u.set ("b" + std::to_string (k), v); };
    all (100.0);
    {
        const Response r (u, false, 2.0);
        static constexpr double want[] { 18.4, 13.7, 20.3, 14.3, 13.9 };
        for (int k = 0; k < 5; ++k) near ("all sliders full up at " + std::to_string ((int) label[k]) + " Hz, dB", r.gainDb (label[k]), want[k], 0.4);
    }
    all (0.0);
    {
        const Response flat (u, false, 2.0);
        double worst = 0.0, raw = 0.0;
        for (double f = 20.0; f <= 20000.0; f *= 1.05) { worst = std::max (worst, std::abs (flat.gainDb (f) - coupled (f))); if (f > 40.0) raw = std::max (raw, std::abs (flat.gainDb (f))); }
        between ("all sliders centred, off 0 dB by, without the coupling capacitors' share", worst, 0.0, 0.1);
        between ("  as it is, from 40 Hz", raw, 0.0, 0.1);
        near ("  the capacitors' share at 20 Hz, dB", flat.gainDb (20.0), -0.26, 0.05);
    }
    static constexpr double settings[3][5] { { 80, 40, -100, 50, 95 }, { -90, 100, 30, -100, 70 }, { 100, -60, 85, 90, -90 } };
    for (const auto& set : settings)
    {
        std::vector<double> position;
        for (int k = 0; k < 5; ++k) { u.set ("b" + std::to_string (k + 1), set[k]); position.push_back (0.5 + set[k] / 200.0); }
        const Response r (u, false, 2.0);
        double worst = 0.0;
        for (double f : kSpots) worst = std::max (worst, std::abs (r.gainDb (f) - coupled (f) - curveDb (f, position, 3.3e3, coil)));
        between ("mixed setting against the node equations, 25 Hz to 20 kHz, dB", worst, 0.0, 0.15);
        between ("  noise at -20 dBFS against the core solver, difference in dB", againstCore (u, true, position, noise (12000, 0.1, 8)), -400.0, -60.0);
    }
    {
        circuit::Circuit c; netlist (c, true, std::vector<double> (5, 0.5));
        yes ("the reference has an operating point", c.prepare (96000.0));
        c.process (0.0);
        near ("at rest: base of the follower, V", c.out (1), -15.4, 0.5);     near ("  the same in the block, V", filter::kCoilBase, c.out (1), 0.01);
        near ("  output of the amplifier, V", c.out (2), -14.2, 0.5);         near ("  the same in the block, V", filter::kCoilRest, c.out (2), 0.01);
    }
    {
        all (0.0); u.set ("b3", 100.0).settle();
        const Signal out = u.run (sine (24000, 48000.0, 723.0, 0.9)).l;
        double low = 0.0, high = 0.0;
        for (size_t i = 400; i < 4000; ++i) { low = std::min (low, (double) out[i] * kVolts); high = std::max (high, (double) out[i] * kVolts); }
        std::vector<double> position (5, 0.5); position[2] = 1.0;
        between ("loud tone in a full band against the core solver, difference in dB", againstCore (u, true, position, sine (12000, 48000.0, 723.0, 0.9)), -400.0, -25.0);
        between ("clips upward after about 14 V", high, 12.5, 16.0);
        between ("  and downward after about 8 V", low, -9.5, -7.5);
    }
    all (0.0);
    between ("share of one core, %", cost (u), 0.0, 6.0);
}
} // namespace

int main()
{
    gyratorTen(); coilFive();
    for (const char* id : { "filter.eq-gyrator10", "filter.eq-coil5" }) contract (id);
    return finish();
}
