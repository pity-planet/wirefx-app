#pragma once
// For the tests of the blocks that are solved from component values: small-signal
// gains of single netlists, and the point where a loop starts by itself.
#include "DelayTestTools.h"
#include "../Source/dsp/effects/delay/Net.h"

namespace delaytest
{
namespace d = mr::delay;
constexpr double fs = 48000.0;

// Gain of one netlist at one frequency, small signal.
// `rate`: what the netlist was prepared with.
inline double netGain (d::Net& n, double hz, double amp = 1.0e-3, int in = 0, int inputs = 1, int out = 0, double rate = fs)
{
    n.reset();
    const int count = (int) (0.6 * rate);
    Signal y ((size_t) count);
    std::vector<double> x ((size_t) inputs, 0.0);
    for (int i = 0; i < count; ++i) { x[(size_t) in] = amp * std::sin (2 * kPi * hz * i / rate); n.process (x.data()); y[(size_t) i] = (float) n.out (out); }
    return level (y, count / 2, count / 2, rate, hz) - db (amp);
}
template <typename Fn> double cornerOf (Fn&& gain, double from, double below, double top)
{
    double f = from;
    while (f < top && gain (f) > below) f *= 1.04;
    double a = f / 1.04, b = f;
    for (int i = 0; i < 12; ++i) { const double m = std::sqrt (a * b); (gain (m) > below ? a : b) = m; }
    return std::sqrt (a * b);
}

// Does the loop keep itself going? Growth of its level per second after a click, dB.
inline double growth (Unit& u, double& hz, double from, double floor)
{
    u.settle();
    u.run (pulse ((int) (0.5 * fs), 0.02));
    const auto y = u.quiet ((int) (4 * fs)).l;
    const int n = (int) fs;
    if (rms (y, 3 * n, n) < 10 * floor) return -100; // what is left is the machine's own noise
    double best = -300;
    for (double f = from; f < 5000; f *= 1.01) { const double g = level (y, 3 * n, n, fs, f); if (g > best) { best = g; hz = f; } }
    return db (rms (y, 3 * n, n) / rms (y, 2 * n, n));
}
inline double onset (Unit& u, const char* knob, double& hz, double from)
{
    u.set (knob, 0).settle();
    const double floor = rms (u.quiet ((int) fs).l, 0, (int) fs);
    double a = 2, b = 10;
    for (int i = 0; i < 9; ++i) { const double m = 0.5 * (a + b); u.set (knob, m); (growth (u, hz, from, floor) > 0 ? b : a) = m; }
    u.set (knob, b); growth (u, hz, from, floor);
    return b;
}
// A-weighted rms of a stretch of noise, summed over a grid of narrow bins.
inline double weighted (const Signal& s, int from, double rate)
{
    const int n = (int) rate;
    double power = 0;
    for (double f = 50; f < std::min (20000.0, 0.45 * rate); f += 37.3)
    {
        const double f2 = f * f, a = 1.2589 * 12194.0 * 12194 * f2 * f2 / ((f2 + 20.6 * 20.6) * std::sqrt ((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194));
        power += std::norm (tone (s, from, n, rate, f)) * 0.5 * a * a * 37.3 / 1.5; // bins of a Hann window over 1 s are 1.5 Hz wide
    }
    return std::sqrt (power);
}
} // namespace delaytest
