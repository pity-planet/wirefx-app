#pragma once
// Transistor ladder and the envelope follower that moves it, in volts and seconds.

#include "FilterDsp.h"

namespace mr::filter
{
// Four stacked transistor pairs with a capacitor between the emitters of each. The
// tail current I splits in the input pair by tanh (v / 2 Vt) and passes from stage to
// stage; the difference charges the capacitors:
//
//   C dVk / dt = I / 2 (tanh (Vk-1 / 2 Vt) - tanh (Vk / 2 Vt))      k = 1..4
//
// The input pair sees the signal less `feedback` times the fourth voltage. Small
// signals meet four equal poles at I / (8 pi Vt C); a feedback of 4 oscillates.
class TransistorLadder
{
public:
    static constexpr double kFarads = 0.1e-6;
    static double poleHertz (double tailAmps) noexcept { return tailAmps / (8.0 * kPi * kVt * kFarads); }

    struct Out { double second, fourth; };             // volts across the second and the fourth pair
    void reset() noexcept { for (int k = 0; k < 4; ++k) v_[k] = f_[k] = 0.0; g_ = 0.0; }

    // g = tan (pi pole / fs). Trapezoidal rule; the four equations form a chain with
    // one link from the end back to the start, so each Newton step is solved by hand.
    Out process (double volts, double feedback, double g) noexcept
    {
        constexpr double unit = 2.0 * kVt;
        const double x = volts / unit;                 // everything in units of 2 Vt from here on
        double held[4], v[4];
        for (int k = 0; k < 4; ++k) { held[k] = v_[k] + g_ * f_[k]; v[k] = v_[k]; }

        TanhSlope t[4], in {};
        for (int turn = 0; turn < 25; ++turn)
        {
            in = tanhSlope (x - feedback * v[3]);
            for (int k = 0; k < 4; ++k) t[k] = tanhSlope (v[k]);
            // step[k] = a[k] + b[k] step[3], from the first stage to the last
            double a = 0.0, b = 0.0, sa[4], sb[4], before = in.y;
            for (int k = 0; k < 4; ++k)
            {
                const double miss = held[k] + g * (before - t[k].y) - v[k], d = 1.0 / (1.0 + g * t[k].dy);
                const double link = k == 0 ? 0.0 : g * t[k - 1].dy;
                a = (miss + link * a) * d;
                b = (k == 0 ? -g * in.dy * feedback : link * b) * d;
                sa[k] = a; sb[k] = b;
                before = t[k].y;
            }
            const double last = a / (1.0 - b);
            double longest = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                const double step = std::clamp (sa[k] + sb[k] * last, -1.5, 1.5);
                v[k] += step; longest = std::max (longest, std::abs (step));
            }
            if (longest < 1.0e-6) break;
        }
        // The last step was a millionth of the bend of tanh: carry the slopes along.
        double before = std::tanh (x - feedback * v[3]);
        for (int k = 0; k < 4; ++k) { const double y = std::tanh (v[k]); f_[k] = before - y; v_[k] = v[k]; before = y; }
        g_ = g;
        return { v[1] * unit, v[3] * unit };
    }

private:
    double v_[4] {}, f_[4] {}, g_ = 0.0;
};

// Exponential current source of the ladder: 36.5 uA at 0 V, e-fold per thermal voltage.
inline double ladderTailAmps (double controlVolts) noexcept { return (5.0 - 0.624) / 120.0e3 * std::exp (controlVolts / kVt); }

// Full-wave rectifier, peak hold, and a filter behind a buffer.
class HoldFollower
{
public:
    void prepare (double sampleRate) noexcept { step_ = 1.0 / sampleRate; setSmooth (false); reset(); }
    void reset() noexcept { held_ = value_ = 0.0; }
    void setSmooth (bool smooth) noexcept
    {
        store_ = smooth ? 47.0e-9 + 220.0e-9 : 47.0e-9;             // hold capacitor
        glide_ = step_ / (step_ + 4.7e3 * (smooth ? 11.0e-6 : 1.0e-6)); // 4.7 k into 1 uF, or 11 uF
    }
    double process (double volts) noexcept
    {
        const double rectified = std::min (2.7 * std::abs (volts), kHighest); // 270 k over 100 k
        // 470 k and 2.2 M to ground; a diode shorts the 2.2 M while it has more than half a volt.
        const double amps = std::max ((held_ - 0.5) / 470.0e3, held_ / 2.67e6);
        held_ = std::max (rectified, held_ - step_ * amps / store_);
        value_ += glide_ * (held_ - value_);
        return value_;
    }
    void setHeld (double volts) noexcept { held_ = volts; }
    double held() const noexcept { return held_; }
    double value() const noexcept { return value_; }
    static constexpr double kHighest = 8.0;

private:
    double step_ = 1.0, store_ = 47.0e-9, glide_ = 1.0, held_ = 0.0, value_ = 0.0;
};

// The resonance pot feeds a grounded-base transistor through 12 k, which biases the
// feedback amplifier: nothing at the very start, more and more towards the end.
// 5 V - pot 50 k - 3.3 k - ground, wiper - 12 k - emitter at 0.6 V.
inline double resonanceAmps (double travel) noexcept
{
    const double lower = 3.3e3 + 50.0e3 * travel, upper = 50.0e3 * (1.0 - travel);
    const double open = 5.0 * lower / (lower + upper), source = lower * upper / (lower + upper);
    return std::max (0.0, (open - 0.6) / (12.0e3 + source));
}
} // namespace mr::filter
