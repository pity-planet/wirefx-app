#pragma once
// Elementary parts only: the frame that holds parameters, a curve, a dice, a switch that
// changes in silence. How a machine wobbles, compresses and breaks stands in its own file.

#include "../delay/EchoBlock.h"

namespace mr::texture
{
using delay::EchoBlock;
using delay::Glide;
using delay::choiceParam;
using delay::decibelParam;
using delay::hertzParam;
using delay::loopLimit;
using delay::noteMs;
using delay::noteParam;
using delay::percentParam;
using delay::switchParam;
using delay::timeParam;
using dsp::kPi;

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Texture";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// Odd, slope one at zero, reaches 1 with slope zero at 3.
inline double soft (double x) noexcept
{
    x = std::clamp (x, -3.0, 3.0);
    const double s = x * x;
    return x * (27.0 + s) / (27.0 + 9.0 * s);
}
inline double between (double lo, double hi, double t) noexcept { return lo * std::pow (hi / lo, t); }
inline double pole (double hz, double fs) noexcept { return 1.0 - std::exp (-2.0 * kPi * hz / fs); }
inline double wrap (double p) noexcept { return p - std::floor (p); }
// A rate on a dial, or the note next to it.
inline double noteHz (int note, double hz, double bpm, double lo, double hi) noexcept { return note > 0 ? 1000.0 / noteMs (note, bpm, 1000.0 / hi, 1000.0 / lo) : hz; }

// The next accident of a series with `perSecond` of them on average.
class Dice
{
public:
    explicit Dice (uint32_t seed) noexcept : seed_ (seed), noise_ (seed) {}
    void prepare (double fs) noexcept { dt_ = 1.0 / fs; clear(); }
    void clear() noexcept { noise_ = dsp::Noise (seed_); heap_ = 0.0; draw(); }
    double unit() noexcept { return 0.5 + 0.5 * noise_.next(); } // 0..1
    double both() noexcept { return noise_.next(); }             // -1..1
    bool next (double perSecond) noexcept
    {
        heap_ += perSecond * dt_;
        if (heap_ < limit_) return false;
        heap_ = 0.0; draw();
        return true;
    }

private:
    void draw() noexcept { limit_ = -std::log (std::max (1.0e-6, unit())); }
    uint32_t seed_;
    dsp::Noise noise_;
    double dt_ = 1.0 / 48000.0, heap_ = 0.0, limit_ = 1.0;
};

// For a setting that cannot glide: the sound goes down, the setting changes, the sound comes back.
class Swap
{
public:
    void prepare (double fs, double ms = 6.0) noexcept { step_ = 1000.0 / (ms * fs); }
    void to (int which, bool now) noexcept { want_ = which; if (now) { is_ = which; gain_ = 1.0; } }
    int is() const noexcept { return is_; }
    double gain() const noexcept { return gain_; }
    bool next() noexcept // true: it has just changed
    {
        if (want_ == is_) { gain_ = std::min (1.0, gain_ + step_); return false; }
        gain_ -= step_;
        if (gain_ > 0.0) return false;
        gain_ = 0.0; is_ = want_;
        return true;
    }

private:
    int want_ = 0, is_ = 0;
    double gain_ = 1.0, step_ = 0.01;
};
} // namespace mr::texture
