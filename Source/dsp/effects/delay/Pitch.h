#pragma once
// Moving pitch: a shifter for repeats and a tracker that names the note being played.
// For the blocks whose repeats climb, glow or harmonise.

#include "Lines.h"

namespace mr::delay
{
// Two readers take turns on a short line. Each runs at the wanted speed for one grain
// and then jumps back; where it lands is chosen so that the waveform at the new place
// looks like the one it leaves, so the cross-fade adds up instead of cancelling.
class Shifter
{
public:
    // `grain`: length of a grain. The shifter is `latency()` samples late on average.
    void prepare (double fs, double grainMs = 45.0);
    void clear() noexcept;
    void set (double semitones) noexcept { speed_ = std::exp2 (semitones / 12.0); }
    double speed() const noexcept   { return speed_; }
    double latency() const noexcept { return centre_; }
    double process (double x) noexcept;

private:
    void jump() noexcept;
    Line line_;
    std::array<double, 2> at_ {};    // delay of the reader that sounds and of the one that fades out, samples
    double speed_ = 1.0, centre_ = 0.0, fade_ = 1.0, step_ = 0.0;
    int grain_ = 0, overlap_ = 0, reach_ = 0;
};

// Fundamental of a single note between 60 Hz and 1.2 kHz: normalised autocorrelation of
// the last 40 ms at a quarter of the rate, refined between its points, eight times
// per window. The work is spread: a slice of lags per sample.
class Tracker
{
public:
    void prepare (double fs);
    void clear() noexcept;
    void process (double x) noexcept;
    // Hertz, 0 while nothing clear is heard. A chord is not clear.
    double pitch() const noexcept   { return pitch_; }
    double clarity() const noexcept { return clarity_; }

private:
    double corr (int lag) noexcept;                 // for one lag after the other
    void finish() noexcept;
    double rate_ = 12000.0, still_ = 0.0, shifted_ = 0.0, pitch_ = 0.0, clarity_ = 0.0;
    int by_ = 4, count_ = 0, fill_ = 0, hop_ = 0, window_ = 0, shortest_ = 0, longest_ = 0, lag_ = 0;
    size_t w_ = 0;
    std::vector<float> ring_, frame_;
    std::vector<double> score_;
    dsp::Biquad low_, low2_;
};
} // namespace mr::delay
