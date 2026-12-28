#pragma once
// Elementary parts of the boutique echoes: a random oscillator, a saturation curve that needs
// little oversampling, a short all-pass. Every echo has a structure of its own in its own file.

#include "Lines.h"
#include "Stage.h"

namespace mr::delay::boutique
{
// A hand that never rests: smooth ways between random places, each of a length of its own.
// Two with different seeds have nothing to do with each other. About one rms before the depth.
class Wander
{
public:
    explicit Wander (uint32_t seed) noexcept : seed_ (seed) {}
    void prepare (double fs, double turnsPerSecond) noexcept { fs_ = fs; hz_ = turnsPerSecond; depth_.prepare (fs / kStep, 60.0); clear(); }
    void clear() noexcept { noise_ = dsp::Noise (seed_); from_ = to_ = value_ = slope_ = pace_ = 0.0; at_ = 1.0; count_ = 0; }
    void set (double depth, bool now) noexcept { depth_.to (depth, now); }
    double next() noexcept
    {
        if (--count_ < 0)
        {
            count_ = kStep - 1;
            if ((at_ += pace_) >= 1.0)
            {
                at_ = std::min (at_ - 1.0, 0.999);
                from_ = to_; to_ = 1.9 * noise_.next();
                pace_ = hz_ * (1.0 + 0.45 * noise_.next()) * kStep / fs_;
            }
            const double t = at_, ease = t * t * t * (t * (6.0 * t - 15.0) + 10.0);
            slope_ = (depth_.next() * (from_ + ease * (to_ - from_)) - value_) / kStep;
        }
        return value_ += slope_;
    }

private:
    static constexpr int kStep = 16;
    uint32_t seed_;
    double fs_ = 48000.0, hz_ = 1.0, from_ = 0.0, to_ = 0.0, at_ = 1.0, pace_ = 0.0, value_ = 0.0, slope_ = 0.0;
    int count_ = 0;
    Glide depth_;
    dsp::Noise noise_;
};

// x / sqrt (1 + x^2), as its mean over the way from the last sample to this one. That mean
// has a closed form, (x + a) / (F (x) + F (a)) with F = sqrt (1 + x^2), so what would fold back is
// mostly gone before any oversampling. Slope one, never beyond one, half a sample late.
inline double bent (double x) noexcept { return x / std::sqrt (1.0 + x * x); }
class Round
{
public:
    void clear() noexcept { a_ = 0.0; f_ = 1.0; }
    double process (double x) noexcept
    {
        const double f = std::sqrt (1.0 + x * x), y = (x + a_) / (f + f_);
        a_ = x; f_ = f;
        return y;
    }
    // Off the middle: even harmonics. What `lean` alone would give is taken away.
    double process (double x, double lean) noexcept { return process (x + lean) - bent (lean); }

private:
    double a_ = 0.0, f_ = 1.0;
};

// Schroeder all-pass on a short line; `sway` moves its length.
class Pass
{
public:
    void prepare (double samples, double gain, double room = 0.0) { most_ = std::max (2, (int) samples); n_ = most_; g_ = gain; line_.prepare (most_ + (int) room + 8); }
    void length (double samples) noexcept { n_ = std::clamp ((int) samples, 2, most_); }
    void clear() noexcept { line_.reset(); }
    double process (double x) noexcept              { return turn (x, line_.tap (n_ - 1)); }
    double process (double x, double sway) noexcept { return turn (x, line_.read (n_ - 1 + sway)); }
    double tap (double share) const noexcept        { return line_.tap ((int) (share * n_)); }

private:
    double turn (double x, double d) noexcept
    {
        const double v = x - g_ * d;
        line_.push (std::abs (v) < 1.0e-18 ? 0.0 : v);
        return d + g_ * v;
    }
    dsp::DelayLine line_;
    int n_ = 2, most_ = 2;
    double g_ = 0.6;
};
inline double quiet (double x) noexcept { return std::abs (x) < 1.0e-18 ? 0.0 : x; }

inline ParamSpec semitoneParam (const char* id, const char* name, double min, double max, double def) { return { id, name, Unit::semitones, (float) min, (float) max, (float) def }; }
inline ParamSpec secondsParam (const char* id, const char* name, double min, double max, double def) { return { id, name, Unit::seconds, (float) min, (float) max, (float) def, 0.4f }; }
} // namespace mr::delay::boutique
