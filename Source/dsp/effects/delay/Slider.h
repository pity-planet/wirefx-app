#pragma once
// What the two machines with a sliding head have in common.

#include "Tape.h"

namespace mr::delay
{
// The place of the record head, in seconds of tape. A hand moves it; towards the playback
// head it stays slower than the tape, or it would record backwards over its own trace.
class Slider
{
public:
    void prepare (double fs) noexcept { ease_ = 1.0 - std::exp (-1.0 / (0.020 * fs)); up_ = 2.0 / fs; down_ = -0.8 / fs; }
    void to (double seconds, bool now) noexcept { target_ = seconds; if (now) at_ = seconds; }
    double next() noexcept { at_ += std::clamp (ease_ * (target_ - at_), down_, up_); return at_; }

private:
    double at_ = 0.3, target_ = 0.3, ease_ = 1.0, up_ = 0.0, down_ = 0.0;
};

// What no drawing shows: how the heads and the tape of such a cartridge treat the two ends of the
// range. A worn playback head lifts the lows a little, and the bias that lays a sound on the tape
// takes the short waves off again. It sits inside the loop, so every repeat goes through it once more.
// Set so that the first echo is as full as the sound itself up to 3 kHz (4 kHz with transistors)
// and each one after it loses its lows and its shine a little sooner than its middle.
class HeadTone
{
public:
    struct Shape { double lowHz, lowDb, bodyHz, bodyDb, topHz, topQ; };
    void prepare (double fs, const Shape& s) noexcept
    {
        low_.lowShelf (fs, s.lowHz, 0.7, s.lowDb); body_.peak (fs, s.bodyHz, 0.5, s.bodyDb); top_.lowpass (fs, s.topHz, s.topQ); clear();
    }
    void clear() noexcept { low_.reset(); body_.reset(); top_.reset(); }
    double process (double v) noexcept { return body_.process (top_.process (low_.process (v))); }

private:
    dsp::Biquad low_, body_, top_;
};
} // namespace mr::delay
