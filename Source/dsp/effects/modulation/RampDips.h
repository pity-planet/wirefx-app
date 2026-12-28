#pragma once
// The little switches at the head of a pedal whose analogue path is turned by a small computer: they hand any of its dials to a
// hand of its own, which turns it once and stops there, or goes to and fro. Twice used, by a tremolo and by an echo; what they do
// is printed in the manuals: Rise and Fall, from where the dial stands to one end of it, Sweep says to which one, Bounce goes on
// for ever, and the movement begins anew when the pedal is switched on.
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

namespace mr::dips
{
enum Way { off, rise, fall };
inline ParamSpec way (const char* id, const char* name)    { return { id, name, Unit::choice, 0.0f, 2.0f, 0.0f, 1.0f, { "Off", "Rise", "Fall" } }; }
inline ParamSpec bounce()                                  { return { "bounce", "Bounce", Unit::onOff, 0.0f, 1.0f, 0.0f }; }
inline ParamSpec sweep()                                   { return { "sweep", "Sweep", Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "Bottom", "Top" } }; }

// Where a value lies on its dial, 0..1, and what stands at a place of it.
struct Dial
{
    double min = 0.0, max = 1.0, skew = 1.0;
    static Dial of (const ParamSpec& p) noexcept   { return { p.min, p.max, p.skew }; }
    double place (double v) const noexcept         { return std::pow (std::clamp ((v - min) / (max - min), 0.0, 1.0), skew); }
    double value (double at) const noexcept        { return min + (max - min) * std::pow (std::clamp (at, 0.0, 1.0), 1.0 / skew); }
};

class Hand
{
public:
    void begin() noexcept { at_ = 0.0; }
    // The dial it takes over: fully left one way takes 15 s, fully right a fifth of a second. The two ends are ours.
    void speed (double place) noexcept { seconds_ = 15.0 * std::pow (0.2 / 15.0, std::clamp (place, 0.0, 1.0)); }
    void move (double seconds, bool bounces) noexcept
    {
        at_ += seconds / seconds_;
        if (bounces) at_ -= 2.0 * std::floor (0.5 * at_); else at_ = std::min (at_, 1.0);
    }
    // `place` of the dial, 0..1, as the hand leaves it.
    double turned (double place, int way, bool top) const noexcept
    {
        if (way == off) return place;
        const double low = top ? place : 0.0, high = top ? 1.0 : place, gone = at_ <= 1.0 ? at_ : 2.0 - at_;
        return way == rise ? low + gone * (high - low) : high - gone * (high - low);
    }
private:
    double at_ = 0.0, seconds_ = 1.0;
};

// A pedal that is switched off gets nothing but zeros. True once, with the first sound after it.
class SwitchedOn
{
public:
    void prepare (double fs) noexcept { after_ = (int) (0.010 * fs); clear(); }
    void clear() noexcept             { still_ = 0; }
    bool hear (double l, double r) noexcept
    {
        if (l == 0.0 && r == 0.0) { still_ = std::min (still_ + 1, 1 << 30); return false; }
        const bool was = still_ > after_; still_ = 0; return was;
    }
    bool resting() const noexcept     { return still_ > after_; }
private:
    int after_ = 480, still_ = 0;
};
} // namespace mr::dips
