#pragma once
// Small parts every block of this family may need: supply rails, pot tapers,
// parameter descriptions, detectors and step clocks.
// How they fit together is described in Docs/filter-engine.md.

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <cassert>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace mr::filter
{
using dsp::kPi;
constexpr double kVt = 0.02585;             // thermal voltage near 27 C, as in core/Circuit.h
constexpr int    kTick = 16;                // samples between two looks at the controls

// --- arithmetic ---------------------------------------------------------------------
// tanh (x) and its slope.
struct TanhSlope { double y, dy; };
inline TanhSlope tanhSlope (double x) noexcept { const double y = std::tanh (x); return { y, 1.0 - y * y }; }

// Supply rails of an op-amp output: a straight line up to `limit - knee`, then a
// parabola that comes to rest at `limit`. Exactly transparent below the knee.
struct Rail
{
    double limit = 8.0, knee = 0.6;
    double open() const noexcept { return limit - knee; }
    double operator() (double x) const noexcept
    {
        const double a = x < 0.0 ? -x : x, over = a - (limit - knee);
        if (over <= 0.0) return x;
        const double y = over < 2.0 * knee ? a - over * over / (4.0 * knee) : limit;
        return x < 0.0 ? -y : y;
    }
    double slope (double x) const noexcept
    {
        const double over = std::abs (x) - (limit - knee);
        return over <= 0.0 ? 1.0 : (over < 2.0 * knee ? 1.0 - over / (2.0 * knee) : 0.0);
    }
};

// Seconds until two poles at hz have fallen by 60 dB. Below a Q of one half they part, and
// the slower one counts.
inline double ringSeconds (double hz, double q) noexcept
{
    const double z = 0.5 / std::max (q, 1.0e-3), decay = z <= 1.0 ? z : 1.0 / (z + std::sqrt (z * z - 1.0));
    return 6.9078 / (2.0 * kPi * std::max (hz, 1.0) * decay);
}
// The same for a bell: a boost rings longer than its Q says, a cut shorter.
inline double bellSeconds (double hz, double q, double db) noexcept { return ringSeconds (hz, q * std::pow (10.0, db / 40.0)); }

inline double parallel (double a, double b) noexcept { return a * b / (a + b); }
// a at t = 0, b at t = 1, equal ratios in between.
inline double blendLog (double a, double b, double t) noexcept { return a * std::pow (b / a, t); }
// Three points of a knob: low end, middle, high end; equal ratios in each half.
inline double threePointLog (double low, double middle, double high, double t) noexcept
{
    return t < 0.5 ? blendLog (low, middle, 2.0 * t) : blendLog (middle, high, 2.0 * t - 1.0);
}

// --- pots -----------------------------------------------------------------------------
enum class Track { linear, audio, softS };
// Fraction of the track at a travel of 0 to 1.
inline double trackFraction (Track track, double t) noexcept
{
    t = std::clamp (t, 0.0, 1.0);
    switch (track)
    {
        case Track::audio:  return t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5); // two straight pieces, 15 % in the middle
        case Track::softS:  return 0.35 * t + 0.65 * t * t * (3.0 - 2.0 * t);
        case Track::linear: break;
    }
    return t;
}

// Place of a treadle, 0 to 1, whose travel can be narrowed or turned round: the ends in percent.
inline double limitedTravel (double position, double min, double max) noexcept { return (min + (max - min) * position) / 100.0; }

// --- describing parameters ----------------------------------------------------------------
// Skew that puts the geometric mean of a range in the middle of the knob.
inline float middleSkew (double min, double max, double middle) { return (float) (std::log (0.5) / std::log ((middle - min) / (max - min))); }
inline float logSkew (double min, double max)                   { return middleSkew (min, max, std::sqrt (min * max)); }

inline ParamSpec knob (std::string id, std::string name, float def)
{
    return { std::move (id), std::move (name), Unit::none, 0.0f, 10.0f, def, 1.0f, {}, false };
}
inline ParamSpec percent (std::string id, std::string name, float def)
{
    return { std::move (id), std::move (name), Unit::percent, 0.0f, 100.0f, def, 1.0f, {}, false };
}
inline ParamSpec decibels (std::string id, std::string name, float min, float max, float def)
{
    return { std::move (id), std::move (name), Unit::decibel, min, max, def, 1.0f, {}, false };
}
inline ParamSpec logDial (std::string id, std::string name, Unit unit, float min, float max, float def, bool tempoSync = false)
{
    return { std::move (id), std::move (name), unit, min, max, def, logSkew (min, max), {}, tempoSync };
}
inline ParamSpec choice (std::string id, std::string name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { std::move (id), std::move (name), Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices), false };
}
inline ParamSpec toggle (std::string id, std::string name, bool def)
{
    return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f, 1.0f, {}, false };
}

// Registers a block whose constructor takes its EffectInfo.
template <typename T>
void addBlock (Registry& r, const EffectInfo& info)
{
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// --- detectors and clocks -------------------------------------------------------------------
// Level of a signal: peaks go up in `attack`, down in `release`; ripple-free enough
// to move a rate or a frequency. In the units of the input.
class Follower
{
public:
    void prepare (double sampleRate, double attackMs, double releaseMs) noexcept
    {
        up_ = 1.0 - std::exp (-1000.0 / (attackMs * sampleRate));
        down_ = 1.0 - std::exp (-1000.0 / (releaseMs * sampleRate));
    }
    void reset() noexcept { peak_ = value_ = 0.0; }
    double process (double x) noexcept
    {
        const double a = std::abs (x);
        peak_ += (a > peak_ ? 1.0 : down_) * (a - peak_);
        value_ += (peak_ > value_ ? up_ : down_) * (peak_ - value_);
        return value_;
    }
    double value() const noexcept { return value_; }
private:
    double up_ = 1.0, down_ = 1.0, peak_ = 0.0, value_ = 0.0;
};

// Counts steps at a rate in hertz. The rate may change at any time without losing
// the position inside the step.
class StepClock
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept                     { phase_ = 0.0; }
    void setRate (double hz) noexcept         { inc_ = hz / fs_; }
    double phase() const noexcept             { return phase_; }
    // Moves on by n samples; true when a new step begins on the way.
    bool advance (int n = 1) noexcept
    {
        phase_ += inc_ * n;
        if (phase_ < 1.0) return false;
        phase_ -= std::floor (phase_);
        return true;
    }
private:
    double fs_ = 48000.0, phase_ = 0.0, inc_ = 0.0;
};
} // namespace mr::filter
