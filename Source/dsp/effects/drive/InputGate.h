#pragma once
// A noise gate for pedals that have one built in: it listens to the input of the pedal
// and turns down its output. Ours; the originals' gate circuits are not public.

#include "../../core/Dsp.h"

namespace mr::drive
{
class InputGate
{
public:
    static constexpr double kOff = -90.0;             // the bottom of the threshold's travel
    static constexpr double kNormalFloor = -70.0;     // below this only the extended range goes
    static constexpr double kHysteresis = 4.0;        // dB between opening and closing

    void prepare (double sampleRate) noexcept
    {
        fall_ = std::exp (-1000.0 / (15.0 * sampleRate));
        open_ = 1.0 - std::exp (-1000.0 / (0.3 * sampleRate));
        close_ = 1.0 - std::exp (-1000.0 / (6.0 * sampleRate));
        reset();
    }
    void reset() noexcept { level_ = 0.0; gain_ = 1.0; passes_ = true; }

    // `threshold` in dBFS, peak. Returns the gain for the output.
    double process (double x, double threshold, bool extended) noexcept
    {
        if (threshold <= kOff && gain_ > 0.99999) return gain_ = 1.0;
        if (threshold != last_ || extended != wide_)  // seldom: the logarithm is taken once
        {
            last_ = threshold; wide_ = extended;
            up_ = threshold <= kOff ? 0.0 : dsp::dbToGain (std::max (threshold, extended ? kOff : kNormalFloor));
            down_ = up_ * dsp::dbToGain (-kHysteresis);
        }
        level_ = std::max (std::abs (x), level_ * fall_);
        passes_ = passes_ ? level_ >= down_ : level_ >= up_;
        gain_ += (passes_ ? open_ : close_) * ((passes_ ? 1.0 : 0.0) - gain_);
        return gain_;
    }

private:
    double level_ = 0.0, gain_ = 1.0, up_ = 0.0, down_ = 0.0, last_ = kOff, fall_ = 0.0, open_ = 1.0, close_ = 1.0;
    bool passes_ = true, wide_ = false;
};
} // namespace mr::drive
