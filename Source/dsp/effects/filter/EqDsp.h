#pragma once
// Equaliser sections that follow their analogue curves up to the top of the band,
// without oversampling and without delay.
//
// The usual bilinear section squeezes everything between its centre and half the
// sampling rate, so a bell at 8 kHz loses its upper flank. Here the poles come from the
// analogue ones by z = exp (s / fs), and the numerator is chosen so that the size of the
// response is right at 0 Hz, at the centre and at half the sampling rate. In the terms of
// a state-variable filter that is short to write: `low` is the gain at 0 Hz, `high` the
// gain at half the rate, and `band` follows from the gain at the centre.
//
// Worst deviation from the analogue curve below 20 kHz, at 48 kHz: 0.6 dB for a bell of
// 20 dB at 8 kHz and 1.2 dB at 16 kHz; the bilinear section is off by 2.8 and 8.6 dB.

#include "Swept.h"

namespace mr::filter
{
// Size of an analogue response (Shape without `dry`) at f.
inline double analogueGain (const Shape& s, double f) noexcept
{
    const double u = f / s.hz;
    return std::hypot (s.low - s.high * u * u, s.band * u / s.q) / std::hypot (1.0 - u * u, u / s.q);
}

// Turns the response upside down: poles and zeros change places.
inline Shape inverted (const Shape& s, double sampleRate) noexcept
{
    const double g = std::tan (kPi * s.hz / sampleRate) * std::sqrt (s.low / s.high);
    return { std::atan (g) * sampleRate / kPi, s.q * std::sqrt (s.low * s.high) / s.band, 1.0 / s.low, 1.0 / s.band, 1.0 / s.high, 0.0 };
}

// The digital section for an analogue one. `at` is where the size has to be right
// between the ends. Not for high-pass filters: those need both zeros at 0 Hz.
inline Shape digital (const Shape& s, double at, double sampleRate) noexcept
{
    const double half = 0.5 * sampleRate, w = 2.0 * kPi * std::min (s.hz, 0.98 * half) / sampleRate, z = 0.5 / s.q, r = std::exp (-z * w);
    const double turn = z < 1.0 ? std::cos (w * std::sqrt (1.0 - z * z)) : std::cosh (w * std::sqrt (z * z - 1.0));
    const double a1 = -2.0 * r * turn, a2 = r * r, sum = 1.0 + a1 + a2, alternating = 1.0 - a1 + a2;
    // |A|^2 = sum^2 (1 - p) + alternating^2 p - 16 a2 p (1 - p), with p = sin^2 (w / 2); the
    // numerator has the same form, and its last coefficient is the unknown one.
    const double sine = std::sin (kPi * std::min (at, 0.98 * half) / sampleRate), p = sine * sine, q = 1.0 - p;
    const double top = analogueGain (s, half), centre = analogueGain (s, std::min (at, 0.98 * half));
    const double size = sum * sum * q + alternating * alternating * p - 16.0 * a2 * p * q;
    const double b = s.low * sum, d = top * alternating;
    const double cross = (centre * centre * size - b * b * q - d * d * p) / (4.0 * p * q);
    const double odd = std::sqrt (std::max (0.0, 0.25 * (b + d) * (b + d) + cross));     // b0 - b2
    const double g = std::sqrt (sum / alternating), k = 2.0 * (1.0 - a2) / (alternating * g);
    return { std::atan (g) * sampleRate / kPi, 1.0 / k, s.low, odd / (1.0 - a2), top, 0.0 };
}

// --- the sections of an equaliser -----------------------------------------------------
// Bell with Q = centre / width between the points at half the gain in dB; a cut is the
// boost upside down.
inline Shape bell (double hz, double q, double db, double sampleRate) noexcept
{
    const double a = std::pow (10.0, std::abs (db) / 40.0);
    const Shape boost = digital ({ hz, a * q, 1.0, a * a, 1.0, 0.0 }, hz, sampleRate);
    return db < 0.0 ? inverted (boost, sampleRate) : boost;
}
// Shelves with half the change at hz. The form with the lower poles is the one worked out.
inline Shape eqLowShelf (double hz, double q, double db, double sampleRate) noexcept
{
    const Shape boost = digital (lowShelf (hz, q, std::abs (db)), hz, sampleRate);
    return db < 0.0 ? inverted (boost, sampleRate) : boost;
}
inline Shape eqHighShelf (double hz, double q, double db, double sampleRate) noexcept
{
    const Shape cut = digital (highShelf (hz, q, -std::abs (db)), hz, sampleRate);
    return db > 0.0 ? inverted (cut, sampleRate) : cut;
}
inline Shape eqLowpass (double hz, double q, double sampleRate) noexcept { return digital ({ hz, q, 1.0, 0.0, 0.0, 0.0 }, hz, sampleRate); }

// High-pass: numerator c (1 - 1/z)^2. The three free numbers are spent on the slope far
// below the corner, the gain at the corner (q) and the gain at half the rate; the
// condition at the corner is a quadratic equation in c.
inline Shape eqHighpass (double hz, double q, double sampleRate) noexcept
{
    const double f = std::min (hz, 0.49 * sampleRate), w = 2.0 * kPi * f / sampleRate, sine = std::sin (0.5 * w), s = sine * sine;
    const double top = analogueGain ({ f, q, 0.0, 0.0, 1.0, 0.0 }, 0.5 * sampleRate), k = 0.5 * w * w + 2.0 / top;
    const double a = 16.0 * s * s / (q * q) - w * w * w * w * (1.0 - s) - 16.0 * s / (top * top), b = 16.0 * k * (1.0 - s) * s, c = -16.0 * (1.0 - s) * s;
    const double root = -2.0 * c / (b + std::sqrt (std::max (0.0, b * b - 4.0 * a * c)));
    const double g = 0.5 * w * std::sqrt (top);
    return { std::atan (g) * sampleRate / kPi, 2.0 * g / (top * (2.0 / root - k)), 0.0, 0.0, top, 0.0 };
}

// One moving section that costs nothing while it is flat.
class EqSection
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; filter_.prepare (sampleRate); reset(); }
    void reset() noexcept { filter_.reset(); asleep_ = true; left_ = 0; }
    void aimBell (double hz, double q, double db, int samples) noexcept      { aim (db, samples, [=, this] (double x) { return bell (hz, q, x, fs_); }); }
    void aimLowShelf (double hz, double q, double db, int samples) noexcept  { aim (db, samples, [=, this] (double x) { return eqLowShelf (hz, q, x, fs_); }); }
    void aimHighShelf (double hz, double q, double db, int samples) noexcept { aim (db, samples, [=, this] (double x) { return eqHighShelf (hz, q, x, fs_); }); }
    double process (double x) noexcept
    {
        if (asleep_) return x;
        const double y = filter_.process (x);
        if (left_ > 0 && --left_ == 0) reset();         // arrived at 0 dB, where it changes nothing
        return y;
    }

private:
    template <typename Make>
    void aim (double db, int samples, Make&& make) noexcept
    {
        const bool level = std::abs (db) < 1.0e-4;
        if (level && (asleep_ || samples <= 0)) { reset(); return; }
        const Shape s = make (level ? 0.0 : db);
        if (asleep_ && samples > 0) filter_.aim ({ s.hz, s.q, 1.0, 1.0, 1.0, 0.0 }, 0);  // wakes up as a wire
        filter_.aim (s, samples);
        asleep_ = false; left_ = level ? samples : 0;
    }
    SweptFilter filter_;
    double fs_ = 48000.0;
    bool asleep_ = true;
    int left_ = 0;                                      // samples until it may sleep again
};

// --- slopes ---------------------------------------------------------------------------
// One pole, low-pass or high-pass, corner and gain at half the rate as in the analogue
// original. Moves in a straight line like SweptFilter.
class SweptPole
{
public:
    void reset() noexcept { s_ = 0.0; left_ = 0; }
    void aim (double hz, bool highpass, double sampleRate, int samples) noexcept
    {
        const double half = 0.5 * sampleRate, f = std::min (hz, 0.98 * half), u = highpass ? f / half : half / f;
        const double top2 = 1.0 / (1.0 + u * u);           // squared gain at half the rate
        const double g = std::tan (kPi * f / sampleRate) * std::sqrt (std::max (std::abs (1.0 - 2.0 * top2), 1.0e-6));
        const Set to { g / (1.0 + g), highpass ? 0.0 : 1.0, std::sqrt (top2) };
        if (samples <= 0) { now_ = to; left_ = 0; return; }
        const double t = 1.0 / samples;
        step_ = { (to.k - now_.k) * t, (to.low - now_.low) * t, (to.high - now_.high) * t };
        goal_ = to; left_ = samples;
    }
    double process (double x) noexcept
    {
        if (left_ > 0) { if (--left_ == 0) now_ = goal_; else { now_.k += step_.k; now_.low += step_.low; now_.high += step_.high; } }
        const double v = (x - s_) * now_.k, low = v + s_;
        s_ = low + v;
        return now_.low * low + now_.high * (x - low);
    }

private:
    struct Set { double k = 0.1, low = 1.0, high = 0.0; };
    Set now_, step_, goal_;
    double s_ = 0.0;
    int left_ = 0;
};

// High-pass or low-pass of order 0 (a wire) to 4.
class Cut
{
public:
    void prepare (double sampleRate, bool highpass) noexcept { fs_ = sampleRate; highpass_ = highpass; for (auto& f : pairs_) f.prepare (sampleRate); pole_.reset(); }
    void reset() noexcept { for (auto& f : pairs_) f.reset(); pole_.reset(); }
    // Butterworth: all poles on a circle.
    void aim (int order, double hz, int samples) noexcept
    {
        order_ = order;
        if (order & 1) pole_.aim (hz, highpass_, fs_, samples);
        constexpr double third = 1.0, fourth[2] { 0.541196, 1.306563 };
        for (int k = 0; k < order / 2; ++k) pairs_[(size_t) k].aim (shape (hz, order == 2 ? 0.7071068 : (order == 3 ? third : fourth[k])), samples);
    }
    // Two poles with a Q of its own.
    void aimPair (bool on, double hz, double q, int samples) noexcept { order_ = on ? 2 : 0; if (on) pairs_[0].aim (shape (hz, q), samples); }
    double process (double x) noexcept
    {
        if (order_ & 1) x = pole_.process (x);
        for (int k = 0; k < order_ / 2; ++k) x = pairs_[(size_t) k].process (x);
        return x;
    }

private:
    Shape shape (double hz, double q) const noexcept { return highpass_ ? eqHighpass (hz, q, fs_) : eqLowpass (hz, q, fs_); }
    std::array<SweptFilter, 2> pairs_;
    SweptPole pole_;
    double fs_ = 48000.0;
    int order_ = 0;
    bool highpass_ = false;
};

// Two copies of a filter, one heard and one waiting. A new choice starts the waiting one
// and crosses over, so that a switch does not click. A choice made in the middle of a
// crossing waits for its end.
template <typename Filter>
class Relay
{
public:
    template <typename Prepare>
    void prepare (double sampleRate, double ms, Prepare&& prepare) { step_ = 1000.0 / (ms * sampleRate); for (auto& f : filters_) prepare (f); }
    void reset() noexcept { for (auto& f : filters_) f.reset(); mix_ = 1.0; }
    // Once per control tick. aim (filter, choice, samples) sets one copy; samples is 0 for
    // a copy that has just started.
    template <typename Aim>
    void choose (int wanted, int samples, Aim&& aim) noexcept
    {
        int first = samples;
        if (samples <= 0) { choice_[now_] = wanted; mix_ = 1.0; }
        else if (mix_ >= 1.0 && choice_[now_] != wanted) { now_ ^= 1; choice_[now_] = wanted; filters_[(size_t) now_].reset(); mix_ = 0.0; first = 0; }
        aim (filters_[(size_t) now_], choice_[now_], first);
        if (mix_ < 1.0) aim (filters_[(size_t) (now_ ^ 1)], choice_[now_ ^ 1], samples);
    }
    double process (double x) noexcept
    {
        const double y = filters_[(size_t) now_].process (x);
        if (mix_ >= 1.0) return y;
        const double old = filters_[(size_t) (now_ ^ 1)].process (x), t = mix_;
        mix_ += step_;
        return old + (y - old) * t * t * (3.0 - 2.0 * t);
    }

private:
    std::array<Filter, 2> filters_;
    double mix_ = 1.0, step_ = 1.0;
    int choice_[2] { 0, 0 }, now_ = 0;
};
} // namespace mr::filter
