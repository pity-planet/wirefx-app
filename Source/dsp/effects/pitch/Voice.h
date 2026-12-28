#pragma once
// Parts of the synthesizer voices: band-limited waves, the follower that turns a
// played string into pitch, gate and level, envelopes and the ladder filter.

#include "Tracker.h"

#include <memory>

namespace mr::pitch
{
// One period of a wave in tables, one table per third of an octave. Each holds only
// partials that stay below 20 kHz for every note it serves, so nothing folds.
class WaveTables
{
public:
    static std::shared_ptr<const WaveTables> get (double sampleRate);   // from prepare(); shared by all blocks

    enum Wave { saw, bow, soft, numWaves };             // bow: the integral of the saw; soft: a saw with a rounded edge
    double read (Wave wave, double hertz, double phase) const noexcept;

    // Built from the tables. `phase` counts periods, any value; all start like a sine.
    double falling (double hz, double phase) const noexcept { return -read (saw, hz, phase); }
    double rounded (double hz, double phase) const noexcept { return -read (soft, hz, phase); }
    // `width` is the share of the period spent high; the mean is always zero.
    double pulse (double hz, double phase, double width) const noexcept { return read (saw, hz, phase - width) - read (saw, hz, phase); }
    // Triangle whose falling side takes the share `lean` of the period; 0.5 is the even one.
    double triangle (double hz, double phase, double lean) const noexcept
    {
        const double d = 1.0 - lean, p = phase - 0.25;
        return (read (bow, hz, p) - read (bow, hz, p + d)) / (6.0 * d * (1.0 - d));
    }
    // 0 sine, 1/3 triangle, 2/3 saw, 1 pulse, and everything between.
    double morph (double hz, double phase, double shape, double width) const noexcept;

    explicit WaveTables (double sampleRate);
private:
    static constexpr int kPerOctave = 3, kRows = 36;
    static constexpr double kLowest = 8.0;
    struct Row { int size = 0; std::vector<float> data[numWaves]; };
    std::vector<Row> rows_;
};

// Pitch, gate and level of a string, for one oscillator voice.
class Follower
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setRange (const NoteRange& r) noexcept  { tracker_.setRange (r); }
    // Time to cover 90 % of a step, for notes that follow each other without a pick.
    void setGlide (double ms) noexcept;
    void setThreshold (double gain) noexcept     { open_ = gain; }
    // Legato: a pick on a sounding note does not silence it. The old pitch goes on
    // until the new one is known and then slides there.
    void setLegato (bool on) noexcept            { legato_ = on; }
    void push (double x) noexcept;

    bool   gate() const noexcept     { return gate_; }
    bool   started() const noexcept  { return started_; }       // a new note speaks with this sample
    double hertz() const noexcept    { return hertz_; }         // glides
    double level() const noexcept    { return level_; }         // of the string, as the peak of a sine of equal power
    double strength() const noexcept { return strength_; }      // of the last pick, peak
    double mute() const noexcept     { return mute_; }          // 0..1: silent from a pick until its pitch is known; 0 before the first note
    int    sinceStart() const noexcept { return age_; }         // samples
    const Tracker& tracker() const noexcept { return tracker_; }
    double sampleRate() const noexcept      { return fs_; }

private:
    Tracker tracker_;
    std::vector<double> total_;                 // running sum of squares: power over exactly one period
    size_t at_ = 0;
    double fs_ = 48000.0, open_ = 1.0e-3, note_ = 0.0, goal_ = 0.0, hertz_ = 110.0, level_ = 0.0, strength_ = 0.0, mute_ = 0.0;
    double glide_ = 0.01, settle_ = 0.01, muteStep_ = 0.01, calm_ = 0.01;
    int age_ = 1 << 24;
    bool gate_ = false, started_ = false, waiting_ = false, legato_ = false, known_ = false;
};

// Attack, decay, sustain, release. Every time is the one to cover 63 % of the way.
class Contour
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { value_ = 0.0; rising_ = false; }
    void set (double attackMs, double decayMs, double sustain, double releaseMs) noexcept
    {
        // The attack aims above the top, see next(), and passes 63 % after 0.749 of its time constant.
        a_ = coefficient (attackMs * 1.3354); d_ = coefficient (decayMs); r_ = coefficient (releaseMs); s_ = sustain;
    }
    void start() noexcept { rising_ = true; }
    double next (bool gate) noexcept
    {
        if (! gate) { rising_ = false; value_ -= r_ * value_; if (value_ < 1.0e-9) value_ = 0.0; return value_; }
        if (rising_)
        {
            // Aimed at 1.2, so that the top is reached at all; 63 % after the attack time.
            value_ += a_ * (kOver - value_);
            if (value_ >= 1.0) { value_ = 1.0; rising_ = false; }
        }
        else value_ += d_ * (s_ - value_);
        return value_;
    }
    double value() const noexcept { return value_; }
private:
    static constexpr double kOver = 1.2;
    double coefficient (double ms) const noexcept { return 1.0 - std::exp (-1000.0 / (std::max (ms, 0.02) * fs_)); }
    double fs_ = 48000.0, a_ = 1.0, d_ = 1.0, r_ = 1.0, s_ = 1.0, value_ = 0.0;
    bool rising_ = false;
};

// Four one-pole stages in a feedback loop, solved without a delay in the loop. With
// `drive` each stage bends like the transistor pair of the real ladder; at zero the
// filter is linear. Resonance 0..1, 1 being the edge of singing by itself.
class Ladder
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { s_.fill (0.0); bend_.fill (1.0); }
    void set (double hertz, double resonance, double drive) noexcept
    {
        g_ = std::tan (kPi * std::clamp (hertz, 5.0, 0.45 * fs_) / fs_);
        k_ = 4.0 * std::clamp (resonance, 0.0, 1.05);
        drive_ = drive;
    }
    double process (double x) noexcept;
private:
    std::array<double, 4> s_ {};
    std::array<double, 5> bend_ {};
    double fs_ = 48000.0, g_ = 0.1, k_ = 0.0, drive_ = 0.0;
};

// First-order glide of a cutoff in octaves, so that envelopes stay smooth.
inline double octavesUp (double hertz, double octaves) noexcept { return hertz * std::exp2 (octaves); }
} // namespace mr::pitch
