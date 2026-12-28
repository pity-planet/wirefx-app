#pragma once
// Elementary parts of the capture pedals: a stereo memory with interpolation, a window
// curve, an onset detector, a pulse counter and the mix law. How a pedal captures,
// chooses, reads, layers and feeds back is its own affair and stands in its own file.

#include "../delay/EchoBlock.h"

#include <cstdint>
#include <type_traits>

namespace mr::grain
{
using dsp::kPi;
using delay::EchoBlock;
using delay::Glide;
using delay::kLongestTail;
using delay::loopLimit;
using delay::choiceParam;
using delay::decibelParam;
using delay::hertzParam;
using delay::levelParam;
using delay::mixParam;
using delay::noteParam;
using delay::percentParam;
using delay::switchParam;
using delay::timeParam;

struct Pair
{
    double l = 0.0, r = 0.0;
    double mid() const noexcept  { return 0.5 * (l + r); }
    double peak() const noexcept { return std::max (std::abs (l), std::abs (r)); }
    Pair& operator+= (Pair b) noexcept { l += b.l; r += b.r; return *this; }
};
inline Pair operator+ (Pair a, Pair b) noexcept   { return { a.l + b.l, a.r + b.r }; }
inline Pair operator* (Pair a, double g) noexcept { return { a.l * g, a.r * g }; }
inline Pair blend (Pair a, Pair b, double t) noexcept { return a * (1.0 - t) + b * t; }
inline Pair limit (Pair a) noexcept               { return { loopLimit (a.l), loopLimit (a.r) }; }
// Constant power, 0 dB in the middle.
inline Pair panned (Pair a, double pan) noexcept
{
    if (pan == 0.0) return a;
    const double t = 0.25 * kPi * (1.0 + pan);
    return { a.l * 1.41421356 * std::cos (t), a.r * 1.41421356 * std::sin (t) };
}

// Rising half of a cosine, 0..1 over 0..1. rise (x) + rise (1 - x) = 1.
struct Rise
{
    std::array<double, 514> v;
    Rise() { for (int i = 0; i < 514; ++i) v[(size_t) i] = 0.5 - 0.5 * std::cos (kPi * std::min (i, 512) / 512.0); }
    double operator() (double x) const noexcept
    {
        if (! (x > 0.0)) return 0.0;
        if (x >= 1.0) return 1.0;
        const double p = x * 512.0; const int i = (int) p;
        return v[(size_t) i] + (p - i) * (v[(size_t) i + 1] - v[(size_t) i]);
    }
};
inline const Rise rise;

// Endless stereo recording of which the last seconds are kept. Places are counted in
// samples from reset(), so they stay valid while the recording goes on. What was not
// recorded, or is too old, reads as silence. `thrifty` stores high rates at 44.1 to 48 kHz.
template <typename T>
class Memory
{
public:
    void prepare (double fs, double seconds, bool thrifty = false)
    {
        stride_ = thrifty && fs > 100000.0 ? 4 : (thrifty && fs > 64000.0 ? 2 : 1);
        size_ = (int64_t) (seconds * fs / stride_) + 64;
        data_.assign ((size_t) (2 * size_), T (0));
        for (auto& g : guard_) g.lowpass (fs, 0.42 * fs / stride_, 0.7071);
        step_ = 1.0 / (0.003 * fs);
        reset();
    }
    void reset() noexcept { w_ = base_ = 0; skip_ = 0; gate_ = 0.0; for (auto& g : guard_) g.reset(); }

    double now() const noexcept    { return (double) (w_ * stride_ + skip_); }
    double margin() const noexcept { return 4.0 * stride_; }                          // least distance behind now()
    double oldest() const noexcept { return (double) (first() * stride_); }

    // Closing fades to silence in 3 ms and then stops, opening fades in: no step stays in the memory.
    void record (Pair x, bool open) noexcept
    {
        gate_ = open ? std::min (1.0, gate_ + step_) : std::max (0.0, gate_ - step_);
        if (gate_ == 0.0) return;
        if (gate_ < 1.0) x = x * rise (gate_);
        if (stride_ > 1)
        {
            x = { guard_[0].process (x.l), guard_[1].process (x.r) };
            if (++skip_ < stride_) return;
            skip_ = 0;
        }
        const auto i = (size_t) (w_ - base_);
        data_[2 * i] = code (x.l); data_[2 * i + 1] = code (x.r);
        if (++w_ - base_ >= size_) base_ += size_;
    }
    // Changes what was recorded. Only for memories that are not thrifty.
    void overwrite (double place, Pair x, double keep) noexcept
    {
        const auto i = (int64_t) std::floor (place);
        if (i < first() || i >= w_) return;
        const size_t k = index (i);
        data_[2 * k] = code (keep * plain (data_[2 * k]) + x.l); data_[2 * k + 1] = code (keep * plain (data_[2 * k + 1]) + x.r);
    }
    Pair exact (int64_t i) const noexcept
    {
        if (i < first() || i >= w_) return {};
        const size_t k = index (i);
        return { plain (data_[2 * k]), plain (data_[2 * k + 1]) };
    }
    // Four-point, third-order Hermite.
    Pair read (double place) const noexcept
    {
        const double p = stride_ == 1 ? place : place / stride_, whole = std::floor (p), f = p - whole;
        const auto i = (int64_t) whole;
        if (i - 1 >= first() && i + 2 < w_)
            if (const size_t k = index (i - 1); k + 3 < (size_t) size_)
            {
                const T* d = &data_[2 * k];
                return { curve (plain (d[0]), plain (d[2]), plain (d[4]), plain (d[6]), f), curve (plain (d[1]), plain (d[3]), plain (d[5]), plain (d[7]), f) };
            }
        const Pair a = exact (i - 1), b = exact (i), c = exact (i + 1), d = exact (i + 2);
        return { curve (a.l, b.l, c.l, d.l, f), curve (a.r, b.r, c.r, d.r, f) };
    }

private:
    static constexpr bool kShort = std::is_same_v<T, int16_t>;
    static T code (double x) noexcept
    {
        if constexpr (kShort) return (T) std::lround (std::clamp (x * 16384.0, -32767.0, 32767.0)); // 6 dB above full scale
        else return (T) x;
    }
    static double plain (T x) noexcept { if constexpr (kShort) return x * (1.0 / 16384.0); else return x; }
    static double curve (double a, double b, double c, double d, double f) noexcept
    {
        const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * d, c3 = 0.5 * (d - a) + 1.5 * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    int64_t first() const noexcept { return std::max<int64_t> (0, w_ - size_ + 8); }
    size_t index (int64_t i) const noexcept { const int64_t k = i - base_; return (size_t) (k < 0 ? k + size_ : k); }

    std::vector<T> data_ = std::vector<T> (128, T (0));
    int64_t size_ = 64, w_ = 0, base_ = 0;
    int stride_ = 1, skip_ = 0;
    double gate_ = 0.0, step_ = 1.0;
    std::array<dsp::Biquad, 2> guard_;
};

// Finds the start of notes: a fast level meter runs away from a slow one.
class Onset
{
public:
    void prepare (double fs) noexcept { fs_ = fs; fast_.prepare (fs); slow_.prepare (fs); fast_.set (0.5, 25.0); slow_.set (35.0, 220.0); set (0.5); }
    void reset() noexcept             { fast_.reset(); slow_.reset(); wait_ = 0; armed_ = true; }
    void set (double sens) noexcept   { floor_ = dsp::dbToGain (-22.0 - 38.0 * sens); ratio_ = 2.4 - 1.0 * sens; }
    bool step (Pair x) noexcept
    {
        const double p = x.peak(), f = fast_.process (p), s = slow_.process (p);
        if (wait_ > 0) --wait_;
        if (! armed_) { if (wait_ == 0 && f < 1.2 * s) armed_ = true; return false; }
        if (f < floor_ || f < ratio_ * s) return false;
        armed_ = false; wait_ = (int) (0.07 * fs_);
        return true;
    }
    double level() const noexcept  { return fast_.value(); }
    bool sounding() const noexcept { return fast_.value() > floor_; }

private:
    double fs_ = 48000.0, floor_ = 0.01, ratio_ = 1.9;
    int wait_ = 0;
    bool armed_ = true;
    dsp::Envelope fast_, slow_;
};

// True once per interval, which may change at any time.
class Pulse
{
public:
    void reset (double first = 0.0) noexcept { left_ = first; }
    bool step (double interval) noexcept
    {
        left_ = std::min (left_, interval) - 1.0;
        if (left_ > 0.0) return false;
        left_ += std::max (1.0, interval);
        return true;
    }

private:
    double left_ = 0.0;
};

class Dice
{
public:
    explicit Dice (uint32_t seed) noexcept : noise_ (seed), seed_ (seed) {}
    void reset() noexcept        { noise_ = dsp::Noise (seed_); }
    double unit() noexcept       { return 0.5 + 0.5 * noise_.next(); }
    double both() noexcept       { return noise_.next(); }
    int pick (int n) noexcept    { return std::clamp ((int) (unit() * n), 0, n - 1); }
    bool chance (double p) noexcept { return unit() < p; }

private:
    dsp::Noise noise_;
    uint32_t seed_;
};

// Dry and wet, both at 0 dB in the middle, and the output level.
class Mixer
{
public:
    void prepare (double fs) noexcept { for (auto* g : { &dry_, &wet_ }) g->prepare (fs, 10.0); }
    void set (double mix, double db, double trim, bool now) noexcept
    {
        const double g = dsp::dbToGain (db);
        dry_.to (g * delay::dryGain (mix), now); wet_.to (g * trim * delay::wetGain (mix), now);
    }
    void mix (float& l, float& r, Pair wet, double dryPart = 1.0) noexcept
    {
        const double d = dry_.next() * dryPart, w = wet_.next();
        const Pair v = limit (wet * w);
        l = (float) (d * l + v.l); r = (float) (d * r + v.r);
    }

private:
    Glide dry_, wet_;
};

inline double semitones (double st) noexcept { return std::exp2 (st / 12.0); }

template <typename T>
void addGrain (Registry& r, EffectInfo info)
{
    info.category = "Grain";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}
} // namespace mr::grain
