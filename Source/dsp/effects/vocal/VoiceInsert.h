#pragma once
// A voice that takes the place of the sound, for True Note and Register Shift. Both
// sides are read at the same marks, so the stereo picture stays where it is. Left
// alone it is the input, voiceDelay() samples later and otherwise unchanged.

#include "VoiceEngine.h"

namespace mr::vocal
{
class InsertVoice
{
public:
    void prepare (double fs)
    {
        fs_ = fs;
        in.prepare (fs, 0.0);
        for (auto& s : side_) s.prepare (in.sound.size() - 8);
        for (auto& o : offset_) o.prepare (fs);
        match_.prepare (fs);
    }
    void reset() noexcept
    {
        in.reset(); match_.reset();
        for (auto& s : side_) s.reset();
        for (auto& o : offset_) o.reset();
        grain_.reset (in, in.delay());
    }

    // The next sample of both sides. True when in.notes.latest() is new.
    void part() noexcept { offset_[1] = offset_[0]; }
    bool listen (const double* x) noexcept
    {
        side_[0].push (x[0]); side_[1].push (x[1]);
        return in.push (0.5 * (x[0] + x[1]));
    }
    template <typename ShapeOf>
    void speak (double* y, int sides, ShapeOf&& shape) noexcept
    {
        const int delay = in.delay();
        grain_.advance (in, fs_, [delay] (double) { return (double) delay; }, shape);
        double before = 0.0, after = 0.0;
        for (int s = 0; s < sides; ++s)
        {
            const History& h = side_[(size_t) s];
            const double x = h.sample (h.newest() - delay);
            y[s] = offset_[(size_t) s].process (grain_.read (h), x);
            before += x * x; after += y[s] * y[s];
        }
        const double gain = match_.process (before, after);
        for (int s = 0; s < sides; ++s) y[s] *= gain;
        if (sides == 1) y[1] = y[0];
    }

    Listener in;

private:
    double fs_ = 48000.0;
    std::array<History, 2> side_;
    std::array<OffsetGuard, 2> offset_;
    GrainVoice grain_;
    LevelMatch match_;
};
} // namespace mr::vocal
