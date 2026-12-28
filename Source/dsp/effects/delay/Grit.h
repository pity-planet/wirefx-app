#pragma once
// Early converters and the end of their input range.

#include "Lines.h"

namespace mr::delay
{
// Untouched up to the knee, rounded above it, never more than knee and span together. What is
// taken away is anti-aliased by the mean over the step between two samples, so the
// linear part passes without delay.
class Ceiling
{
public:
    void set (double knee, double span) noexcept { knee_ = knee; span_ = span; }
    void clear() noexcept { last_ = 0.0; }
    double process (double x) noexcept
    {
        const double a = last_;
        last_ = x;
        if (std::abs (x) <= knee_ && std::abs (a) <= knee_) return x;
        const double d = x - a, y = x - (std::abs (d) > 1.0e-5 * knee_ ? (area (x) - area (a)) / d : excess (0.5 * (x + a)));
        return std::clamp (y, -knee_ - span_, knee_ + span_); // the mean misses a sound that turns every sample
    }

private:
    double excess (double x) const noexcept
    {
        const double u = std::abs (x) - knee_;
        return u <= 0.0 ? 0.0 : std::copysign (u - span_ * std::tanh (u / span_), x);
    }
    double area (double x) const noexcept
    {
        const double u = std::abs (x) - knee_;
        if (u <= 0.0) return 0.0;
        const double z = u / span_;
        return 0.5 * u * u - span_ * span_ * (z - std::log (2.0) + std::log1p (std::exp (-2.0 * z)));
    }
    double knee_ = 1.0, span_ = 1.0, last_ = 0.0;
};

// Sample and hold at a rate of its own with nothing in front of it, and rounding to a
// word length. The instants lie wherever they fall between two samples of the host; the
// held steps are averaged under a triangle two samples wide, which keeps images above
// the host's band from folding a second time. Full scale is 1.
class Converter
{
public:
    void prepare (double fs) noexcept { fs_ = fs; clear(); }
    void clear() noexcept { phase_ = held_ = pending_ = x1_ = x2_ = x3_ = 0.0; }
    // `hold` false: every sample of the host passes. 24 bits and more are not rounded.
    void set (double bits, double rate, bool hold) noexcept
    {
        step_ = rate / fs_; hold_ = hold;
        rounds_ = bits < 23.999;
        unit_ = std::exp2 (1.0 - bits); inverse_ = 1.0 / unit_;
    }
    // Rounding keeps a trail alive for ever at the height of one step. When nothing is
    // played any more, every pass cuts off instead, and the trail comes to its end.
    void fade (bool on) noexcept { fades_ = on; }
    // Samples from a sound to the middle of the step that holds it.
    double lag() const noexcept { return hold_ ? 2.0 + 0.5 / step_ : 2.0; }
    double process (double x0) noexcept
    {
        double out;
        if (! hold_) { out = word (x2_); held_ = out; phase_ = pending_ = 0.0; }
        else
        {
            const double c1 = 0.5 * (x1_ - x3_), c2 = x3_ - 2.5 * x2_ + 2.0 * x1_ - 0.5 * x0, c3 = 0.5 * (x0 - x3_) + 1.5 * (x2_ - x1_);
            double from = 0.0, now = pending_, later = 0.0;
            const auto keep = [&] (double to) noexcept
            {
                const double late = 0.5 * (to * to - from * from);
                later += held_ * late; now += held_ * (to - from - late);
                from = to;
            };
            double next = (1.0 - phase_) / step_;
            while (next <= 1.0)
            {
                keep (next);
                held_ = word (((c3 * next + c2) * next + c1) * next + x2_);
                next += 1.0 / step_;
            }
            phase_ = 1.0 - (next - 1.0) * step_;
            keep (1.0);
            pending_ = later;
            out = now;
        }
        x3_ = x2_; x2_ = x1_; x1_ = x0;
        return out;
    }

private:
    double word (double v) const noexcept { return rounds_ ? unit_ * (fades_ ? std::trunc (v * inverse_) : std::nearbyint (v * inverse_)) : v; }
    double fs_ = 48000.0, step_ = 1.0, unit_ = 1.0e-7, inverse_ = 1.0e7;
    double phase_ = 0.0, held_ = 0.0, pending_ = 0.0, x1_ = 0.0, x2_ = 0.0, x3_ = 0.0;
    bool hold_ = false, rounds_ = false, fades_ = false;
};

// Both together behind an input level. Headroom 0 dB: untouched up to full scale. Less
// headroom drives the converter harder, more leaves it fewer steps for the same sound.
class GritStage
{
public:
    void prepare (double fs) noexcept { converter_.prepare (fs); gain_.prepare (fs, 15.0); ceiling_.set (1.0, 1.0); }
    void clear() noexcept { converter_.clear(); ceiling_.clear(); rest_ = 0; }
    void set (double headroomDb, double bits, double rate, bool hold, bool now) noexcept
    {
        gain_.to (headroomDb == 0.0 ? 1.0 : dsp::dbToGain (-headroomDb), now);
        converter_.set (bits, rate, hold);
    }
    double lag() const noexcept { return converter_.lag(); }
    // `live`: the part of x that does not come from the loop.
    double process (double x, double live) noexcept
    {
        const double g = gain_.next();
        rest_ = std::abs (live) > 1.0e-5 ? 0 : std::min (rest_ + 1, 1 << 20);
        converter_.fade (rest_ > 4800);
        return converter_.process (ceiling_.process (g * x)) / g;
    }

private:
    Ceiling ceiling_;
    Converter converter_;
    Glide gain_;
    int rest_ = 0;                                   // samples since something was played
};
} // namespace mr::delay
