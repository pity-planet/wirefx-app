#pragma once
// Pitch for one note at a time: two reading heads that never stop handing over to each other.
//
// Both heads stand a whole number of periods apart, so on one clean note they say the same and the hand-over is not heard,
// although it goes on all the time, as slowly as the heads move. That is the difference to a head that is alone until it has
// to jump: a chord has no period, the two heads disagree, and the sound throbs evenly instead of stumbling.
//
// The period comes from a detector of its own: the peaks of the normalised square difference of the last 18 ms, looked at
// every three milliseconds at a quarter of the rate; the first peak that is nearly as high as the highest is the note. At each turn the
// distance is measured once more on the sound itself.

#include "MonoShifter.h"

namespace mr::pitch
{
class TurningHeads
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setSpeed (double ratio) noexcept { speed_ = std::clamp (ratio, 0.2, 4.2); }
    double process (double x) noexcept;
    double period() const noexcept        { return period_; }       // samples
    double clarity() const noexcept       { return clarity_; }      // 1: one clean note
    double delay() const noexcept         { return base_; }

private:
    void listen() noexcept;
    void turn() noexcept;

    double fs_ = 48000.0, slowRate_ = 12000.0, speed_ = 1.0, base_ = 192.0;
    double lead_ = 192.0, apart_ = 480.0, way_ = 0.0, travel_ = 480.0;       // delay of the leading head, distance of the other, how far the hand-over is, samples it takes
    double jumped_ = 0.0, period_ = 480.0, clarity_ = 0.0;
    int divide_ = 4, count_ = 0, look_ = 0, every_ = 36, window_ = 216, shortest_ = 8, longest_ = 420, soft_ = 0, softLength_ = 1;
    dsp::Biquad ceiling_[2], calm_[2], rumble_;
    History past_, slow_;
    PickDetector picks_;
    std::vector<float> curve_;
    const ReadKernels* kernels_ = nullptr;
};
} // namespace mr::pitch
