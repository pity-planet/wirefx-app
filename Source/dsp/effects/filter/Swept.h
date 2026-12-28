#pragma once
// Filters whose frequency moves all the time. Coefficients are worked out once per
// control tick and then travel in a straight line, so nothing steps or clicks.

#include "FilterDsp.h"

namespace mr::filter
{
// The shape of a second-order section, with w = 2 pi hz:
//
//            low w^2 + band (w / q) s + high s^2
//   H(s) =  -------------------------------------  + dry
//                 s^2 + (w / q) s + w^2
//
// `band` is the gain at the centre when the others are zero.
struct Shape { double hz = 1000.0, q = 1.0, low = 0.0, band = 1.0, high = 0.0, dry = 0.0; };

// A coil wah: flat lows, a peak, and a treble that falls away by 6 dB per octave.
// Solves for the parts that put the response at the centre to `peak` and at
// `floorHz` to `floor` (both as gains). With u = f / hz the squared response is
// (low^2 + band^2 u^2 / q^2) / ((1 - u^2)^2 + u^2 / q^2), linear in both squares.
inline Shape wahShape (double hz, double q, double peak, double floor, double floorHz) noexcept
{
    const double u2 = (floorHz / hz) * (floorHz / hz), w = u2 / (q * q);
    const double below = floor * floor * ((1.0 - u2) * (1.0 - u2) + w) - peak * peak * w;
    const double low2 = std::clamp (below / (1.0 - u2), 0.0, 0.5 * peak * peak / (q * q));
    return { hz, q, std::sqrt (low2), std::sqrt (peak * peak - low2 * q * q), 0.0, 0.0 };
}

// Moves the section's centre so that the highest point of a low plus band response
// lies at the wanted frequency; the low-pass part pulls it down a little.
inline Shape peakAtCentre (Shape s) noexcept
{
    const double b = s.band * s.band / (s.q * s.q), l = s.low * s.low;
    s.hz /= std::sqrt (1.0 - l / (2.0 * s.q * s.q * (l + b)));
    return s;
}

// Shelves with half the change (in dB) at hz.
inline Shape lowShelf (double hz, double q, double db) noexcept
{
    const double a = std::pow (10.0, db / 40.0);
    return { hz / std::sqrt (a), q, a * a, a, 1.0, 0.0 };
}
inline Shape highShelf (double hz, double q, double db) noexcept
{
    const double a = std::pow (10.0, db / 40.0);
    return { hz * std::sqrt (a), q, 1.0, a, a * a, 0.0 };
}

class SweptFilter
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { a_ = b_ = 0.0; left_ = 0; }

    // Arrives at the shape after `samples`; at once when samples is 0.
    void aim (const Shape& s, int samples) noexcept
    {
        const Set to { std::tan (kPi * std::clamp (s.hz, 1.0, 0.49 * fs_) / fs_), 1.0 / s.q, s.low, s.band, s.high, s.dry };
        if (samples <= 0) { now_ = to; left_ = 0; return; }
        const double f = 1.0 / samples;
        step_ = { (to.g - now_.g) * f, (to.k - now_.k) * f, (to.low - now_.low) * f, (to.band - now_.band) * f, (to.high - now_.high) * f, (to.dry - now_.dry) * f };
        goal_ = to; left_ = samples;
    }

    struct Parts { double low, band, high; };   // each already weighted; `band` is the peak alone
    Parts split (double x) noexcept
    {
        travel();
        // State-variable filter with the trapezoidal rule; stable for any path of g and k.
        const double g = now_.g, k = now_.k;
        const double hp = (x - (g + k) * a_ - b_) / (1.0 + g * (g + k)), bp = g * hp + a_, lp = g * bp + b_;
        a_ = g * hp + bp; b_ = g * bp + lp;
        return { now_.low * lp, now_.band * k * bp, now_.high * hp + now_.dry * x };
    }
    double process (double x) noexcept { const Parts p = split (x); return p.low + p.band + p.high; }
    double lowGain() const noexcept { return now_.low; } // gain far below the centre

private:
    struct Set { double g = 0.1, k = 1.0, low = 0.0, band = 1.0, high = 0.0, dry = 0.0; };
    void travel() noexcept
    {
        if (left_ == 0) return;
        if (--left_ == 0) { now_ = goal_; return; }
        now_.g += step_.g; now_.k += step_.k; now_.low += step_.low; now_.band += step_.band; now_.high += step_.high; now_.dry += step_.dry;
    }
    double fs_ = 48000.0, a_ = 0.0, b_ = 0.0;
    Set now_, step_, goal_;
    int left_ = 0;
};

// Four-pole low-pass: two equal second-order sections inside one loop.
//
//   H(s) = 1 / ((s^2 + s + 1)^2 - r s^2)       r: 0 no resonance, 1 oscillation
//
// The loop returns s^2 / (s^2 + s + 1)^2 of its input, which is 1 at the centre and
// vanishes on both sides: resonance grows without taking any bass away. The returned
// signal passes a tanh, so a loud signal rings less and the loop cannot run away.
class RingingLowpass
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { a1_ = b1_ = a2_ = b2_ = last_ = 0.0; left_ = 0; }
    // Loop share for a gain at the centre against the pass band, for signals below the limit.
    static double loopFor (double gain) noexcept { return std::max (0.0, 1.0 - 1.0 / gain); }
    void setLimit (double level) noexcept { limit_ = level; } // where the returned signal levels off

    void aim (double hz, double loop, int samples) noexcept
    {
        goalG_ = std::tan (kPi * std::clamp (hz, 1.0, 0.49 * fs_) / fs_); goalR_ = loop;
        left_ = std::max (samples, 0);
        if (left_ == 0) { g_ = goalG_; r_ = goalR_; return; }
        stepG_ = (goalG_ - g_) / left_; stepR_ = (goalR_ - r_) / left_;
    }

    double process (double x) noexcept
    {
        if (left_ > 0) { if (--left_ == 0) { g_ = goalG_; r_ = goalR_; } else { g_ += stepG_; r_ += stepR_; } }
        const double g = g_, d = 1.0 / (1.0 + g + g * g);
        // The loop's input u = x + r limit tanh (z / limit) meets its own output z = share u + memory.
        const double held = (a1_ - g * b1_) * d, share = g * g * d * d;
        const double memory = (g * held + b1_ - (g + 1.0) * a2_ - b2_) * d;
        double z = last_, back = 0.0;
        for (int turn = 0; turn < 12; ++turn)
        {
            const TanhSlope t = tanhSlope (z / limit_);
            back = r_ * limit_ * t.y;
            const double step = (share * (x + back) + memory - z) / (1.0 - share * r_ * t.dy); // share is at most 1 / 9
            z += step;
            if (std::abs (step) < 1.0e-7 * limit_) { back += r_ * t.dy * step; break; }
        }
        last_ = z;
        const double low = section (section (x + back, a1_, b1_, g, d), a2_, b2_, g, d);
        return low;
    }

private:
    static double section (double in, double& a, double& b, double g, double d) noexcept
    {
        const double hp = (in - (g + 1.0) * a - b) * d, bp = g * hp + a, lp = g * bp + b;
        a = g * hp + bp; b = g * bp + lp;
        return lp;
    }
    double fs_ = 48000.0, a1_ = 0.0, b1_ = 0.0, a2_ = 0.0, b2_ = 0.0, last_ = 0.0, limit_ = 1.0;
    double g_ = 0.1, r_ = 0.0, goalG_ = 0.1, goalR_ = 0.0, stepG_ = 0.0, stepR_ = 0.0;
    int left_ = 0;
};
} // namespace mr::filter
