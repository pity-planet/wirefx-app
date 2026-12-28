#pragma once
// For blocks that read one line at many places: where a tap sits between the
// speakers, how loud several are together, and a diffuser that keeps the beat.

#include "Lines.h"

namespace mr::delay
{
// Several taps together are as loud as one at full level, or 1 dB less, because their
// low notes add up.
inline double evenPower (double sumOfSquares) noexcept { return sumOfSquares > 0.794 ? 0.891 / std::sqrt (sumOfSquares) : 1.0; }

// Level and place of a tap. What both channels share moves between the speakers at
// constant power, 0 dB in the middle; what differs narrows towards the sides.
class Seat
{
public:
    void prepare (double fs) noexcept { for (auto* g : { &left_, &right_, &apart_ }) g->prepare (fs, 10.0); }
    void set (double level, double pan, bool now) noexcept // pan -1..1
    {
        const double a = (pan + 1.0) * kPi / 4.0, root = std::sqrt (2.0);
        left_.to (pan == 0.0 ? level : level * root * std::cos (a), now);
        right_.to (pan == 0.0 ? level : level * root * std::sin (a), now);
        apart_.to (level * (1.0 - std::abs (pan)), now);
        heard_ = level != 0.0;
    }
    bool silent() const noexcept { return ! heard_ && ! left_.moving() && ! right_.moving() && ! apart_.moving(); }
    void next() noexcept { left_.next(); right_.next(); apart_.next(); }
    void add (double l, double r, double& outL, double& outR) const noexcept
    {
        const double m = 0.5 * (l + r), s = 0.5 * (l - r);
        outL += left_.value() * m + apart_.value() * s;
        outR += right_.value() * m - apart_.value() * s;
    }

private:
    Glide left_, right_, apart_;
    bool heard_ = false;
};

// All-pass of a whole number of samples. At gain 0 it is nothing but its delay, so a
// tap read that much earlier keeps its place in time while the sound is spread around it.
class Spreader
{
public:
    void prepare (int samples) { line_.prepare (samples + 64.0); samples_ = samples; }
    void clear() noexcept { line_.clear(); }
    double process (double x, double gain) noexcept
    {
        const double d = line_.at (samples_ - 1), v = x - gain * d;
        line_.write (v);
        return d + gain * v;
    }

private:
    Line line_;
    int samples_ = 17;
};
} // namespace mr::delay
