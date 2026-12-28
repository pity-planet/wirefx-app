#pragma once
// What the fuzzes after one maker's published panels have in common: the names of their
// controls, and tone, solo and level behind them.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz::panel
{
enum Role { drive, tone, level, bottom, solo, soloLevel, character, preBottom, preTop, postLow, postHigh, octave, gate };

// Tone, solo and level, the same behind all three.
class Panel
{
public:
    void prepare (double fs) noexcept { fs_ = fs; tilt_.prepare (fs); lift_.peak (fs, 1200.0, 0.8, 4.0); glide_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); }
    void reset() noexcept             { tilt_.reset(); lift_.reset(); gain_ = goal(); lifted_ = solo_ ? 1.0 : 0.0; }
    bool control (int role, double value) noexcept
    {
        switch (role)
        {
            case tone:      tilt_.set (value * 12.0 / 50.0); return true;
            case level:     level_ = panelGain (value, 50.0); return true;
            case solo:      solo_ = value > 0.5; return true;
            case soloLevel: soloLevel_ = panelGain (value, 50.0); return true;
            default:        return false;
        }
    }
    double process (double x) noexcept
    {
        gain_ += glide_ * (goal() - gain_); lifted_ += glide_ * ((solo_ ? 1.0 : 0.0) - lifted_);
        const double y = tilt_.process (x);
        return gain_ * (y + lifted_ * (lift_.process (y) - y));
    }
private:
    // Solo swaps the level control for its own.
    double goal() const noexcept { return solo_ ? soloLevel_ : level_; }
    double fs_ = 48000.0, glide_ = 1.0, gain_ = 1.0, level_ = 1.0, soloLevel_ = 1.0, lifted_ = 0.0;
    bool solo_ = false;
    Tilt tilt_;
    dsp::Biquad lift_;
};

inline double driveGain (double value) noexcept { return dsp::dbToGain (value * 60.0 / 120.0); }

inline Knob centred (int role, const char* id, const char* name)             { return knob (role, id, name, Unit::none, -50.0f, 50.0f, 0.0f); }
inline Knob upTo (int role, const char* id, const char* name, float max, float def) { return knob (role, id, name, Unit::none, 0.0f, max, def); }
inline Knob directMix() { Knob k = direct(); k.spec.name = "Direct Mix"; return k; }
} // namespace mr::fuzz::panel
