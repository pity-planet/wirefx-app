#pragma once
// Curves, band splits and level detectors that the behavioural types share.

#include "../../core/Dsp.h"

#include <cmath>

namespace mr::drive
{
// --- curves: slope 1 at rest, never outside -1..1 -----------------------------------------
namespace shapes
{
// Straight until 1 - bend, a parabola up to 1 + bend, then flat. Bend 0..1: 0 is a corner.
inline double hard (double x, double bend) noexcept
{
    const double a = std::abs (x), over = a - (1.0 - bend);
    if (over <= 0.0) return x;
    return std::copysign (over >= 2.0 * bend ? 1.0 : a - over * over / (4.0 * bend), x);
}
// One formula from very round (n = 1) over a diode's knee (2 to 3) to a corner (10 and more).
inline double rounded (double x, double n) noexcept { return x / std::pow (1.0 + std::pow (std::abs (x), n), 1.0 / n); }
// Another ceiling for each half of the wave.
template <typename Fn>
double lopsided (double x, double above, double below, Fn&& fn) noexcept { return x >= 0.0 ? above * fn (x / above) : below * fn (x / below); }
} // namespace shapes

// A gain that is told where to go every `steps` samples and walks there in a straight line.
class Ramp
{
public:
    void to (double target, int steps, bool now) noexcept
    {
        if (now) { value_ = target; step_ = 0.0; } else step_ = (target - value_) / steps;
    }
    double next() noexcept        { return value_ += step_; }
    double value() const noexcept { return value_; }
private:
    double value_ = 0.0, step_ = 0.0;
};

// Fourth-order Linkwitz-Riley split in two. The parts add up to an all-pass, which costs
// nothing extra here: both halves fall out of one filter and the all-pass itself.
class Split
{
public:
    struct Out { double low, high; };
    void reset() noexcept { first_.reset(); second_.reset(); }
    void set (double fs, double hz) noexcept { first_.set (fs, hz, 0.70710678118654752); second_.set (fs, hz, 0.70710678118654752); }
    Out process (double x) noexcept
    {
        const auto a = first_.process (x);
        const double low = second_.process (a.low).low;
        return { low, a.low - 1.4142135623730951 * a.band + a.high - low };
    }
private:
    dsp::Svf first_, second_;
};
// The all-pass such a split leaves behind, for the branch that did not go through it.
class SplitPhase
{
public:
    void reset() noexcept { filter_.reset(); }
    void set (double fs, double hz) noexcept { filter_.set (fs, hz, 0.70710678118654752); }
    double process (double x) noexcept { const auto a = filter_.process (x); return a.low - 1.4142135623730951 * a.band + a.high; }
private:
    dsp::Svf filter_;
};

// Four bands that add up to an all-pass.
class FourBands
{
public:
    void set (double fs, double a, double b, double c) noexcept
    {
        middle_.set (fs, b); low_.set (fs, a); high_.set (fs, c); lowPhase_.set (fs, c); highPhase_.set (fs, a);
    }
    void reset() noexcept { middle_.reset(); low_.reset(); high_.reset(); lowPhase_.reset(); highPhase_.reset(); }
    void process (double x, double* band) noexcept
    {
        const auto half = middle_.process (x);
        const auto l = low_.process (lowPhase_.process (half.low)), h = high_.process (highPhase_.process (half.high));
        band[0] = l.low; band[1] = l.high; band[2] = h.low; band[3] = h.high;
    }
private:
    Split middle_, low_, high_;
    SplitPhase lowPhase_, highPhase_;
};

// Level of a low signal without the ripple of a rectifier: the signal and the same a quarter
// of a period later, from two chains of all-passes, squared and added. Good within 0.7 degrees
// from 25 Hz to 1 kHz; a compressor on this does not bend the wave of a bass note.
class Quadrature
{
public:
    void reset() noexcept { for (auto& s : chain_) for (auto& a : s) a.reset(); }
    void prepare (double fs) noexcept
    {
        constexpr double hz[2][3] { { 10.893, 102.353, 610.273 }, { 40.965, 244.253, 2295.008 } }; // worked out for this
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) chain_[c][i].set (fs, hz[c][i]);
    }
    // The amplitude; a sine of 1 gives 1.
    double process (double x) noexcept
    {
        double a = x, b = x;
        for (auto& s : chain_[0]) a = s.allpass (a);
        for (auto& s : chain_[1]) b = s.allpass (b);
        return std::sqrt (a * a + b * b);
    }
private:
    dsp::OnePole chain_[2][3];
};

// Gain of a compressor in dB for a level in dB, with a knee of `knee` dB.
inline double compressed (double level, double threshold, double ratio, double knee) noexcept
{
    const double over = level - threshold, slope = 1.0 / ratio - 1.0;
    if (over <= -0.5 * knee) return 0.0;
    if (over >= 0.5 * knee) return slope * over;
    const double t = over + 0.5 * knee;
    return slope * t * t / (2.0 * knee);
}
} // namespace mr::drive
