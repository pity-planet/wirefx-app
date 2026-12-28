#pragma once
// What the voicings know about picking: a signal that is 1 at the start of a note and
// dies away at any playing level, a trigger for each new note, and a source of
// second harmonics that follows the level of its input.

#include "Sections.h"

namespace mr::filter::voicing
{
// Level of a signal in dB: up within a millisecond, no ripple down to 30 Hz.
class LevelMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        rise_ = 1.0 - std::exp (-1000.0 / sampleRate);
        fall_ = std::exp (-1.0 / (0.040 * sampleRate));
        hold_ = (int) (0.017 * sampleRate);     // half a period of 30 Hz
        reset();
    }
    void reset() noexcept { top_ = level_ = 0.0; left_ = 0; }
    double process (double x) noexcept
    {
        const double a = std::abs (x);
        if (a >= top_)      { top_ = a; left_ = hold_; }
        else if (left_ > 0) --left_;
        else                top_ = std::max (a, top_ * fall_);
        level_ = top_ > level_ ? level_ + rise_ * (top_ - level_) : top_;
        return level_;
    }
private:
    double rise_ = 1.0, fall_ = 1.0, top_ = 0.0, level_ = 0.0;
    int hold_ = 0, left_ = 0;
};

// The level now against the level a while ago, both in dB. A rise of `range` dB or more
// gives 1, whatever the level; afterwards the value falls to 37 % in `fallMs`. Levels
// under the threshold count as the threshold, so soft notes do nothing.
class AttackSense
{
public:
    void prepare (double sampleRate, double fallMs, double range = 12.0) noexcept
    {
        meter_.prepare (sampleRate);
        range_ = range;
        follow_ = 1.0 - std::exp (-1000.0 / (fallMs * sampleRate));
        reset();
    }
    void reset() noexcept { meter_.reset(); past_ = now_ = threshold_; value_ = 0.0; }
    void setThreshold (double db) noexcept { past_ = std::max (past_, db); threshold_ = db; }
    double process (double x) noexcept
    {
        now_ = std::max (20.0 * std::log10 (meter_.process (x) + 1.0e-10), threshold_);
        past_ = std::max (past_, now_ - range_);
        value_ = std::max (now_ - past_ - kStill, 0.0) / (range_ - kStill);
        past_ += follow_ * (now_ - past_);
        return value_;
    }
    double value() const noexcept { return value_; }
    double level() const noexcept { return now_; }      // dB, never under the threshold
    double threshold() const noexcept { return threshold_; }
private:
    static constexpr double kStill = 0.3;               // dB: the unrest a steady tone has between two samples
    LevelMeter meter_;
    double range_ = 12.0, follow_ = 1.0, threshold_ = -50.0, past_ = -50.0, now_ = -50.0, value_ = 0.0;
};

// Finds the start of each note, also over one that still rings, and its end.
class NoteWatch
{
public:
    void prepare (double sampleRate) noexcept { sense_.prepare (sampleRate, 30.0); reset(); }
    void reset() noexcept { sense_.reset(); armed_ = true; alive_ = false; }
    void setThreshold (double db) noexcept { sense_.setThreshold (db - kRelease); open_ = db; }
    // True for the sample in which a note begins.
    bool process (double x) noexcept
    {
        const double a = sense_.process (x);
        if (sense_.level() <= sense_.threshold()) alive_ = false;
        if (a < 0.15) armed_ = true;
        if (! armed_ || a < 0.4 || sense_.level() < open_) return false;
        armed_ = false; alive_ = true;
        return true;
    }
    bool alive() const noexcept { return alive_; }      // until 6 dB under the threshold
private:
    static constexpr double kRelease = 6.0;
    AttackSense sense_;
    double open_ = -40.0;
    bool armed_ = true, alive_ = false;
};

// Second harmonics of a band. Squaring at twice the rate folds nothing back; dividing by
// the band's own level keeps the colour the same for loud and soft notes.
class Exciter
{
public:
    // The harmonics of a tone in the band come out `db` against the tone; what they leave
    // under `from` is removed.
    void prepare (double sampleRate, double from, double db) noexcept
    {
        over_.setFactor (2);
        gain_ = 2.0 * dsp::dbToGain (db);
        fall_ = std::exp (-1.0 / (0.030 * sampleRate));
        cut_.highpass (sampleRate, from, 0.7071);
        reset();
    }
    void reset() noexcept { over_.reset(); cut_.reset(); top_ = 0.0; }
    double process (double band) noexcept
    {
        const double a = std::abs (band);
        top_ = std::max (a, top_ * fall_);
        const double squared = over_.process (band, [] (double v) { return v * v; });
        return gain_ * cut_.process (squared / (top_ + 1.0e-6));
    }
private:
    dsp::Oversampler over_;
    dsp::Biquad cut_;
    double gain_ = 1.0, fall_ = 1.0, top_ = 0.0;
};
} // namespace mr::filter::voicing
