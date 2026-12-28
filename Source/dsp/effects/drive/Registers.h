#pragma once
// Distortion that depends on the register: four bands with a drive, a ceiling and a curve
// each, recombined. When several bands are loud at once, as in a chord, the low ones are
// driven less, so that the notes stay apart.

#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
struct Register
{
    double split[3];                 // Hz
    double driveDb[4];               // gain per band at Drive 50
    double rangeDb;                  // from Drive 0 to 120
    double ceiling[4];
    double relief[4];                // dB less drive when two or more bands are loud
    double unityBelow;               // up to this band the level never falls below the input's; -1: none
    std::function<double (double)> curve;
    double reach;
    bool lopsided;                   // the curve leaves an offset behind
};

class RegisterVoice : public Voice
{
protected:
    RegisterVoice (Frame frame, Register what) : Voice (frame), what_ (std::move (what)) {}

private:
    struct Side
    {
        FourBands bands;
        Curve::Memory memory[4];
        Ramp in[4], out[4];
        double held[4] {}, level[4] {}, density = 0.0;
        dsp::OnePole offset;
    };

    void prepareVoice() override
    {
        curve_.set (what_.curve, what_.reach);
        rise_ = 1.0 - std::exp (-1.0 / (0.004 * rate()));
        fall_ = 1.0 - std::exp (-1.0 / (0.120 * rate()));
        for (auto& s : side_) { s.bands.set (coreRate(), what_.split[0], what_.split[1], what_.split[2]); s.offset.set (rate(), 15.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.bands.reset(); s.offset.reset(); s.density = 0.0;
        for (int b = 0; b < 4; ++b) { s.memory[b] = curve_.rest(); s.held[b] = s.level[b] = 0.0; }
        aim (s, true);
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { amount_ = amount; for (auto& s : side_) aim (s, false); }

    void aim (Side& s, bool now) noexcept
    {
        // A band counts as loud once it asks for more than its ceiling, fully 18 dB later.
        double first = 0.0, second = 0.0;
        for (int b = 0; b < 4; ++b)
        {
            const double loud = std::clamp ((dsp::gainToDb (s.level[b] / what_.ceiling[b]) + what_.driveDb[b] + shift()) / 18.0, 0.0, 1.0);
            if (loud > first) { second = first; first = loud; } else second = std::max (second, loud);
        }
        s.density = second;
        for (int b = 0; b < 4; ++b)
        {
            const double gain = dsp::dbToGain (what_.driveDb[b] + shift() - s.density * what_.relief[b]), ceiling = what_.ceiling[b];
            const double keep = b <= what_.unityBelow ? std::max (1.0, 1.0 / gain) : 1.0; // less drive then means less distortion, not less level
            s.in[b].to (gain / ceiling, 32, now);
            s.out[b].to (ceiling * keep, 32, now);
        }
    }
    double shift() const noexcept { return what_.rangeDb * (amount_ - 50.0 / 120.0); }

    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        for (int b = 0; b < 4; ++b)
        {
            const double now = std::abs (s.held[b]);
            s.level[b] += (now > s.level[b] ? rise_ : fall_) * (now - s.level[b]);
            s.in[b].next(); s.out[b].next();
        }
        return x;
    }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        double sum = 0.0;
        s.bands.process (x, s.held);
        for (int b = 0; b < 4; ++b) sum += s.out[b].value() * curve_.process (s.memory[b], s.in[b].value() * s.held[b]);
        return sum;
    }
    double after (int c, double x) noexcept override { return what_.lopsided ? side_[c].offset.high (x) : x; }

    Register what_;
    Curve curve_;
    Side side_[2];
    double amount_ = 0.5, rise_ = 0.01, fall_ = 0.001;
};
} // namespace mr::drive
