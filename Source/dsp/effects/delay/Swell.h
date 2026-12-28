#pragma once
// Finds the attacks of notes, and fades every new note in.

#include "EchoBlock.h"

namespace mr::delay
{
// An attack is a level that has risen by 6 dB within 10 ms and lies above the threshold.
class Onset
{
public:
    void prepare (double fs)
    {
        past_.assign ((size_t) std::max (2.0, 0.010 * fs), 0.0f);
        fall_ = std::exp (-1.0 / (0.020 * fs)); hold_ = (int) (0.050 * fs);
        clear();
    }
    void clear() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; level_ = 0.0; wait_ = 0; }
    void set (double thresholdDb) noexcept { threshold_ = dsp::dbToGain (thresholdDb); }
    bool step (double x) noexcept // true on the sample an attack is recognised
    {
        level_ = std::max (std::abs (x), level_ * fall_);
        const double before = past_[at_];
        past_[at_] = (float) level_;
        if (++at_ == past_.size()) at_ = 0;
        if (wait_ > 0) { --wait_; return false; }
        if (level_ < threshold_ || level_ < 2.0 * before) return false;
        wait_ = hold_;
        return true;
    }

private:
    std::vector<float> past_ = std::vector<float> (2, 0.0f);
    size_t at_ = 0;
    double level_ = 0.0, fall_ = 0.0, threshold_ = 0.01;
    int wait_ = 0, hold_ = 0;
};

// Gain that starts again from nothing at every attack and rises with the square of time.
class Swell
{
public:
    void prepare (double fs) { fs_ = fs; onset_.prepare (fs); drop_ = 1.0 / (0.002 * fs); clear(); }
    void clear() noexcept { onset_.clear(); t_ = 1.0; edge_ = 0.0; }
    void set (double ms, double thresholdDb) noexcept { step_ = 1000.0 / (ms * fs_); onset_.set (thresholdDb); }
    double next (double x) noexcept
    {
        if (onset_.step (x)) { edge_ = t_ * t_; t_ = 0.0; } // what was open closes within 2 ms, without a click
        t_ = std::min (1.0, t_ + step_);
        edge_ = std::max (0.0, edge_ - drop_);
        return std::max (t_ * t_, edge_);
    }

private:
    Onset onset_;
    double fs_ = 48000.0, step_ = 0.001, drop_ = 0.01, t_ = 1.0, edge_ = 0.0;
};
} // namespace mr::delay
