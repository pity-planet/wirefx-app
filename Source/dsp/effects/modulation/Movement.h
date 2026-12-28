#pragma once
// Parts of the behavioural blocks from the studio tremolo to the still detune:
// dials in real units, pan law, fade-in, waves, random movement, tuned sections
// and a pair of signals a quarter of a cycle apart.

#include "Modulation.h"
#include "Voices.h"

namespace mr::modulation::movement
{
inline ParamSpec dial (const char* id, const char* name, Unit unit, float min, float max, float def, float skew = 1.0f, bool sync = false)
{
    ParamSpec p { id, name, unit, min, max, def, skew };
    p.tempoSync = sync;
    return p;
}
inline ParamSpec toggle (const char* id, const char* name, bool def) { return { id, name, Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f }; }

// How often a sound goes round a loop until it is 60 dB down.
inline double turnsToSilence (double loopGain) noexcept { return loopGain > 0.01 ? 3.0 / -std::log10 (std::min (loopGain, 0.99)) : 0.0; }

inline double centsToRatio (double cents) noexcept { return std::exp2 (cents / 1200.0); }

// --- places and fades --------------------------------------------------------------
// -1 is left, 1 is right. The two powers always add up to the same; in the middle
// each side has a gain of one.
struct Place
{
    explicit Place (double where) noexcept
    {
        const double a = 0.25 * kPi * (1.0 + where), root2 = 1.4142135623730951;
        left = root2 * std::cos (a); right = root2 * std::sin (a);
    }
    double left, right;
};

// Dry and wet at the same loudness whatever the share, for a wet path whose phase
// moves: their powers add up, not their voltages.
struct EvenBlend
{
    explicit EvenBlend (double percentWet) noexcept
    {
        const Blend b (percentWet);
        const double even = 1.0 / std::hypot (b.dry, b.wet);
        dry = b.dry * even; wet = b.wet * even;
    }
    double dry, wet;
};

// Lets an effect in after its trigger: 90 % of it is there after the rise time.
class FadeIn
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; fall_ = std::exp (-1.0 / (0.03 * sampleRate)); set (0.0); }
    void set (double seconds) noexcept { slow_ = seconds > 0.002; keep_ = std::exp (-std::log (10.0) / (std::max (seconds, 0.002) * fs_)); }
    void reset (bool on) noexcept { v_ = on && ! slow_ ? 1.0 : 0.0; }
    double next (bool on) noexcept { return v_ = on ? 1.0 - (1.0 - v_) * keep_ : v_ * fall_; }
private:
    double fs_ = 48000.0, keep_ = 0.0, fall_ = 0.0, v_ = 0.0;
    bool slow_ = false;
};

// --- waves --------------------------------------------------------------------------
// A triangle that is cut off at the top more and more until it is a square whose
// edges take 3 ms from end to end (1.8 ms from 10 to 90 %), whatever the speed.
class Steepener
{
public:
    void prepare (double sampleRate) noexcept { share_.seconds (sampleRate, 0.015); gain_.seconds (sampleRate, 0.015); }
    void set (double share, double hz) noexcept
    {
        wantedShare_ = std::clamp (share, 0.0, 1.0);
        wantedGain_ = std::pow (std::max (1.0, 2.0 / (0.003 * 4.0 * std::max (hz, 1.0e-3))), wantedShare_ * std::sqrt (wantedShare_));
    }
    void reset() noexcept { share_.snap (wantedShare_); gain_.snap (wantedGain_); }
    // Once per sample: a new speed or shape bends the wave, it does not break it.
    double next (double phase) noexcept
    {
        const double v = std::clamp (gain_.next (wantedGain_) * triangle (phase), -1.0, 1.0);
        return v + share_.next (wantedShare_) * (std::sin (0.5 * kPi * v) - v); // corners rounded along with the slope
    }
private:
    Lag share_, gain_;
    double wantedShare_ = 0.0, wantedGain_ = 1.0;
};

// Oscillator of the warped vibe. 0 is a triangle. Below, the wave leans over and
// hangs low: a long bowed rise and a quick drop. Above, it is driven past its ends
// and folds back, off centre, so that the turns of one sweep are all different.
inline double warped (double phase, double warp) noexcept
{
    if (warp <= 0.0)
    {
        double q = phase + 0.25; q -= std::floor (q);
        const double top = 0.5 - 0.42 * warp, v = q < top ? q / top : (1.0 - q) / (1.0 - top);
        return 2.0 * (warp == 0.0 ? v : std::pow (v, 1.0 - 1.5 * warp)) - 1.0;
    }
    double t = 0.25 * (triangle (phase) * (1.0 + 2.4 * warp) + 0.35 * warp + 1.0);
    t -= std::floor (t);
    return 1.0 - std::abs (4.0 * t - 2.0);
}

// Square wave between -1 and 1 without the partials that would fold: its edges are
// spread over four samples with the integral of a cubic B-spline. `step` is cycles
// per sample, at most an eighth.
inline double smoothEdge (double u) noexcept // 0 to 1 while u goes from -2 to 2 samples
{
    const double a = -std::abs (u);
    double s = 0.0;
    if (a > -1.0)      s = 0.5 + a * (2.0 / 3.0 - a * a * (1.0 / 3.0 + 0.125 * a));
    else if (a > -2.0) { const double b = 2.0 + a, bb = b * b; s = bb * bb / 24.0; }
    return u > 0.0 ? 1.0 - s : s;
}
inline double softSquare (double phase, double step) noexcept
{
    return 2.0 * (smoothEdge (phase / step) - smoothEdge ((phase - 0.5) / step) + smoothEdge ((phase - 1.0) / step)) - 1.0;
}

// --- random movement -------------------------------------------------------------------
// White noise behind two equal low-passes: a slow walk around zero, 1 rms.
class SlowNoise
{
public:
    void prepare (double sampleRate, double hz, uint32_t seed) noexcept
    {
        k_ = 1.0 - std::exp (-2.0 * kPi * hz / sampleRate);
        gain_ = std::sqrt (6.0 * sampleRate / (kPi * hz));
        seed_ = seed;
        reset();
    }
    void reset() noexcept { noise_ = dsp::Noise (seed_); a_ = b_ = 0.0; }
    double next() noexcept { a_ += k_ * (noise_.next() - a_); b_ += k_ * (a_ - b_); return gain_ * b_; }
private:
    double k_ = 1.0, gain_ = 1.0, a_ = 0.0, b_ = 0.0;
    uint32_t seed_ = 1;
    dsp::Noise noise_;
};

// A turning part of a machine: a sine whose phase strays a little all the time.
class Wheel
{
public:
    void set (double sampleRate, double hz) noexcept { const double a = 2.0 * kPi * hz / sampleRate; turnC_ = std::cos (a); turnS_ = std::sin (a); }
    void reset (double phase) noexcept { c_ = std::cos (2.0 * kPi * phase); s_ = std::sin (2.0 * kPi * phase); }
    double next (double stray) noexcept
    {
        const double c = c_ * turnC_ - s_ * turnS_, s = c_ * turnS_ + s_ * turnC_;
        const double x = c - stray * s, y = s + stray * c, fix = 1.5 - 0.5 * (x * x + y * y);
        c_ = fix * x; s_ = fix * y;
        return s_;
    }
private:
    double turnC_ = 1.0, turnS_ = 0.0, c_ = 1.0, s_ = 0.0;
};

// A reading position that does not slide but jumps: the old place fades out while the
// new one fades in. For delays that must not bend the pitch.
class Jump
{
public:
    void prepare (double sampleRate, double milliseconds) noexcept { length_ = std::max (1, (int) (0.001 * milliseconds * sampleRate)); }
    void snap (double delay) noexcept { now_ = old_ = delay; left_ = 0; }
    bool busy() const noexcept { return left_ > 0; }
    double now() const noexcept { return now_; }
    void to (double delay) noexcept { old_ = now_; now_ = delay; left_ = length_; }
    // The place may drift on by a little between two jumps.
    void drift (double by) noexcept { now_ += by; }
    // `read` gets a delay; two unrelated sounds keep their power.
    template <typename Read>
    double next (Read&& read) const noexcept
    {
        if (left_ == 0) return read (now_);
        const double a = 0.5 * kPi * left_ / length_;
        return std::cos (a) * read (now_) + std::sin (a) * read (old_);
    }
    void advance() noexcept { if (left_ > 0) --left_; }
private:
    int length_ = 960, left_ = 0;
    double now_ = 0.0, old_ = 0.0;
};

// --- filters ------------------------------------------------------------------------------
// Two-pole section seen as a straight line in its input, so that a loop around
// several of them can be solved without a delay. The band-pass has a gain of one at
// its centre: x - band is a notch, x - 2 * band an all-pass.
struct Tuned
{
    struct Tuning
    {
        Tuning() = default;
        Tuning (double tangent, double q) noexcept : g (tangent), k (1.0 / q), d (1.0 / (1.0 + g * (g + k))) {}
        double g = 0.1, k = 1.0, d = 1.0;
    };
    static double tangent (double fs, double hz) noexcept { return std::tan (kPi * std::clamp (hz, 1.0, 0.49 * fs) / fs); }

    void reset() noexcept { s1 = s2 = 0.0; }
    double slope (const Tuning& t) const noexcept  { return t.k * t.g * t.d; }
    double offset (const Tuning& t) const noexcept { return t.k * (s1 - t.g * t.d * ((t.g + t.k) * s1 + s2)); }
    double band (const Tuning& t, double x) noexcept
    {
        const double hp = (x - (t.g + t.k) * s1 - s2) * t.d, bp = t.g * hp + s1, lp = t.g * bp + s2;
        s1 = t.g * hp + bp + 1.0e-30; s2 = t.g * bp + lp;
        return t.k * bp;
    }
    double s1 = 0.0, s2 = 0.0;
};

// Two copies of a signal a quarter of a cycle apart: an elliptic half-band filter in
// its all-pass form, turned by a quarter of the sample rate, passes positive
// frequencies only. Seven sections per branch keep the image 70 dB down from 20 Hz to
// 20 Hz below half of a sample rate of 48 kHz.
class Quadrature
{
public:
    struct Pair { double i, q; }; // for a sine: i leads q by 90 degrees

    Quadrature()
    {
        constexpr double transition = 20.0 / 48000.0;
        double k = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0); k *= k;
        const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
        const double nome = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        constexpr int order = 2 * kCoefs + 1;
        for (int n = 0; n < kCoefs; ++n)
        {
            double num = 0.0, den = 0.5;
            for (int m = 0; m < 10; ++m)
            {
                const double sign = (m & 1) != 0 ? -1.0 : 1.0;
                num += sign * std::pow (nome, m * (m + 1)) * std::sin ((2 * m + 1) * (n + 1) * kPi / order);
                if (m > 0) den += sign * std::pow (nome, m * m) * std::cos (2 * m * (n + 1) * kPi / order);
            }
            const double w = num * std::pow (nome, 0.25) / den, ww = w * w, x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
            c_[(size_t) n] = (1.0 - x) / (1.0 + x);
        }
    }
    void reset() noexcept { x1_.fill (0.0); x2_.fill (0.0); y1_.fill (0.0); y2_.fill (0.0); late_ = 0.0; }
    Pair process (double x) noexcept
    {
        double a = x, b = late_;
        late_ = x;
        for (size_t n = 0; n < kCoefs; n += 2) { a = section (n, a); b = section (n + 1, b); }
        return { a, b };
    }
private:
    static constexpr int kCoefs = 14;
    double section (size_t n, double x) noexcept
    {
        const double y = c_[n] * (x + y2_[n]) - x2_[n] + 1.0e-30;
        x2_[n] = x1_[n]; x1_[n] = x; y2_[n] = y1_[n]; y1_[n] = y;
        return y;
    }
    std::array<double, kCoefs> c_ {}, x1_ {}, x2_ {}, y1_ {}, y2_ {};
    double late_ = 0.0;
};

// Removes the constant part, such as the difference tone of a carrier in unison.
class Blocker
{
public:
    void prepare (double sampleRate, double hz = 12.0) noexcept { f_.set (sampleRate, hz); reset(); }
    void reset() noexcept { f_.reset(); }
    double process (double x) noexcept { return f_.high (x); }
private:
    dsp::OnePole f_;
};
} // namespace mr::modulation::movement
