// The valve reverb box against its schematic, the data sheets of its valves and
// transfer functions worked out separately.
#include "ReverbTestTools.h"
#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/reverb/BrownTank.h"
#include "../Source/dsp/effects/reverb/Springs.h"

using namespace reverbtest;
using namespace mr::reverb::brown;

namespace
{
const Complex j (0.0, 1.0);
Complex par (Complex a, Complex b) { return a * b / (a + b); }
Complex cap (double f, double farad) { return 1.0 / (j * 2.0 * reverbtest::kPi * f * farad); }

// Koren's triode once more, and its slopes at a point.
struct Valve { double mu, rp; };
double plateCurrent (const mr::circuit::TriodeModel& m, double g, double p)
{
    const double s = std::sqrt (m.kvb + p * p), e = p / m.kp * std::log (1.0 + std::exp (m.kp * (1.0 / m.mu + g / s)));
    return 2.0 * std::pow (e, m.ex) / m.kg1;
}
Valve valveAt (const mr::circuit::TriodeModel& m, double g, double p)
{
    const double gm = (plateCurrent (m, g + 1.0e-3, p) - plateCurrent (m, g - 1.0e-3, p)) / 2.0e-3, gp = (plateCurrent (m, g, p + 0.05) - plateCurrent (m, g, p - 0.05)) / 0.1;
    return { gm / gp, 1.0 / gp };
}

// Gain of a circuit at a frequency for a small sine, complex.
template <typename Fn>
Complex gainOf (Fn&& run, double fs, double f, double amp)
{
    const int turns = std::max (8, (int) (f * 0.25)), n = (int) std::lround (turns * fs / f), settle = (int) (0.6 * fs);
    const double hz = turns * fs / n; Complex sum = 0.0;
    for (int i = 0; i < settle + n; ++i) { const double w = 2.0 * reverbtest::kPi * hz * i / fs, y = run (amp * std::sin (w)); if (i >= settle) sum += y * std::polar (1.0, -w); }
    return sum * 2.0 * j / (n * amp);
}

void operatingPoints()
{
    mr::circuit::Circuit a, b, c;
    buildFirstStage (a); buildSecondStage (b); buildRecovery (c);
    yes ("the three netlists can be solved", a.prepare (96000.0) && b.prepare (96000.0) && c.prepare (48000.0));
    PowerStage p; p.prepare (96000.0);
    const auto point = [] (const mr::circuit::Circuit& x, size_t valve) { const auto& v = x.operatingPoint(); return std::pair { -v[2 * valve], v[2 * valve + 1] - v[2 * valve] }; }; // cathode, plate against ground
    const auto [k1, p1] = point (a, 0); const auto [k2, p2] = point (b, 0); const auto [k3, p3] = point (c, 0);
    share ("first 12AT7, plate, V", p1, 105.0, 0.20);          share ("first 12AT7, cathode, V", k1, 1.8, 0.20);
    share ("second 12AT7, plate, V", p2, 120.0, 0.20);         share ("second 12AT7, cathode, V", k2, 2.0, 0.20);
    share ("7025 recovery, plate, V", p3, 160.0, 0.20);        share ("7025 recovery, cathode, V", k3, 1.2, 0.20);
    share ("7025 follower, cathode, V", 250.0 - c.operatingPoint()[3], 130.0, 0.20);
    share ("6K6GT, cathode, V", p.cathodeVolts(), 24.0, 0.20); share ("6K6GT, plate, V", p.plateVolts(), 285.0, 0.20);
    // Current through the plate resistors against current through the cathode resistors.
    share ("first 12AT7, plate against cathode current", (250.0 - p1) / 110.0e3 / (k1 / 1500.0), 1.0, 0.02);
    share ("second 12AT7, plate against cathode current", (250.0 - p2) / 100.0e3 / (k2 / 1500.0), 1.0, 0.02);
}

void valves()
{
    // Published points of the data sheets.
    const auto six = [] (double g, double p) { return PowerStage::pentode (g, p, 250.0); };
    share ("6K6GT, 250 V, -18 V: plate, mA", 1.0e3 * six (-18, 250).plate, 32.0, 0.05);
    share ("6K6GT, 315 V, -21 V: plate, mA", 1.0e3 * six (-21, 315).plate, 25.5, 0.05);
    share ("6K6GT, 250 V, -18 V: mA/V", 1.0e4 * (six (-17.95, 250).plate - six (-18.05, 250).plate), 2.3, 0.05);
    share ("6K6GT, 315 V, -21 V: mA/V", 1.0e4 * (six (-20.95, 315).plate - six (-21.05, 315).plate), 2.1, 0.06);
    share ("6K6GT, 250 V, -18 V: kohm", 0.01 / (six (-18, 255).plate - six (-18, 245).plate), 90.0, 0.15);
    const auto s = PowerStage::slopes (-15.0, 200.0, 240.0);
    const auto up = PowerStage::pentode (-14.99, 200.0, 240.0), down = PowerStage::pentode (-15.01, 200.0, 240.0);
    share ("slope of the pentode against a difference", s.plateG, (up.plate - down.plate) / 0.02, 0.001);
    const auto t = driverTriode();
    share ("12AT7, 250 V, -2 V: mA", 1.0e3 * plateCurrent (t, -2, 250), 10.0, 0.05);
    share ("12AT7, 100 V, -1 V: mA", 1.0e3 * plateCurrent (t, -1, 100), 3.7, 0.05);
    share ("12AT7, 250 V, -2 V: kohm", 1.0e-3 * valveAt (t, -2, 250).rp, 10.9, 0.20);
}

// The quick solution of the first stage against its netlist, from millivolts to a level
// that cuts the valve off.
void firstStage()
{
    const double fs = 48000.0;
    mr::circuit::Circuit whole; buildFirstStage (whole); whole.prepare (fs);
    FirstStage quick; yes ("the first stage has a point of rest", quick.prepare (fs));
    close ("its cathode against the netlist, V", quick.cathodeVolts(), -whole.operatingPoint()[0], 0.002);
    close ("its plate against the netlist, V", quick.plateVolts(), whole.operatingPoint()[1] - whole.operatingPoint()[0], 0.05);
    const double idle = whole.process (0.0);
    double worst = 0.0;
    for (double amp : { 0.002, 0.05, 0.5, 4.0, 20.0 })
    {
        whole.reset(); quick.reset();
        double e = 0.0, d = 0.0;
        for (int i = 0; i < 24000; ++i)
        {
            const double t = i / fs, x = amp * (0.6 * std::sin (2.0 * reverbtest::kPi * 196.0 * t) + 0.4 * std::sin (2.0 * reverbtest::kPi * 1870.0 * t));
            const double a = whole.process (x) - idle, b = quick.process (x);
            e += a * a; d += (a - b) * (a - b);
        }
        worst = std::max (worst, powerDb (d / e) + 200.0);
    }
    between ("quick solution of the first stage against the netlist, worst error, dB", worst - 200.0, -200.0, -60.0);
    between ("and its failures", (double) quick.failures(), 0, 0);
}
void secondStage()
{
    const double fs = 96000.0;
    mr::circuit::Circuit whole; const int pot = buildSecondStage (whole); whole.prepare (fs);
    SecondStage quick; yes ("the second stage has a point of rest", quick.prepare (fs));
    close ("its cathode against the netlist, V", quick.cathodeVolts(), -whole.operatingPoint()[0], 0.002);
    close ("its plate against the netlist, V", quick.plateVolts(), whole.operatingPoint()[1] - whole.operatingPoint()[0], 0.05);
    double worst = 0.0, rest = 0.0;
    for (double dwell : { 0.1, 0.5, 1.0 }) for (double amp : { 0.02, 0.5, 2.0, 8.0 })
    {
        whole.setPot (pot, dwell); quick.dwell (dwell); whole.reset(); quick.reset();
        double e = 0.0, d = 0.0, mean = 0.0;             // the solver's tiny leaks shift the rest by a fraction of a millivolt
        for (int i = 0; i < 24000; ++i)
        {
            const double t = i / fs, x = amp * (0.6 * std::sin (2.0 * reverbtest::kPi * 330.0 * t) + 0.4 * std::sin (2.0 * reverbtest::kPi * 2710.0 * t));
            const double a = whole.process (x), b = quick.process (x);
            e += a * a; d += (a - b) * (a - b); mean += (a - b) / 24000.0;
        }
        d -= 24000.0 * mean * mean; rest = std::max (rest, std::abs (mean));
        std::printf ("      Dwell %.1f, %.2f V at the joint: %.1f V rms at the 6K6, difference %.1f dB\n", dwell, amp, std::sqrt (e / 24000), powerDb (d / e));
        worst = std::max (worst, powerDb (d / e) + 200.0);
    }
    between ("largest shift of the rest at the 6K6 grid, V", rest, 0.0, 0.005);
    between ("quick solution of the second stage against the netlist, worst error, dB", worst - 200.0, -200.0, -60.0);
    between ("and its failures", (double) quick.failures(), 0, 0);
}

void driver()
{
    // From the grid of the first valve to the grid of the 6K6, as a chain of dividers.
    const double fs = 192000.0, dwell = 0.5;
    mr::circuit::Circuit a, b;
    buildFirstStage (a); const int pot = buildSecondStage (b);
    a.prepare (fs); b.prepare (fs); b.setPot (pot, dwell);
    const Valve v1 = valveAt (driverTriode(), a.operatingPoint()[0], a.operatingPoint()[1]), v2 = valveAt (driverTriode(), b.operatingPoint()[0], b.operatingPoint()[1]);
    const auto theory = [&] (double f)
    {
        const Complex zk = par (1500.0, cap (f, 25.0e-6)), load = par (10.0e3, 250.0e3 + cap (f, 0.01e-6));
        const Complex joint = v1.mu * load / (v1.rp + (v1.mu + 1.0) * zk + 100.0e3 + load);
        const Complex grid = joint * 250.0e3 / (250.0e3 + cap (f, 0.01e-6)) * dwell;
        const Complex out = par (100.0e3, 220.0e3 + cap (f, 0.002e-6));
        return grid * v2.mu * out / (v2.rp + (v2.mu + 1.0) * 1500.0 + out) * 220.0e3 / (220.0e3 + cap (f, 0.002e-6));
    };
    const double idle = a.process (0.0);
    double worst = 0.0;
    for (double f : { 40.0, 100.0, 300.0, 1000.0, 5000.0 })
    {
        a.reset(); b.reset();
        const Complex got = gainOf ([&] (double x) { return b.process (a.process (x) - idle); }, fs, f, 1.0e-3);
        std::printf ("      %5.0f Hz: %.2f dB, theory %.2f dB\n", f, db (std::abs (got)), db (std::abs (theory (f))));
        worst = std::max (worst, std::abs (db (std::abs (got) / std::abs (theory (f)))));
    }
    between ("both 12AT7 stages against theory, worst, dB", worst, 0.0, 0.25);

    // Corners of the couplings, from the parts and the resistances around them.
    const double source1 = 1.0 / (1.0 / 10.0e3 + 1.0 / (100.0e3 + v1.rp)), source2 = 1.0 / (1.0 / 100.0e3 + 1.0 / (v2.rp + (v2.mu + 1.0) * 1500.0));
    share ("corner of 0.01 uF and Dwell, Hz", 1.0 / (2.0 * reverbtest::kPi * 0.01e-6 * (250.0e3 + source1)), 61.4, 0.10);
    share ("corner of 0.002 uF and 220 k, Hz", 1.0 / (2.0 * reverbtest::kPi * 0.002e-6 * (220.0e3 + source2)), 290.2, 0.10);

    // Input for a grid at 24 V, Dwell all the way up.
    b.setPot (pot, 1.0);
    double lo = 0.05, hi = 1.0;
    for (int k = 0; k < 12; ++k)
    {
        const double amp = 0.5 * (lo + hi); double top = 0.0;
        a.reset(); b.reset();
        for (int i = 0; i < 24000; ++i) { const double y = b.process (a.process (amp * std::sin (2.0 * reverbtest::kPi * 1000.0 * i / fs)) - idle); if (i > 12000) top = std::max (top, -y); }
        (top < 24.0 ? lo : hi) = amp;
    }
    share ("input that drives the 6K6 grid by 24 V, V", lo, 0.249, 0.25);
    between ("solver failures of the driver", (double) (a.stats().failures + b.stats().failures), 0, 0);
}

void power()
{
    const double fs = 192000.0;
    PowerStage p; p.prepare (fs);
    const auto s = PowerStage::slopes (-p.cathodeVolts(), p.plateVolts() - p.cathodeVolts(), 295.0 - p.cathodeVolts());
    double worst = 0.0;
    for (double f : { 100.0, 300.0, 1000.0, 3000.0 })
    {
        // Cathode: the sum of plate and screen current through 1 k and 25 uF. Plate: the
        // primary, the iron, and the coil of the tank through the turns ratio.
        const double n2 = 30.6 * 30.6; const Complex w = j * 2.0 * reverbtest::kPi * f;
        const Complex zk = par (1000.0, cap (f, 25.0e-6)), coil = 0.81 * n2 + w * (0.15 + 1.27e-3 * n2), z = par (par (w * 15.0, 75.0e3), coil);
        // Unknown: cathode voltage k and plate voltage v, for a grid of 1 V.
        const Complex zp = z + 417.0;
        const Complex a11 = 1.0 / zk + s.plateG + s.plateP + s.plateS + s.screenG + s.screenP + s.screenS, a12 = -(s.plateP + s.screenP), b1 = s.plateG + s.screenG;
        const Complex a21 = -(s.plateG + s.plateP + s.plateS), a22 = s.plateP + 1.0 / zp, b2 = -s.plateG;
        const Complex det = a11 * a22 - a12 * a21, k = (b1 * a22 - a12 * b2) / det, v = (a11 * b2 - a21 * b1) / det;
        (void) k;
        const Complex want = -v / zp * z / coil * 30.6;
        p.reset();
        const Complex got = gainOf ([&] (double x) { return p.process (x); }, fs, f, 1.0e-2);
        std::printf ("      %5.0f Hz: %.2f mA/V in the coil, theory %.2f\n", f, 1.0e3 * std::abs (got), 1.0e3 * std::abs (want));
        worst = std::max (worst, std::abs (db (std::abs (got) / std::abs (want))));
    }
    between ("output valve and transformer against theory, worst, dB", worst, 0.0, 0.25);
    // Driven hard the valve gives between nothing and some 80 mA, thirty times that in the coil.
    p.reset(); double least = 1.0, most = -1.0;
    for (int i = 0; i < 40000; ++i) { const double y = p.process (60.0 * std::sin (2.0 * reverbtest::kPi * 200.0 * i / fs)); if (i > 20000) { least = std::min (least, y); most = std::max (most, y); } }
    between ("largest swing of the coil current, A", most - least, 0.5, 4.8);
    between ("solver failures of the output stage", (double) p.failures(), 0, 0);
}

// Voltage at the output for 1 V behind the plate, by nodal analysis of the network
// between recovery plate, tone, mixer and follower.
Complex network (double source, double tone, double mixer, double f, bool coil)
{
    enum { plate, top, wiper, bottom, wet, out, through, follower, nodes };
    Complex a[nodes][nodes + 1] {};
    const auto stamp = [&a] (int m, int n, Complex y) { a[m][m] += y; if (n >= 0) { a[n][n] += y; a[m][n] -= y; a[n][m] -= y; } };
    const auto ohm = [] (double r) { return Complex (1.0 / std::max (r, 1.0)); };
    const auto farad = [f] (double c) { return j * 2.0 * reverbtest::kPi * f * c; };
    stamp (plate, -1, ohm (source));        stamp (plate, top, farad (0.1e-6));
    stamp (top, wiper, ohm (50.0e3 * (1.0 - tone))); stamp (wiper, bottom, ohm (50.0e3 * tone)); stamp (bottom, -1, farad (0.01e-6));
    stamp (wiper, wet, farad (250.0e-12));  stamp (wet, out, ohm (250.0e3 * (1.0 - mixer))); stamp (out, through, ohm (250.0e3 * mixer));
    stamp (through, follower, farad (0.1e-6)); stamp (follower, -1, ohm (600.0)); stamp (out, -1, ohm (1.0e6));
    if (coil) a[plate][nodes] = 1.0 / source; else a[follower][nodes] = 0.98 / 600.0;
    for (int c = 0; c < nodes; ++c)
    {
        int best = c;
        for (int r = c + 1; r < nodes; ++r) if (std::abs (a[r][c]) > std::abs (a[best][c])) best = r;
        std::swap (a[best], a[c]);
        for (int r = 0; r < nodes; ++r) if (r != c) { const Complex k = a[r][c] / a[c][c]; for (int q = c; q <= nodes; ++q) a[r][q] -= k * a[c][q]; }
    }
    return a[out][nodes] / a[out][out];
}

void recovery()
{
    // Tables of the specification: a source of 39 k behind the plate, 1 M at the output.
    const double hz[8] { 100, 200, 500, 1000, 2000, 3000, 5000, 8000 };
    const double wet[3][8] { { -31.93, -28.08, -25.93, -25.78, -26.65, -27.91, -30.48, -33.69 }, { -31.80, -27.62, -23.77, -20.36, -16.44, -14.56, -13.02, -12.31 }, { -31.49, -26.55, -20.40, -15.35, -10.73, -8.72, -7.15, -6.44 } };
    const double dry[3][8] { { -0.2, -0.2, -0.2, -0.2, -0.2, -0.2, -0.2, -0.2 }, { -1.23, -1.24, -1.34, -1.64, -2.54, -3.43, -4.62, -5.43 }, { -2.14, -2.15, -2.26, -2.60, -3.76, -5.18, -7.91, -11.12 } };
    const double fs = 384000.0;
    Recovery r;
    yes ("the recovery stage can be solved", buildLinearRecovery (r, fs));
    mr::circuit::Circuit whole; const RecoveryPots pots = buildRecovery (whole); whole.prepare (fs);
    const Valve v = valveAt (recoveryTriode(), whole.operatingPoint()[0], whole.operatingPoint()[1]);
    const double open = v.mu * 100.0e3 / (v.rp + 100.0e3); // plate voltage per volt at the grid, nothing connected
    std::printf ("      7025: mu %.1f, rp %.1f k, source %.1f k\n", v.mu, 1.0e-3 * v.rp, 1.0e-3 * v.rp * 100.0e3 / (v.rp + 100.0e3));
    const double source = v.rp * 100.0e3 / (v.rp + 100.0e3);
    double worstWet = 0.0, worstDry = 0.0, worstWhole = 0.0, worstTable = 0.0;
    for (int t = 0; t < 3; ++t) for (int i = 0; i < 8; ++i)
    {
        const auto measure = [&] (mr::circuit::Circuit& c, const RecoveryPots& p, bool coil, double tone, double mixer, double gain, double amp)
        {
            c.setPot (p.tone, tone); c.setPot (p.mixer, mixer); c.reset();
            return db (std::abs (gainOf ([&] (double x) { const double in[2] { coil ? gain * x : 0.0, coil ? 0.0 : gain * x }; c.processMulti (in); return c.out (0); }, fs, hz[i], amp)));
        };
        const double w = measure (r.circuit, r.pots, true, 0.5 * t, 1.0, r.wetGain, 0.01), d = measure (r.circuit, r.pots, false, 0.5, 0.5 * t, r.dryGain, 0.5);
        // The table with its own 39 k, the circuit with the source its valve really has.
        worstTable = std::max (worstTable, std::abs (db (std::abs (network (39.0e3, 0.5 * t, 1.0, hz[i], true))) - wet[t][i]));
        worstWet = std::max (worstWet, std::abs (w - db (open) - db (std::abs (network (source, 0.5 * t, 1.0, hz[i], true))))); worstDry = std::max (worstDry, std::abs (d - dry[t][i]));
        if (i % 3 != 0) continue;
        // The whole netlist with its valves, at levels the box really sees.
        worstWhole = std::max (worstWhole, std::abs (measure (whole, pots, true, 0.5 * t, 1.0, 1.0, 0.01) - w));
        worstWhole = std::max (worstWhole, std::abs (measure (whole, pots, false, 0.5, 0.5 * t, 1.0, 0.5) - d));
    }
    between ("nodal analysis against the table of the specification, worst, dB", worstTable, 0.0, 0.05);
    between ("wet network, Tone 0, 5, 10, 24 points, worst, dB", worstWet, 0.0, 0.1);
    {
        // The coupling of the dry sound: 0.05 uF into two times 2.2 M in parallel, then 0.1 uF into 1 M.
        auto& c = r.circuit; c.setPot (r.pots.mixer, 0.0); c.reset();
        const auto at = [&] (double f) { return std::abs (gainOf ([&] (double x) { const double in[2] { 0.0, x }; c.processMulti (in); return c.out (0); }, 48000.0 * 8.0, f, 0.5)); };
        const double got = db (at (2.9) / at (300.0)), want = db (std::abs (1.1e6 / (1.1e6 + cap (2.9, 0.05e-6)) * 1.0e6 / (1.0e6 + cap (2.9, 0.1e-6))));
        close ("dry way at the corner of 2.9 Hz, dB", got, want, 0.3);
    }
    between ("dry way, Mixer 0, 5, 10, 24 points, worst, dB", worstDry, 0.0, 0.5);
    between ("linear stand-ins against the valves themselves, worst, dB", worstWhole, 0.0, 0.1);
}

// The parts one after the other must give the block: small signals at 1 kHz through both
// 12AT7, the 6K6, the springs, 6.5 mV at the pickup for the nominal 28 mA in the drive
// coil, the 7025 and the tone network.
void chain()
{
    const std::string id = "reverb.brown-tank";
    const double fs = 96000.0, hz = 1000.0, dwell = 0.3;
    FirstStage a; SecondStage b; PowerStage c; a.prepare (fs); b.prepare (fs); c.prepare (fs); b.dwell (dwell);
    const double drive = std::abs (gainOf ([&] (double x) { return c.process (b.process (a.process (x))); }, fs, hz, 1.0e-3)); // amperes per volt
    Recovery r; buildLinearRecovery (r, 384000.0); r.circuit.setPot (r.pots.tone, 1.0); r.circuit.setPot (r.pots.mixer, 1.0); r.circuit.reset();
    const double back = std::abs (gainOf ([&] (double x) { const double in[2] { r.wetGain * x, 0.0 }; r.circuit.processMulti (in); return r.circuit.out (0); }, 384000.0, hz, 0.01));
    using namespace mr::reverb;
    const Coil coils[2] { { 0.033, 4100.0 }, { 0.041, 4500.0 } };
    SpringBank springs; springs.prepare (48000.0, 0.045, 2); springs.set (coils, 2); springs.decay (3.4, 1.0, 0.5); springs.settle();
    Signal bank; for (int i = 0; i < 48000 * 4; ++i) { float y[4] {}; springs.process (i == 0 ? 0.01f : 0.0f, y); bank.push_back (100.0 * (y[0] + y[1])); }

    Unit u (id); u.set ("mixer", 10).set ("dwell", 10.0 * dwell).set ("tone", 10).set ("highcut", 20000);
    Pair h = u.impulse (4.0, 0.001);
    std::fill (h.l.begin(), h.l.begin() + 960, 0.0);              // the dry sound
    const double got = powerDb (energy (third (h.l, 48000.0, hz), 48000.0, 0.0, 4.0)), want = powerDb (energy (third (bank, 48000.0, hz), 48000.0, 0.0, 4.0)) + db (drive * 6.5e-3 / 28.0e-3 * back);
    std::printf ("      %.0f mA/V into the tank, %.2f from the pickup to the output\n", 1000.0 * drive, back);
    // The unit hears an eighth of what comes in and makes 2.84 up behind the springs (kIntoTank, kMakesUp): it mostly
    // stands behind an amplifier. Played softly its springs are 9 dB below the parts, at a firm stroke equal to them.
    close (id + ": reverb at 1 kHz against its parts in a row, dB", got - want, db (0.125 * 2.84), 0.5);

    // The two springs: round trips of 66 and 82 ms.
    Signal low = h.l;
    for (double q : { 0.541196, 1.306563 }) { Biquad::make (Biquad::low, 48000.0, 700.0, q).run (low); Biquad::make (Biquad::high, 48000.0, 150.0, q).run (low); }
    const auto alike = [&low] (int lag) { double s = 0.0; for (size_t i = 0; i + (size_t) lag < low.size(); i += 3) s += low[i] * low[i + (size_t) lag]; return s; };
    const double all = alike (0);
    for (double ms : { 66.0, 82.0 })
    {
        int best = (int) (48.0 * (ms - 4.0));
        for (int lag = best; lag <= (int) (48.0 * (ms + 4.0)); ++lag) if (alike (lag) > alike (best)) best = lag;
        close (id + ": round trip, ms", best / 48.0, ms, 2.0); between (id + ": and how clear it is", alike (best) / all, 0.15, 1.0);
    }
}

void block()
{
    const std::string id = "reverb.brown-tank";
    Unit u (id); u.set ("mixer", 10).set ("dwell", 3).set ("tone", 10).set ("highcut", 20000);
    const Pair h = u.impulse (5.0, 0.05);
    Pair w = h; std::fill (w.l.begin(), w.l.begin() + 960, 0.0); std::fill (w.r.begin(), w.r.begin() + 960, 0.0); // the dry sound is gone by then
    for (int b : { 2, 3, 4 }) { share (id + ": decay at " + std::to_string ((int) kBand[b]) + " Hz, s", bandDecay (w, kBand[b]), 3.4, 0.10); share (id + ": display there, s", u.fx().readout (b), bandDecay (w, kBand[b]), 0.10); }
    u.set ("dwell", 10); u.reset();
    const Pair loud = u.run (noise (1.0, 48000.0, 0.4), noise (1.0, 48000.0, 0.4, 3));
    bool finite = true;
    for (size_t i = 0; i < loud.size(); ++i) finite = finite && std::isfinite (loud.l[i]) && std::isfinite (loud.r[i]);
    yes (id + ": loud noise at full Dwell stays finite", finite);
    between (id + ": solver failures", u.fx().readout (7), 0, 0);
    // The harder it is driven, the less the reverb grows: the output valve and the coil give out.
    double last = 0.0, grown[3] {};
    for (int k = 0; k < 4; ++k)
    {
        Unit v (id); v.set ("mixer", 10).set ("dwell", 10); v.reset();
        const Pair p = v.run (sine (0.5, 48000.0, 700.0, 0.008 * std::pow (10.0, 0.5 * k), 0.1));
        const double e = powerDb (energy (p, 0.13, 0.5));
        if (k > 0) grown[k - 1] = e - last;
        last = e;
    }
    between (id + ": reverb of 10 dB more input, soft, dB", grown[0], 5.0, 10.5);
    between (id + ": and hard, dB", grown[2], -1.0, grown[0] - 3.0);
}
} // namespace

int main()
{
    operatingPoints(); valves(); firstStage(); secondStage(); driver(); power(); recovery(); chain(); block();
    return finish();
}
