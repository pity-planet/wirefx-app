#pragma once
// One band of a voice equaliser with gliding controls.
//
// Every shape is the input plus a multiple of what a filter took out of it, and at
// 0 dB that multiple is 0. So a band at rest passes the sound untouched and takes no
// time, and a moving gain cannot make a sound jump that the band does not touch.
// Between two control steps the coefficients run in straight lines.

#include "VocalDsp.h"

namespace mr::vocal
{
class ToneBand
{
public:
    enum class Kind { lowShelf, bell, air };
    ToneBand (Kind kind, double q) noexcept : kind_ (kind), q_ (q) {}

    void prepare (double fs) noexcept
    {
        fs_ = fs;
        gain_.prepare (fs / kControlStep, 12.0); pitch_.prepare (fs / kControlStep, 12.0);
    }
    void setGain (double db) noexcept
    {
        if (asleep() && db != 0.0) { side_ = {}; dirty_ = true; }
        gain_.set (db);
    }
    void setPitch (double hz) noexcept    { if (asleep()) pitch_.snap (std::log (hz)); else pitch_.set (std::log (hz)); }
    void reset() noexcept                 { gain_.snap(); pitch_.snap(); side_ = {}; dirty_ = false; left_ = 0; now_ = tuned(); }
    void part() noexcept                  { side_[1] = side_[0]; }
    bool asleep() const noexcept          { return gain_.value() == 0.0 && ! gain_.moving() && left_ == 0; }

    // Every kControlStep samples.
    void control() noexcept
    {
        if (asleep() || ! (gain_.moving() || pitch_.moving() || dirty_)) return;
        if (dirty_) { now_ = tuned(); dirty_ = false; }     // wakes up at 0 dB
        gain_.next(); pitch_.next();
        const Shape to = tuned();
        for (size_t i = 0; i < to.size(); ++i) step_[i] = (to[i] - now_[i]) / kControlStep;
        goal_ = to; left_ = kControlStep;
    }
    // Every sample, before the sides.
    void tick() noexcept
    {
        if (left_ <= 0) return;
        if (--left_ == 0) now_ = goal_; else for (size_t i = 0; i < now_.size(); ++i) now_[i] += step_[i];
        now_[damp] = 1.0 / (1.0 + now_[tangent] * (now_[tangent] + now_[loss]));
    }
    double process (int side, double x) noexcept
    {
        if (asleep()) return x;
        Side& s = side_[(size_t) side];
        if (kind_ == Kind::air) return AirShelf { now_[lift], now_[pole] }.process (x, s.air);
        const double v3 = x - s.s2, band = now_[damp] * (s.s1 + now_[tangent] * v3), low = s.s2 + now_[tangent] * band;
        s.s1 = 2.0 * band - s.s1; s.s2 = 2.0 * low - s.s2;
        return x + now_[lift] * band + now_[lows] * low;
    }

private:
    enum { lift, lows, tangent, loss, damp, pole, numNumbers };  // what the filter is made of
    using Shape = std::array<double, (size_t) numNumbers>;

    // The bell and the shelf of core/Dsp.h, written as a state-variable filter.
    Shape tuned() const noexcept
    {
        const double hz = std::exp (pitch_.value()), db = gain_.value();
        if (kind_ == Kind::air) { AirShelf s; s.set (fs_, hz, db); return { s.lift, 0.0, 0.0, 0.0, 1.0, s.a1 }; }
        const bool bell = kind_ == Kind::bell;
        const double a = gainOf (0.5 * db), k = bell ? 1.0 / (q_ * a) : 1.0 / q_;
        const double g = std::tan (kPi * std::min (hz / fs_, 0.49)) * (bell ? 1.0 : 1.0 / std::sqrt (a));
        return { bell ? k * (a * a - 1.0) : k * (a - 1.0), bell ? 0.0 : a * a - 1.0, g, k, 1.0 / (1.0 + g * (g + k)), 0.0 };
    }

    struct Side { double s1 = 0.0, s2 = 0.0; AirShelf::State air; };
    Kind kind_;
    double q_, fs_ = 48000.0;
    Ease gain_, pitch_;                     // dB, logarithm of the frequency
    std::array<Side, 2> side_ {};
    Shape now_ {}, goal_ {}, step_ {};
    int left_ = 0;                          // samples until goal_
    bool dirty_ = false;
};

inline ToneBand bodyBand() noexcept     { return { ToneBand::Kind::lowShelf, kButterworth }; }
inline ToneBand mudBand() noexcept      { return { ToneBand::Kind::bell, 1.2 }; }
inline ToneBand presenceBand() noexcept { return { ToneBand::Kind::bell, 0.9 }; }
inline ToneBand airBand() noexcept      { return { ToneBand::Kind::air, 0.0 }; }
} // namespace mr::vocal
