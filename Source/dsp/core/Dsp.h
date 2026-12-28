#pragma once
// Building blocks shared by the effects. prepare() may allocate; nothing else does.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mr::dsp
{
constexpr double kPi = 3.14159265358979323846;

inline double dbToGain (double db) noexcept   { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double gain) noexcept { return 20.0 * std::log10 (std::max (gain, 1.0e-9)); }
inline double lerp (double a, double b, double t) noexcept { return a + (b - a) * t; }

// Exponential glide towards a target; `ms` is the time to cover 63 %.
class Smoother
{
public:
    void prepare (double sampleRate, double ms) noexcept { coef_ = ms <= 0.0 ? 1.0 : 1.0 - std::exp (-1000.0 / (ms * sampleRate)); }
    void set (double target) noexcept  { target_ = target; }
    void snap (double value) noexcept  { target_ = value_ = value; }
    double next() noexcept             { value_ += coef_ * (target_ - value_); return value_; }
    double value() const noexcept      { return value_; }
    double target() const noexcept     { return target_; }
    bool moving() const noexcept       { return std::abs (target_ - value_) > 1.0e-6 * (1.0 + std::abs (target_)); }

private:
    double coef_ = 1.0, value_ = 0.0, target_ = 0.0;
};

// Second-order section, transposed direct form II. Bilinear designs.
class Biquad
{
public:
    void reset() noexcept { z1_ = z2_ = 0.0; }
    double process (double x) noexcept
    {
        const double y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

    void bypass() noexcept { b0_ = 1.0; b1_ = b2_ = a1_ = a2_ = 0.0; }
    void lowpass  (double fs, double f, double q) noexcept { const P p (fs, f, q); set ((1 - p.c) / 2, 1 - p.c, (1 - p.c) / 2, 1 + p.a, -2 * p.c, 1 - p.a); }
    void highpass (double fs, double f, double q) noexcept { const P p (fs, f, q); set ((1 + p.c) / 2, -(1 + p.c), (1 + p.c) / 2, 1 + p.a, -2 * p.c, 1 - p.a); }
    void bandpass (double fs, double f, double q) noexcept { const P p (fs, f, q); set (p.a, 0, -p.a, 1 + p.a, -2 * p.c, 1 - p.a); }
    void notch    (double fs, double f, double q) noexcept { const P p (fs, f, q); set (1, -2 * p.c, 1, 1 + p.a, -2 * p.c, 1 - p.a); }
    void allpass  (double fs, double f, double q) noexcept { const P p (fs, f, q); set (1 - p.a, -2 * p.c, 1 + p.a, 1 + p.a, -2 * p.c, 1 - p.a); }
    void peak (double fs, double f, double q, double db) noexcept
    {
        const P p (fs, f, q); const double g = std::pow (10.0, db / 40.0);
        set (1 + p.a * g, -2 * p.c, 1 - p.a * g, 1 + p.a / g, -2 * p.c, 1 - p.a / g);
    }
    void lowShelf  (double fs, double f, double q, double db) noexcept { shelf (fs, f, q, db, 1.0); }
    void highShelf (double fs, double f, double q, double db) noexcept { shelf (fs, f, q, db, -1.0); }

    double magnitude (double fs, double f) const noexcept
    {
        const double w = 2.0 * kPi * f / fs, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        return std::hypot (b0_ + b1_ * c1 + b2_ * c2, b1_ * s1 + b2_ * s2) / std::hypot (1.0 + a1_ * c1 + a2_ * c2, a1_ * s1 + a2_ * s2);
    }

private:
    struct P
    {
        P (double fs, double f, double q) noexcept
        {
            const double w = 2.0 * kPi * std::clamp (f, 1.0, fs * 0.49) / fs;
            c = std::cos (w); a = std::sin (w) / (2.0 * std::max (q, 0.01));
        }
        double c, a;
    };
    void set (double b0, double b1, double b2, double a0, double a1, double a2) noexcept { b0_ = b0 / a0; b1_ = b1 / a0; b2_ = b2 / a0; a1_ = a1 / a0; a2_ = a2 / a0; }
    void shelf (double fs, double f, double q, double db, double s) noexcept
    {
        const P p (fs, f, q); const double g = std::pow (10.0, db / 40.0), r = 2.0 * std::sqrt (g) * p.a, c = s * p.c;
        set (g * ((g + 1) - (g - 1) * c + r), s * 2 * g * ((g - 1) - (g + 1) * c), g * ((g + 1) - (g - 1) * c - r),
             (g + 1) + (g - 1) * c + r, s * -2 * ((g - 1) + (g + 1) * c), (g + 1) + (g - 1) * c - r);
    }
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

// First-order low-pass / high-pass pair, stable under fast modulation.
class OnePole
{
public:
    void reset() noexcept { s_ = 0.0; }
    void set (double fs, double f) noexcept { const double g = std::tan (kPi * std::clamp (f, 0.01, fs * 0.49) / fs); k_ = g / (1.0 + g); }
    double low (double x) noexcept          { const double v = (x - s_) * k_, y = v + s_; s_ = y + v; return y; }
    double high (double x) noexcept         { return x - low (x); }
    double allpass (double x) noexcept      { return 2.0 * low (x) - x; } // -1 at high frequencies, +1 at DC
private:
    double k_ = 1.0, s_ = 0.0;
};

// Two-pole state-variable filter. The cutoff may change every sample.
class Svf
{
public:
    struct Out { double low, band, high; };
    void reset() noexcept { s1_ = s2_ = 0.0; }
    void set (double fs, double f, double q) noexcept
    {
        g_ = std::tan (kPi * std::clamp (f, 1.0, fs * 0.49) / fs); k_ = 1.0 / std::max (q, 0.05);
        d_ = 1.0 / (1.0 + g_ * (g_ + k_));
    }
    Out process (double x) noexcept
    {
        const double hp = (x - (g_ + k_) * s1_ - s2_) * d_, bp = g_ * hp + s1_, lp = g_ * bp + s2_;
        s1_ = g_ * hp + bp; s2_ = g_ * bp + lp;
        return { lp, bp, hp };
    }
private:
    double g_ = 0.1, k_ = 1.0, d_ = 1.0, s1_ = 0.0, s2_ = 0.0;
};

class DelayLine
{
public:
    void prepare (int maxDelaySamples) { size_t n = 4; while ((int) n < maxDelaySamples + 8) n <<= 1; data_.assign (n, 0.0f); mask_ = n - 1; w_ = 0; }
    void reset() noexcept              { std::fill (data_.begin(), data_.end(), 0.0f); }
    void push (double x) noexcept      { w_ = (w_ + 1) & mask_; data_[w_] = (float) x; }
    int  maxDelay() const noexcept     { return (int) data_.size() - 8; }

    // Delay 0 is the sample pushed last.
    double tap (int delay) const noexcept { return data_[(w_ - (size_t) delay) & mask_]; }
    double readLinear (double delay) const noexcept
    {
        const int i = (int) delay; const double f = delay - i;
        return tap (i) + f * (tap (i + 1) - tap (i));
    }
    // Four-point, third-order Hermite. Needs a delay of at least one sample.
    double read (double delay) const noexcept
    {
        const double d = std::clamp (delay, 1.0, (double) maxDelay());
        const int i = (int) d; const double f = d - i;
        const double a = tap (i - 1), b = tap (i), c = tap (i + 1), e = tap (i + 2);
        const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * e, c3 = 0.5 * (e - a) + 1.5 * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    std::vector<float> data_ = std::vector<float> (4, 0.0f);
    size_t mask_ = 3, w_ = 0;
};

class Noise
{
public:
    explicit Noise (uint32_t seed = 0x9E3779B9u) noexcept : s_ (seed ? seed : 1u) {}
    double next() noexcept { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return (double) s_ / 2147483648.0 - 1.0; } // -1..1
private:
    uint32_t s_;
};

class Lfo
{
public:
    enum class Shape { sine, triangle, square, rampUp, rampDown, sampleHold, drift };
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset (double phase = 0.0) noexcept  { phase_ = phase; held_ = next_ = 0.0; }
    void setRate (double hz) noexcept         { inc_ = hz / fs_; }
    void setShape (Shape s) noexcept          { shape_ = s; }
    double phase() const noexcept             { return phase_; }
    // -1..1. `offset` in cycles reads the same oscillator at another phase.
    double at (double offset = 0.0) const noexcept
    {
        double p = phase_ + offset; p -= std::floor (p);
        switch (shape_)
        {
            case Shape::sine:       return std::sin (2.0 * kPi * p);
            case Shape::triangle:   return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
            case Shape::square:     return p < 0.5 ? 1.0 : -1.0;
            case Shape::rampUp:     return 2.0 * p - 1.0;
            case Shape::rampDown:   return 1.0 - 2.0 * p;
            case Shape::sampleHold: return held_;
            case Shape::drift:      return held_ + (next_ - held_) * (0.5 - 0.5 * std::cos (kPi * p));
        }
        return 0.0;
    }
    void advance() noexcept { phase_ += inc_; if (phase_ >= 1.0) { phase_ -= std::floor (phase_); held_ = next_; next_ = noise_.next(); } }
    double next() noexcept  { const double v = at(); advance(); return v; }
private:
    double fs_ = 48000.0, phase_ = 0.0, inc_ = 0.0, held_ = 0.0, next_ = 0.0;
    Shape shape_ = Shape::sine;
    Noise noise_;
};

class Envelope
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; set (5.0, 100.0); reset(); }
    void reset() noexcept { e_ = 0.0; }
    void set (double attackMs, double releaseMs) noexcept
    {
        a_ = 1.0 - std::exp (-1000.0 / (std::max (attackMs, 0.01) * fs_));
        r_ = 1.0 - std::exp (-1000.0 / (std::max (releaseMs, 0.01) * fs_));
    }
    double process (double level) noexcept { e_ += (level > e_ ? a_ : r_) * (level - e_); return e_; }
    double value() const noexcept          { return e_; }
private:
    double fs_ = 48000.0, a_ = 1.0, r_ = 1.0, e_ = 0.0;
};

// Two-times resampler built from two all-pass chains (elliptic half-band).
// Very low delay, which matters more here than linear phase.
template <int NumCoefs>
class HalfBand
{
public:
    // `transition` is the width of the transition band relative to the high rate.
    explicit HalfBand (double transition)
    {
        double k = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0); k *= k;
        const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = 2 * NumCoefs + 1;
        for (int i = 0; i < NumCoefs; ++i)
        {
            double num = 0.0, den = 0.5;
            for (int m = 0; m < 12; ++m)
            {
                const double s = (m & 1) ? -1.0 : 1.0;
                num += s * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * (i + 1) * kPi / order);
                if (m > 0) den += s * std::pow (q, m * m) * std::cos (2 * m * (i + 1) * kPi / order);
            }
            const double w = num * std::pow (q, 0.25) / den, ww = w * w;
            const double x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            c_[(size_t) i] = (1.0 - x) / (1.0 + x);
        }
        reset();
    }
    void reset() noexcept { x_.fill (0.0); y_.fill (0.0); }
    void up (double in, double& first, double& second) noexcept { first = second = in; run (first, second); }
    double down (double first, double second) noexcept          { double a = second, b = first; run (a, b); return 0.5 * (a + b); }

private:
    void run (double& even, double& odd) noexcept
    {
        for (int i = 0; i < NumCoefs; ++i)
        {
            double& s = (i & 1) ? odd : even; const size_t n = (size_t) i;
            const double y = c_[n] * (s - y_[n]) + x_[n];
            x_[n] = s; y_[n] = y + 1.0e-25; s = y;
        }
    }
    std::array<double, NumCoefs> c_, x_, y_;
};

// Runs a per-sample function at 1, 2, 4 or 8 times the host rate.
class Oversampler
{
public:
    void setFactor (int factor) noexcept { stages_ = factor >= 8 ? 3 : (factor >= 4 ? 2 : (factor >= 2 ? 1 : 0)); }
    int  factor() const noexcept         { return 1 << stages_; }
    void reset() noexcept                { u1_.reset(); d1_.reset(); u2_.reset(); d2_.reset(); u3_.reset(); d3_.reset(); }

    template <typename Fn>
    double process (double x, Fn&& fn) noexcept
    {
        if (stages_ == 0) return fn (x);
        double a[2], b[4], c[8];
        u1_.up (x, a[0], a[1]);
        if (stages_ == 1) { a[0] = fn (a[0]); a[1] = fn (a[1]); return d1_.down (a[0], a[1]); }
        u2_.up (a[0], b[0], b[1]); u2_.up (a[1], b[2], b[3]);
        if (stages_ == 2) { for (double& v : b) v = fn (v); }
        else
        {
            for (int i = 0; i < 4; ++i) u3_.up (b[i], c[2 * i], c[2 * i + 1]);
            for (double& v : c) v = fn (v);
            for (int i = 0; i < 4; ++i) b[i] = d3_.down (c[2 * i], c[2 * i + 1]);
        }
        a[0] = d2_.down (b[0], b[1]); a[1] = d2_.down (b[2], b[3]);
        return d1_.down (a[0], a[1]);
    }

private:
    int stages_ = 1;
    HalfBand<12> u1_ { 0.02 }, d1_ { 0.02 };
    HalfBand<5>  u2_ { 0.13 }, d2_ { 0.13 };
    HalfBand<4>  u3_ { 0.18 }, d3_ { 0.18 };
};
} // namespace mr::dsp
