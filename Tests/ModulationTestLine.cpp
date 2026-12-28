// The bucket-brigade line, the compander, the diode solver and the oscillator
// waves on their own, against answers that do not come from their code.
#include "ModulationTestTools.h"

#include "../Source/dsp/effects/modulation/Bucket.h"
#include "../Source/dsp/effects/modulation/Modulation.h"

#include <array>
#include <tuple>

using namespace modulationtest;
using mr::modulation::Bucket;

namespace
{
constexpr double kRate = 96000.0;

Complex transfer (Bucket& b, double hz, double clock, double amp = 0.01)
{
    const int skip = 9600, n = 19200;
    b.reset();
    Complex sum = 0.0; double weight = 0.0;
    for (int i = 0; i < skip + n; ++i)
    {
        const double y = b.process (amp * std::sin (2.0 * kPi * hz * i / kRate), clock, 0.0);
        if (i < skip) continue;
        const double w = 1.0 - std::cos (2.0 * kPi * (i - skip + 0.5) / n);
        sum += w * y * std::polar (1.0, -2.0 * kPi * hz * i / kRate); weight += w;
    }
    return sum * 2.0 / weight * Complex (0.0, 1.0) / amp;
}

void delayAndHold()
{
    Bucket b;
    b.prepare ({ 1024, 1.0e3, 0.0 }, kRate, 1);
    for (double clock : { 34.8e3, 66.0e3, 110.0e3, 715.0e3, 1.3e6 })
    {
        // Two tones close together: their phases give the delay without ambiguity. The
        // held staircase adds half a clock period.
        const Complex a = transfer (b, 1000.0, clock), c = transfer (b, 1030.0, clock);
        const double seconds = -std::arg (c / a) / (2.0 * kPi * 30.0), want = 512.0 / clock + 0.5 / clock;
        between (text ("line: delay at a clock of %.1f kHz, us from 512 periods", clock / 1000.0), 1.0e6 * (seconds - want), -1.0, 1.0);
    }
    for (double hz : { 2000.0, 6000.0, 10000.0 })
    {
        const double x = kPi * hz / 34.8e3;
        near (text ("line: staircase loss at %.0f Hz with a 34.8 kHz clock, dB", hz), db (std::abs (transfer (b, hz, 34.8e3))), db (std::sin (x) / x), 0.35);
    }
    b.prepare ({ 512, 1.0e3, 0.0 }, kRate, 1);
    const double half = -std::arg (transfer (b, 1030.0, 100.0e3) / transfer (b, 1000.0, 100.0e3)) / (2.0 * kPi * 30.0);
    within ("line: 512 stages delay by 256 / clock, ms", 1000.0 * half - 0.005, 2.56, 0.1);
}

// A tone above half the clock comes out as its mirror image, as large as the
// staircase lets it through.
void folding()
{
    Bucket b;
    b.prepare ({ 1024, 1.0e3, 0.0 }, kRate, 1);
    const int n = 48000;
    Signal y ((size_t) n);
    for (int i = 0; i < n; ++i) y[(size_t) i] = (float) b.process (0.1 * std::sin (2.0 * kPi * 20000.0 * i / kRate), 30000.0, 0.0);
    const double x = kPi * 10.0 / 30.0;
    near ("line: 20 kHz sampled at 30 kHz folds to 10 kHz, dB", db (std::abs (tone (y, 9600, 38400, kRate, 10000.0)) / 0.1), db (std::sin (x) / x), 1.0);
}

// With a moving clock a sample leaves when 512 periods have passed since it came in.
// The reference integrates the clock in small steps.
void movingClock()
{
    Bucket b;
    b.prepare ({ 1024, 1.0e3, 0.0 }, kRate, 1);
    const auto clock = [] (double t) { return 100.0e3 * (1.0 + 0.4 * std::sin (2.0 * kPi * 3.0 * t)); };
    const auto turns = [] (double t) { return 100.0e3 * (t + 0.4 * (1.0 - std::cos (2.0 * kPi * 3.0 * t)) / (2.0 * kPi * 3.0)); };
    const int n = 96000;
    double worst = 0.0, instant = 0.0;
    // The staircase has images of the tone around the clock; only what can be heard counts.
    std::array<mr::dsp::Biquad, 4> ear; for (auto& e : ear) e.lowpass (kRate, 12000.0, 0.7);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / kRate, y = b.process (std::sin (2.0 * kPi * 440.0 * t), clock (t - 0.5 / kRate), 0.0);
        double lo = t - 0.05, hi = t;                                 // entry time of what leaves now
        for (int k = 0; k < 40; ++k) { const double m = 0.5 * (lo + hi); (turns (t) - turns (m) > 512.5 ? lo : hi) = m; }
        double e = y - std::sin (2.0 * kPi * 440.0 * lo);
        for (auto& stage : ear) e = stage.process (e);
        if (i < 9600) continue;
        worst = std::max (worst, std::abs (e));
        instant = std::max (instant, std::abs (y - std::sin (2.0 * kPi * 440.0 * (t - 512.5 / clock (t)))));
    }
    between ("line: error under a clock moving by 40 %, dB", db (worst), -200.0, -60.0);
    between ("line: the simpler law, delay = 512 / present clock, would be off by, dB", db (instant), -20.0, 10.0);
}

void distortionAndNoise()
{
    Bucket b;
    b.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.25e-3 }, kRate, 5);
    // Second-source data sheets of the 15 V type: 0.5 % typical at 0.78 V rms, 2.5 % at 1.5 V.
    for (auto [volts, lo, hi] : { std::tuple (0.78, 0.3, 0.7), std::tuple (1.5, 1.2, 2.5) })
    {
        Signal y (48000);
        b.reset();
        for (size_t i = 0; i < y.size(); ++i) y[i] = (float) b.process (volts * std::sqrt (2.0) * std::sin (2.0 * kPi * 1000.0 * (double) i / kRate), 100.0e3, 0.0);
        double sum = 0.0; for (int h = 2; h < 8; ++h) sum += std::norm (tone (y, 9600, 38400, kRate, 1000.0 * h));
        between (text ("line: distortion at %.2f V rms, percent", volts), 100.0 * std::sqrt (sum) / std::abs (tone (y, 9600, 38400, kRate, 1000.0)), lo, hi);
    }
    double level[2];
    int k = 0;
    for (double clock : { 100.0e3, 25.0e3 })
    {
        b.reset();
        mr::dsp::Biquad f[2]; f[0].lowpass (kRate, 20000.0, 0.54); f[1].lowpass (kRate, 20000.0, 1.31);
        double sum = 0.0;
        for (int i = 0; i < 96000; ++i) { const double y = f[1].process (f[0].process (b.process (0.0, clock))); if (i > 960) sum += y * y / 95039.0; }
        level[k++] = std::sqrt (sum);
    }
    within ("line: noise in 20 kHz at 100 kHz, mV rms", 1000.0 * level[0], 0.25, 8.0);
    near ("line: noise rises as the clock falls to a quarter, dB", db (level[1] / level[0]), 6.02, 0.3);
}

void compander()
{
    mr::modulation::Compressor c; mr::modulation::Expander e;
    const auto run = [&] (double volts, double& squeezed)
    {
        c.prepare (kRate, 0.47e-6); e.prepare (kRate, 0.47e-6);
        Signal a (96000), b (96000);
        for (size_t i = 0; i < a.size(); ++i) { const double y = c.process (volts * std::sqrt (2.0) * std::sin (2.0 * kPi * 1000.0 * (double) i / kRate), 100.0); a[i] = (float) y; b[i] = (float) e.process (y); }
        squeezed = std::abs (tone (a, 48000, 48000, kRate, 1000.0)) / std::sqrt (2.0);
        return std::abs (tone (b, 48000, 48000, kRate, 1000.0)) / std::sqrt (2.0);
    };
    double at0, at20, dummy;
    run (0.7746, at0); run (0.07746, at20);
    near ("compander: unity level of the compressor, 0.775 V rms", at0, 0.7746, 0.02);
    near ("compander: 20 dB less in, this much less out", db (at0 / at20), 10.0, 0.2);
    double worst = 0.0;
    for (double d = -60.0; d <= 0.0; d += 10.0) worst = std::max (worst, std::abs (db (run (kFull / std::sqrt (2.0) * fromDb (d), dummy)) - db (kFull / std::sqrt (2.0)) - d));
    between ("compander: there and back from -60 to 0 dBFS, error in dB", worst, 0.0, 0.5);
}

// Resistor into a pair of diodes: the current has to be the same in both.
void diodes()
{
    mr::modulation::Net n;
    n.input ("in"); n.R ("in", "a", 1.0e3); n.diodes ("a", "0", 2.52e-9, 0.0453); n.output ("a");
    yes ("diodes: the network is regular", n.prepare (kRate));
    double worst = 0.0;
    for (double v : { -30.0, -3.0, -0.5, -0.01, 0.002, 0.3, 0.6, 1.0, 9.0, 200.0 })
    {
        const double d = n.process (v), through = (v - d) / 1.0e3, wanted = 2.52e-9 * (std::exp (d / 0.0453) - std::exp (-d / 0.0453));
        worst = std::max (worst, std::abs (through - wanted) / std::max (std::abs (through), 1.0e-9));
    }
    between ("diodes: mismatch of the two currents, share", worst, 0.0, 1.0e-3);
}

// The wave of a relaxation oscillator against a simulated capacitor and comparator.
void relaxation()
{
    constexpr double ohms = 100.0e3, farads = 15.0e-6, b = 150.0 / 620.0, dt = 1.0e-5;
    const double hz = mr::modulation::relaxationHz (ohms, farads, b);
    double v = -b, out = 1.0, worst = 0.0, last = 0.0; int flips = 0; double first = 0.0;
    for (int i = 0; i < 400000; ++i)
    {
        const double t = i * dt, p = t * hz;
        worst = std::max (worst, std::abs (v / b - mr::modulation::relaxation (p - std::floor (p), b)));
        v += dt * (out - v) / (ohms * farads);
        if (out * v > b) { out = -out; if (flips++ == 0) first = t; last = t; }
    }
    within ("relaxation oscillator: frequency against a simulated one, Hz", hz, 0.5 * (flips - 1) / (last - first), 0.1);
    between ("relaxation oscillator: largest difference of the waves", worst, 0.0, 0.02);
}

// Host rates from 44.1 to 192 kHz have to give the same sound of a flanger at rest.
void sampleRates()
{
    double worst = 0.0;
    std::vector<double> reference;
    for (double fs : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        Unit u ("glass-flanger", fs);
        u.set ("matrix", 1).set ("range", 5);
        std::vector<double> g;
        for (double f : { 210.0, 730.0, 1500.0, 3300.0 }) g.push_back (db (std::abs (response (u, f, 0.01, 1.0))));
        if (fs == 48000.0) reference = g;
        for (size_t i = 0; i < g.size(); ++i) worst = std::max (worst, std::abs (g[i] - reference[i]));
    }
    between ("frame: a standing comb at five sample rates, largest difference in dB", worst, 0.0, 0.5);
}
} // namespace

int main()
{
    delayAndHold();
    folding();
    movingClock();
    distortionAndNoise();
    compander();
    diodes();
    relaxation();
    sampleRates();
    return finish();
}
