#pragma once
// What moves a filter and what is moved: detectors, one-shot sweeps, and a two-pole
// filter that can sing. All of it can be tried out alone.

#include "Swept.h"

namespace mr::filter
{
// One value that follows a switch or a jump in a few milliseconds.
struct Ease
{
    double value = 0.0;
    double toward (double goal, double ms, double callsPerSecond, bool jump) noexcept
    {
        value += jump || ms <= 0.0 ? goal - value : (1.0 - std::exp (-1000.0 / (ms * callsPerSecond))) * (goal - value);
        if (std::abs (goal - value) < 1.0e-6 * (1.0 + std::abs (goal))) value = goal;
        return value;
    }
};

// Low-pass, band-pass and high-pass shares of one filter; a new choice crosses over.
struct Outputs
{
    Ease low, band, high;
    void choose (int which, double callsPerSecond, bool jump) noexcept   // 0 low-pass, 1 band-pass, 2 high-pass
    {
        low.toward (which == 0 ? 1.0 : 0.0, 4.0, callsPerSecond, jump);
        band.toward (which == 1 ? 1.0 : 0.0, 4.0, callsPerSecond, jump);
        high.toward (which == 2 ? 1.0 : 0.0, 4.0, callsPerSecond, jump);
    }
};

// Peak level: up at once, down by 1 / e in `decay`, and a glide of `attack` behind it
// that takes the corners off. In the units of the input. The top of a wave lies between
// two samples; a parabola through three of them finds it, or the level would flutter
// with the distance between wave and samples and fold harmonics into the filter.
class PickDetector
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { peak_ = value_ = before_ = last_ = 0.0; }
    void set (double attackMs, double decayMs) noexcept
    {
        glide_ = 1.0 - std::exp (-1000.0 / (attackMs * fs_));
        keep_ = std::exp (-1000.0 / (decayMs * fs_));
    }
    double process (double x) noexcept
    {
        const double now = std::abs (x);
        double top = now;
        if (last_ > now && last_ >= before_)
        {
            const double lean = before_ - now;
            top = last_ + 0.125 * lean * lean / (2.0 * last_ - before_ - now);
        }
        before_ = last_; last_ = now;
        peak_ = std::max (top, peak_ * keep_);
        value_ += glide_ * (peak_ - value_);
        return value_;
    }
    double value() const noexcept { return value_; }

private:
    double fs_ = 48000.0, glide_ = 1.0, keep_ = 0.0, peak_ = 0.0, value_ = 0.0, before_ = 0.0, last_ = 0.0;
};

// Root of the mean square over the last ten milliseconds, both sides together. Works in
// portions of one control tick; call portion() once for every tick.
class PowerWindow
{
public:
    void prepare (double sampleRate, double ms) { energy_.assign ((size_t) std::max (1.0, std::round (0.001 * ms * sampleRate / kTick)), 0.0); reset(); }
    void reset() noexcept { std::fill (energy_.begin(), energy_.end(), 0.0); now_ = 0.0; at_ = 0; }
    void add (const double* l, const double* r, int n) noexcept { for (int i = 0; i < n; ++i) now_ += 0.5 * (l[i] * l[i] + r[i] * r[i]); }
    double portion() noexcept
    {
        energy_[at_] = now_; now_ = 0.0;
        at_ = (at_ + 1) % energy_.size();
        double sum = 0.0;
        for (double e : energy_) sum += e;              // added up anew: no drift
        return std::sqrt (sum / ((double) energy_.size() * kTick));
    }

private:
    std::vector<double> energy_ = std::vector<double> (1, 0.0);
    double now_ = 0.0;
    size_t at_ = 0;
};

// Says when a note begins: the level has doubled within ten milliseconds. The follower
// falls by 1 / e in 40 ms, slowly enough to bridge the waves of a low E string, and 30 ms have to pass
// between two notes.
class OnsetDetector
{
public:
    static constexpr double kRise = 2.0, kWindowMs = 10.0, kHoldMs = 30.0, kFloor = 1.0e-3;  // -60 dBFS
    void prepare (double sampleRate)
    {
        glide_ = 1.0 - std::exp (-1000.0 / (1.0 * sampleRate)); fall_ = std::exp (-1000.0 / (40.0 * sampleRate));
        past_.assign ((size_t) std::max (2.0, std::round (0.001 * kWindowMs * sampleRate / kTick)), 0.0);
        hold_ = (int) std::lround (0.001 * kHoldMs * sampleRate / kTick);
        reset();
    }
    void reset() noexcept { std::fill (past_.begin(), past_.end(), 0.0); peak_ = level_ = 0.0; at_ = 0; since_ = hold_; }
    void add (const double* l, const double* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            peak_ = std::max (std::max (std::abs (l[i]), std::abs (r[i])), peak_ * fall_);
            level_ += glide_ * (peak_ - level_);
        }
    }
    // Once per control tick; true when a note has begun.
    bool portion() noexcept
    {
        double lowest = level_;
        for (double p : past_) lowest = std::min (lowest, p);
        past_[at_] = level_; at_ = (at_ + 1) % past_.size();
        if (since_ < hold_) { ++since_; return false; }
        if (level_ < kFloor || level_ < kRise * lowest) return false;
        since_ = 0;
        return true;
    }

private:
    double glide_ = 1.0, fall_ = 0.0, peak_ = 0.0, level_ = 0.0;
    std::vector<double> past_ = std::vector<double> (2, 0.0);
    size_t at_ = 0;
    int hold_ = 0, since_ = 0;
};

// Two poles whose damping can go below nothing. The integrators are straight; the part
// of the band signal that undoes the damping passes a tanh:
//
//     high = x - low - 2 band + (2 - damping) limit tanh (band / limit)
//
// Small signals meet a Q of 1 / damping. Louder ones get less of the regeneration, so
// the resonance gives way, and with a damping below zero the filter settles into a
// steady tone. Trapezoidal rule; one unknown per sample, found by Newton's method.
class SingingFilter
{
public:
    struct Out { double low, band, high; };
    void reset() noexcept { a_ = b_ = band_ = 0.0; }
    // g = tan (pi hz / fs)
    Out process (double x, double g, double damping, double limit) noexcept
    {
        const double c = 1.0 + g * g + 2.0 * g, e = g * (2.0 - damping), rest = g * (x - b_) + a_;
        double v = band_, back = 0.0;
        for (int turn = 0; turn < 20; ++turn)
        {
            const TanhSlope t = tanhSlope (v / limit);
            back = limit * t.y;
            const double step = (rest + e * back - c * v) / (c - e * t.dy);  // the slope is never below 1
            v += step;
            if (std::abs (step) < 1.0e-8 * limit) { back += t.dy * step; break; }
        }
        band_ = v;
        const double low = g * v + b_, high = x - low - 2.0 * v + (2.0 - damping) * back;
        a_ = 2.0 * v - a_; b_ = low + g * v;
        return { low, v, high };
    }

private:
    double a_ = 0.0, b_ = 0.0, band_ = 0.0;
};
} // namespace mr::filter
