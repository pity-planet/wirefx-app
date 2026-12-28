#pragma once
// What a drive can know about the playing before it distorts anything: how hard, how high on
// the neck, a new stroke or a ringing note, one note or several. The makers of such pedals say that theirs
// listen to these things and not how; everything in here is our own way.
//
//   level      amplitude of the string, without the ripple of the wave
//   register   where the weight of the sound lies once everything above 250 Hz counts for less, in Hz: near the
//              fundamental of a note, or in the middle of a chord
//   stroke     1 at the moment of the pick, 0 some 20 ms later
//   chord      0 for one note, 1 for several. Two notes beat against each other: the square of the wave has
//              then a part at the difference of their pitches, and up to a fifth that lies below four tenths of the
//              register, where the square of a single string has nothing

#include "../../core/Dsp.h"

namespace mr::drive
{
class Listening
{
public:
    void prepare (double fs) noexcept
    {
        fs_ = fs;
        rumble_.set (fs, 25.0); body_.lowpass (fs, 250.0, 0.7071); beatHigh_.highpass (fs, 10.0, 0.7071);
        rise_ = part (3.0); fall_ = part (140.0); quick_ = part (0.6); quickFall_ = part (18.0); slow_ = part (35.0); mean_ = part (60.0);
        reset();
    }
    void reset() noexcept
    {
        rumble_.reset(); body_.reset(); for (auto& b : beatLow_) b.reset(); beatHigh_.reset();
        level_ = fast_ = stroke_ = chord_ = last_ = power_ = beat_ = steps_ = weight_ = 0.0; hz_ = 200.0; window();
    }
    void hear (double in) noexcept
    {
        const double x = rumble_.high (in), a = std::abs (x);
        level_ += (a > level_ ? rise_ : fall_) * (a - level_);
        fast_ += (a > fast_ ? quick_ : quickFall_) * (a - fast_);

        // Weight of the spectrum: the wave against its own slope.
        const double b = body_.process (x), way = b - last_; last_ = b;
        steps_ += mean_ * (way * way - steps_); weight_ += mean_ * (b * b - weight_);

        const double square = b * b, beat = beatHigh_.process (beatLow_[1].process (beatLow_[0].process (square)));
        power_ += slow_ * (square - power_); beat_ += slow_ * (beat * beat - beat_);
    }
    // Every now and then: what the sums mean.
    void think (int samples) noexcept
    {
        const double k = 1.0 - std::exp (-samples / (0.015 * fs_)), quiet = 1.0e-9;
        if (weight_ > quiet) hz_ += k * (std::clamp (fs_ / (2.0 * dsp::kPi) * std::sqrt (steps_ / weight_), 40.0, 700.0) - hz_);
        window();
        const double shaking = power_ > quiet ? std::sqrt (beat_) / power_ : 0.0;
        chord_ += k * (std::clamp ((shaking - 0.10) / 0.30, 0.0, 1.0) - chord_);
        // A stroke: the quick look runs away from the slow one.
        const double ahead = std::clamp (dsp::gainToDb ((fast_ + 1.0e-6) / (level_ + 1.0e-6)) / 4.0, 0.0, 1.0);
        stroke_ = std::max (ahead, stroke_ * std::exp (-samples / (0.020 * fs_)));
    }
    double level() const noexcept     { return level_; }
    double levelDb() const noexcept   { return dsp::gainToDb (level_ + 1.0e-6); }
    double registerHz() const noexcept { return hz_; }
    // 0 at 100 Hz, 1 two octaves and a half above it.
    double height() const noexcept    { return std::clamp (std::log2 (hz_ / 100.0) / 2.5, 0.0, 1.0); }
    double stroke() const noexcept    { return stroke_; }
    double chord() const noexcept     { return chord_; }

private:
    void window() noexcept { const double top = std::clamp (0.36 * hz_, 20.0, 140.0); beatLow_[0].lowpass (fs_, top, 0.5412); beatLow_[1].lowpass (fs_, top, 1.3066); }
    double part (double ms) const noexcept { return 1.0 - std::exp (-1000.0 / (ms * fs_)); }
    double fs_ = 48000.0, rise_ = 1.0, fall_ = 1.0, quick_ = 1.0, quickFall_ = 1.0, slow_ = 1.0, mean_ = 1.0;
    dsp::OnePole rumble_;
    dsp::Biquad body_, beatLow_[2], beatHigh_;
    double level_ = 0.0, fast_ = 0.0, stroke_ = 0.0, chord_ = 0.0, last_ = 0.0, power_ = 0.0, beat_ = 0.0, steps_ = 0.0, weight_ = 0.0, hz_ = 200.0;
};
} // namespace mr::drive
