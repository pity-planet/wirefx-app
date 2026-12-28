#pragma once
// Bucket-brigade delay line and the compander that often surrounds one.

#include "../../core/Dsp.h"

namespace mr::modulation
{
// Two clock phases move the charge one stage each, so a sample taken on one clock
// tick leaves stages / 2 ticks later. The line below really is sampled by that
// clock: what the anti-alias filter lets through above half the clock folds back,
// the output is a staircase with its sin (x) / x loss, and a clock that moves
// bends the pitch by the ratio of its speeds at the two ends of the line.
class Bucket
{
public:
    struct Type
    {
        int stages;        // at most 1024
        double ceiling;    // volts the charge packets approach when overdriven
        double noise;      // volts rms in 20 kHz at a clock of 100 kHz
        double gain = 1.0; // of the line and its output resistors
    };

    // Data sheets of the 15 V types give 0.5 % distortion at 0.78 V rms and 2.5 % at
    // 1.5 V rms, which a tanh with this ceiling meets, and 0.2 to 0.3 mV of noise.
    // For other supplies the ceiling is taken as proportional.
    static double ceilingAt (double supply) noexcept { return 4.5 * supply / 15.0; }

    void prepare (const Type& t, double rate, uint32_t seed) noexcept
    {
        type_ = t; rate_ = rate; seed_ = seed;
        half_ = t.stages / 2;
        noiseGain_ = t.noise * std::sqrt (3.0 * rate / 40000.0); // uniform numbers have an rms of 1 / sqrt (3)
        reset();
    }

    void reset() noexcept
    {
        line_.fill (0.0);
        in_.fill (0.0);
        tick_ = 0; at_ = read_ = last_ = 0.0;
        before_ = now_ = {};
        noise_ = dsp::Noise (seed_);
    }

    // One sample in, one out; `clock` in hertz is the rate of one phase.
    double process (double x, double clock, double noiseShare = 1.0) noexcept { const double y = read (clock, noiseShare); write (x); return y; }

    // The same in two steps, for circuits that feed the output back into the input:
    // what leaves the line now went in long ago.
    double read (double clock, double noiseShare = 1.0) noexcept
    {
        before_ = now_;
        now_ = { at_, clock / rate_, 0 };
        const double end = at_ + now_.step;
        now_.ticks = (int) end;
        at_ = end - now_.ticks;

        // Mean of the staircase over one sample, half before and half after this moment.
        const double from = read_ - now_.ticks, to = at_ + 0.5 * now_.step;
        read_ = std::max (from, to);
        if (to - from > 1.0e-9)
        {
            const uint32_t base = tick_ + (uint32_t) (before_.ticks + now_.ticks - half_);
            int k = (int) std::floor (from);
            const int stop = (int) std::floor (to);
            double sum = 0.0, p = from;
            for (; k < stop; ++k) { sum += line_[(base + (uint32_t) k) & kMask] * (k + 1 - p); p = k + 1; }
            last_ = (sum + line_[(base + (uint32_t) stop) & kMask] * (to - p)) / (to - from);
        }
        return type_.gain * (last_ + noise_.next() * noiseGain_ * noiseShare * std::sqrt (100000.0 / std::max (clock, 1000.0)));
    }

    void write (double x) noexcept
    {
        // The signal between two samples as a cubic. It needs the sample after them, so
        // the clock ticks of the previous sample are served now.
        in_[0] = in_[1]; in_[1] = in_[2]; in_[2] = in_[3]; in_[3] = x;
        const double a = in_[0], b = in_[1], c = in_[2], d = in_[3];
        const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * d, c3 = 0.5 * (d - a) + 1.5 * (b - c);
        for (int k = 1; k <= before_.ticks; ++k)
        {
            const double t = (k - before_.start) / before_.step;
            line_[(tick_ + (uint32_t) k) & kMask] = limit (((c3 * t + c2) * t + c1) * t + b);
        }
        tick_ += (uint32_t) before_.ticks;
    }

private:
    static constexpr uint32_t kMask = 1023;
    double limit (double v) const noexcept
    {
        const double u = v / type_.ceiling, s = u * u;
        if (s >= 9.0) return u > 0.0 ? type_.ceiling : -type_.ceiling;
        return v * (27.0 + s) / (27.0 + 9.0 * s);
    }

    std::array<double, kMask + 1> line_ {};
    std::array<double, 4> in_ {};
    Type type_ { 1024, 4.5, 0.0 };
    struct Interval { double start = 0.0, step = 1.0; int ticks = 0; } before_, now_; // clock phase and ticks of two samples
    double rate_ = 96000.0, at_ = 0.0, read_ = 0.0, last_ = 0.0, noiseGain_ = 0.0;
    uint32_t tick_ = 0, seed_ = 1;
    int half_ = 512;
    dsp::Noise noise_;
};

// Compander of the 570 type: a gain cell steered by the mean of a rectified signal,
// smoothed by 10 kilohms and one capacitor. Both halves leave a sine of 0.775 V rms alone.
class Rectifier
{
public:
    void prepare (double rate, double farads) noexcept { k_ = 1.0 - std::exp (-1.0 / (10.0e3 * farads * rate)); }
    void reset() noexcept { mean_ = 0.0; }
    double feed (double x) noexcept { return mean_ += k_ * (std::abs (x) - mean_); }
    double mean() const noexcept { return std::max (mean_, 1.0e-4); }
    static constexpr double kUnity = 0.7746 * 0.9003; // mean of a rectified sine of 0.775 V rms
private:
    double k_ = 1.0, mean_ = 0.0;
};
class Compressor // the cell sits in the feedback: half the decibels come out
{
public:
    void prepare (double rate, double farads) noexcept { r_.prepare (rate, farads); reset(); }
    void reset() noexcept { r_.reset(); }
    double process (double x, double clamp) noexcept
    {
        const double y = std::clamp (x * Rectifier::kUnity / r_.mean(), -clamp, clamp);
        r_.feed (y);
        return y;
    }
private:
    Rectifier r_;
};
class Expander
{
public:
    void prepare (double rate, double farads) noexcept { r_.prepare (rate, farads); reset(); }
    void reset() noexcept { r_.reset(); }
    double process (double x) noexcept { r_.feed (x); return x * r_.mean() / Rectifier::kUnity; }
private:
    Rectifier r_;
};
} // namespace mr::modulation
