#pragma once
// What voices beside the lead have in common, for Chord Voices, Shadow Take and Side
// Stage: they listen to the middle of both inputs, know which moments were hiss, and
// are placed between left and right.

#include "VoiceEngine.h"

namespace mr::vocal
{
class SideListener
{
public:
    void prepare (double fs, double reachSeconds)
    {
        fs_ = fs;
        in.prepare (fs, reachSeconds);
        hissLine_.prepare (in.sound.size() - 8);
        hiss_.prepare (fs);
        early_ = (int) std::lround (0.003 * fs);
    }
    void reset() noexcept { in.reset(); hiss_.reset(); hissLine_.reset(); twin_.reset(); }
    void begin (const Block& b) noexcept { sides_ = twin_.sides (b, [this] { hiss_.part(); }); }
    // True when in.notes.latest() is new.
    bool push (const double* x) noexcept
    {
        hissLine_.push (hiss_.process (x, sides_));
        return in.push (sides_ == 1 ? x[0] : 0.5 * (x[0] + x[1]));
    }
    // How much of the sound that is `distance` samples old was hiss. The detector needs
    // 3 ms, which the voices always have.
    double hiss (int distance) const noexcept { return hissLine_.sample (hissLine_.newest() - std::max (0, distance - early_)); }
    double sample (int64_t distance) const noexcept { return in.sound.sample (in.sound.newest() - distance); }

    Listener in;

private:
    double fs_ = 48000.0;
    History hissLine_;
    HissDetector hiss_;
    Twin twin_;
    int sides_ = 1, early_ = 144;
};

// Level and place of a voice, smoothed. Equal power, -3 dB on each side in the middle.
struct Seat
{
    Ease left, right;
    void prepare (double fs) noexcept { left.prepare (fs, 15.0); right.prepare (fs, 15.0); }
    void set (double gain, double place) noexcept { left.set (gain * equalPower (place)); right.set (gain * equalPower (-place)); }
    void snap() noexcept         { left.snap(); right.snap(); }
    bool silent() const noexcept { return left.value() == 0.0 && right.value() == 0.0 && left.target() == 0.0 && right.target() == 0.0; }
};
} // namespace mr::vocal
