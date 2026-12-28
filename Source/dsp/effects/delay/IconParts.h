#pragma once
// Two small parts of the echoes that are asked for by name.
#include "BoutiqueBits.h"

namespace mr::delay
{
// A delay time that is pulled to its goal: quick at first, soft at the end, and never faster than a tape could be read.
// Longer: the sound slows down but does not turn round. Shorter: it comes out at three times its speed at most.
class Pull
{
public:
    void prepare (double fs, double ms) noexcept { ease_ = 1.0 - std::exp (-1000.0 / (ms * fs)); }
    void to (double samples, bool now) noexcept { goal_ = samples; if (now) at_ = samples; }
    double next() noexcept { const double d = goal_ - at_; if (std::abs (d) < 1.0e-6) at_ = goal_; else at_ += std::clamp (ease_ * d, -2.0, 0.85); return at_; }
    double value() const noexcept { return at_; }

private:
    double at_ = 100.0, goal_ = 100.0, ease_ = 0.001;
};

// After a change of the model the memory is empty. What goes in from there on comes up within 12 ms, or its first
// sample would come back as a click.
class Entry
{
public:
    void prepare (double fs) noexcept { step_ = 1.0 / (0.012 * fs); at_ = 1.0; }
    void shut() noexcept { at_ = 0.0; }
    double next() noexcept { if (at_ >= 1.0) return 1.0; at_ = std::min (1.0, at_ + step_); return at_ * at_ * (3.0 - 2.0 * at_); }

private:
    double at_ = 1.0, step_ = 0.01;
};

// Bass and treble as two parts that are added or taken away. The filters stand still, only their gains move, so no
// turn of a knob can be heard as anything but its tone.
class TwoTone
{
public:
    void prepare (double fs, double lowHz, double highHz) noexcept { low_.set (fs, lowHz); high_.set (fs, highHz); for (auto* g : { &bass_, &treble_ }) g->prepare (fs, 15.0); }
    void clear() noexcept { low_.reset(); high_.reset(); }
    void set (double bassDb, double trebleDb, bool now) noexcept { bass_.to (dsp::dbToGain (bassDb) - 1.0, now); treble_.to (dsp::dbToGain (trebleDb) - 1.0, now); }
    double process (double x) noexcept { return x + bass_.next() * low_.low (x) + treble_.next() * high_.high (x); }

private:
    dsp::OnePole low_, high_;
    Glide bass_, treble_;
};

// The curve of Round about a resting point of its own, at rest from the first sample on.
class LeanRound
{
public:
    void clear() noexcept { curve_.clear(); lean_ = 0.0; }
    double process (double x, double lean) noexcept
    {
        if (lean != lean_) { lean_ = lean; curve_.process (lean); rest_ = boutique::bent (lean); }
        return curve_.process (x + lean) - rest_;
    }

private:
    boutique::Round curve_;
    double lean_ = 0.0, rest_ = 0.0;
};
} // namespace mr::delay
