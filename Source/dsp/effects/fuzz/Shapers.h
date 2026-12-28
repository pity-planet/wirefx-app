#pragma once
// Parts of the behavioural fuzzes. Every hard edge is made without folding: curves are
// averaged over the step between two samples through their integral, and jumps of a
// generated wave are rounded over two samples of the oversampled rate.

#include "../../core/Dsp.h"

namespace mr::fuzz
{
// 0..100 or 0..10 on a panel, with unity at `unity` and 12 dB more at twice that.
inline double panelGain (double value, double unity) noexcept { const double x = std::max (value, 0.0) / unity; return x * x; }
// Geometric interpolation for frequencies and times.
inline double between (double low, double high, double part) noexcept { return low * std::pow (high / low, std::clamp (part, 0.0, 1.0)); }

// Angle of (x, y) in half turns, -1 to 1, good to a hundred-thousandth.
inline double halfTurns (double y, double x) noexcept
{
    const double ax = std::abs (x), ay = std::abs (y), top = std::max (ax, ay);
    if (top < 1.0e-300) return 0.0;
    const double q = std::min (ax, ay) / top, s = q * q;
    double a = q * (0.9998660 + s * (-0.3302995 + s * (0.1801410 + s * (-0.0851330 + s * 0.0208351)))) * (1.0 / dsp::kPi);
    if (ay > ax) a = 0.5 - a;
    if (x < 0.0) a = 1.0 - a;
    return y < 0.0 ? -a : a;
}

// --- curves -------------------------------------------------------------------------
// A curve f with integral F gives (F(x1) - F(x0)) / (x1 - x0), the mean of f on the way
// from one sample to the next.
template <class Curve>
class Averaged
{
public:
    Curve curve;
    void reset (double at = 0.0) noexcept { x_ = at; }
    double operator() (double x) noexcept
    {
        const double step = x - x_, before = x_;
        x_ = x;
        if (std::abs (step) < 1.0e-5) return curve.value (0.5 * (x + before));
        return (curve.integral (x) - curve.integral (before)) / step;
    }
private:
    double x_ = 0.0;
};

// x / sqrt (1 + x^2): slope 1 at zero, 1 at the ends. Its mean has a closed form that
// needs no division by the step.
class SoftLimit
{
public:
    void reset (double at = 0.0) noexcept { x_ = at; r_ = std::sqrt (1.0 + at * at); }
    static double value (double x) noexcept { return x / std::sqrt (1.0 + x * x); }
    double operator() (double x) noexcept
    {
        const double r = std::sqrt (1.0 + x * x), y = (x + x_) / (r + r_);
        x_ = x; r_ = r;
        return y;
    }
private:
    double x_ = 0.0, r_ = 1.0;
};

// Full-wave rectifier with a gain for each half.
struct Rectifier
{
    double up = 1.0, down = 1.0;
    double value (double x) const noexcept    { return x >= 0.0 ? up * x : -down * x; }
    double integral (double x) const noexcept { return 0.5 * (x >= 0.0 ? up * x * x : -down * x * x); }
};

// Dead zone, then a limiter that is anything between soft and a straight line with
// corners. The hard one has a second one on top that is full at a twentieth of the
// level and keeps a decaying note buzzing. `gap` is half the width of the dead zone.
struct GapLimit
{
    double gap = 0.0, hard = 0.0;
    static constexpr double kSteep = 1.8; // of the hard half, so that it is the dirtier one at any level
    static constexpr double kBuzz = 0.2, kKnee = 0.05;
    double value (double x) const noexcept
    {
        const double a = std::max (std::abs (x) - gap, 0.0);
        const double y = (1.0 - hard) * a / std::sqrt (1.0 + a * a) + hard * std::min (kSteep * a, 1.0) + hard * kBuzz * a / std::sqrt (kKnee * kKnee + a * a);
        return x < 0.0 ? -y : y;
    }
    double integral (double x) const noexcept
    {
        const double a = std::max (std::abs (x) - gap, 0.0), s = kSteep * a;
        return (1.0 - hard) * (std::sqrt (1.0 + a * a) - 1.0) + hard * (s < 1.0 ? 0.5 * s * a : a - 0.5 / kSteep) + hard * kBuzz * (std::sqrt (kKnee * kKnee + a * a) - kKnee);
    }
};

// A starved single transistor: gives way softly upwards and hits a wall downwards.
struct OneSided
{
    static constexpr double kWall = 0.35;
    double value (double x) const noexcept    { return x >= 0.0 ? x / std::sqrt (1.0 + x * x) : std::max (x, -kWall); }
    double integral (double x) const noexcept { return x >= 0.0 ? std::sqrt (1.0 + x * x) - 1.0 : (x > -kWall ? 0.5 * x * x : kWall * (-x - 0.5 * kWall)); }
};

// --- generated waves -------------------------------------------------------------------
// Rounds a jump that happened between two samples. Delays the wave by one sample.
class JumpRounder
{
public:
    void reset (double at = 0.0) noexcept { held_ = at; }
    // `height` is new minus old, `since` the part of a sample that has passed since then.
    double operator() (double wave, double height = 0.0, double since = 0.0) noexcept
    {
        const double out = held_ + 0.5 * height * since * since;
        held_ = wave - 0.5 * height * (1.0 - since) * (1.0 - since);
        return out;
    }
private:
    double held_ = 0.0;
};

// Finds the period of a string: a low-pass that follows the pitch, then a comparator that
// wants most of the last peak on both sides, so that overtones do not count.
class PeriodFinder
{
public:
    void prepare (double rate) noexcept { rate_ = rate; fall_ = std::exp (-1.0 / (0.030 * rate)); reset(); }
    void reset() noexcept
    {
        filter_.reset(); tune (300.0);
        last_ = top_ = bottom_ = 0.0; high_ = false; count_ = 0.0; period_ = 0.0; smooth_ = rate_ / 150.0; seen_ = 0;
    }

    // True on the sample after the signal has risen through its threshold; since() is the
    // part of a sample since then, period() the length of the last cycle in samples.
    bool process (double x) noexcept
    {
        const double y = filter_.process (x).low, before = last_;
        last_ = y;
        top_ = std::max (y, top_ * fall_); bottom_ = std::min (y, bottom_ * fall_);
        count_ += 1.0;
        if (high_) { if (y < 0.45 * bottom_ && bottom_ < -kFloor) high_ = false; return false; }
        const double threshold = 0.45 * top_;
        if (! (y > threshold && top_ > kFloor)) return false;
        high_ = true;
        since_ = std::clamp (y - before > 1.0e-12 ? (y - threshold) / (y - before) : 0.0, 0.0, 1.0);
        period_ = count_ - since_;
        count_ = since_;
        // The filter needs a pitch between a low bass string and the top of a guitar.
        if (period_ > rate_ / 2500.0 && period_ < rate_ / 25.0)
        {
            smooth_ += (++seen_ < 4 ? 0.6 : 0.25) * (period_ - smooth_);
            tune (1.4 * rate_ / smooth_);
        }
        else seen_ = 0;
        return true;
    }
    double since() const noexcept  { return since_; }
    double period() const noexcept { return period_; }

private:
    static constexpr double kFloor = 1.0e-5;
    void tune (double hz) noexcept { filter_.set (rate_, std::clamp (hz, 60.0, 2500.0), 0.6); }

    double rate_ = 48000.0, fall_ = 1.0, last_ = 0.0, top_ = 0.0, bottom_ = 0.0, count_ = 0.0, period_ = 0.0, since_ = 0.0, smooth_ = 320.0;
    int seen_ = 0;
    bool high_ = false;
    dsp::Svf filter_;
};

// Two copies of the signal a quarter of a cycle apart, within half a degree from 25 Hz
// to 16 kHz: two chains of first-order all-passes.
class QuarterCycle
{
public:
    void prepare (double rate) noexcept
    {
        static constexpr double poles[2][5] { { 10.068, 87.912, 429.682, 2036.824, 10854.885 }, { 36.850, 196.384, 930.921, 4549.979, 39731.313 } };
        for (size_t c = 0; c < 2; ++c) for (size_t n = 0; n < 5; ++n) chain_[c][n].set (rate, poles[c][n]);
    }
    void reset() noexcept { for (auto& c : chain_) for (auto& a : c) a.reset(); }
    void process (double x, double& first, double& second) noexcept
    {
        first = second = x;
        for (auto& a : chain_[0]) first = a.allpass (first);
        for (auto& a : chain_[1]) second = a.allpass (second);
    }
private:
    std::array<std::array<dsp::OnePole, 5>, 2> chain_;
};

// --- filters around the shapers --------------------------------------------------------
// Turns around 800 Hz, where it is always flat: what the highs gain the lows lose.
class Tilt
{
public:
    void prepare (double rate) noexcept { rate_ = rate; set (0.0); }
    void reset() noexcept               { split_.reset(); }
    void set (double db) noexcept       { up_ = dsp::dbToGain (db); down_ = 1.0 / up_; split_.set (rate_, 800.0 * up_); }
    double process (double x) noexcept  { const double low = split_.low (x); return down_ * low + up_ * (x - low); }
private:
    dsp::OnePole split_;
    double rate_ = 48000.0, up_ = 1.0, down_ = 1.0;
};
} // namespace mr::fuzz
