#pragma once
// Parts of the blocks without a published circuit: pulses, filters for a wet signal,
// a crossover, delayed voices, and changing over between two routings. They live in a
// namespace of their own, because Movement.h has parts of the same names.

#include "Modulation.h"

namespace mr::modulation::parts
{
// --- parameter lists ---------------------------------------------------------------
inline ParamSpec timeSeconds (const char* id, const char* name, float min, float max, float def, float skew = 1.0f) { ParamSpec p { id, name, Unit::seconds, min, max, def, skew }; p.tempoSync = true; return p; }
inline ParamSpec timeMs (const char* id, const char* name, float max, float def)                          { ParamSpec p { id, name, Unit::milliseconds, 0.0f, max, def }; p.tempoSync = true; return p; }
inline ParamSpec percentRange (const char* id, const char* name, float min, float max, float def)                      { return { id, name, Unit::percent, min, max, def }; }
inline ParamSpec onOff (const char* id, const char* name, bool def)                                             { return { id, name, Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f }; }
inline ParamSpec waveform (const char* id, const char* name, int def)                                           { return choice (id, name, { "Triangle", "Sine" }, def); }

// --- waves -----------------------------------------------------------------------------
inline double wrap (double p) noexcept { return p - std::floor (p); }
// Bends the turn so that its first half takes `duty` of the time.
inline double bend (double p, double duty) noexcept { return p < duty ? 0.5 * p / duty : 0.5 + 0.5 * (p - duty) / (1.0 - duty); }

// Triangle or sine by a switch, which turns one into the other within some 50 ms: a delay
// that jumped would click.
class Waver
{
public:
    void prepare (double sampleRate) noexcept { lag_.seconds (sampleRate, 0.015); }
    void snap (int wave) noexcept { lag_.snap (wave); mix_ = wave; }
    void step (int wave) noexcept { mix_ = lag_.next (wave); if (std::abs (mix_ - wave) < 1.0e-6) mix_ = wave; }
    double operator() (double p) const noexcept { return mix_ == 0.0 ? triangle (p) : (mix_ == 1.0 ? sine (p) : dsp::lerp (triangle (p), sine (p), mix_)); }
private:
    Lag lag_;
    double mix_ = 0.0;
};

// Two equal lags one after the other: no jump and no corner in what comes out.
class Edge
{
public:
    // A step takes `seconds` from 10 to 90 %.
    void rise (double sampleRate, double seconds) noexcept { k_ = 1.0 - std::exp (-3.3579 / (seconds * sampleRate)); }
    void snap (double v) noexcept   { a_ = b_ = v; }
    double next (double x) noexcept { a_ += k_ * (x - a_); return b_ += k_ * (a_ - b_); }
private:
    double k_ = 1.0, a_ = 0.0, b_ = 0.0;
};

// Smooth random movement between -1 and 1 that turns about `hz` times a second.
class Wander
{
public:
    void prepare (double sampleRate, uint32_t seed) noexcept { fs_ = sampleRate; seed_ = seed; reset(); }
    void reset() noexcept { noise_ = dsp::Noise (seed_); from_ = 0.0; to_ = noise_.next(); p_ = 0.0; }
    double next (double hz) noexcept
    {
        p_ += 2.0 * hz / fs_;
        if (p_ >= 1.0) { p_ -= std::floor (p_); from_ = to_; to_ = noise_.next(); }
        return from_ + (to_ - from_) * p_ * p_ * (3.0 - 2.0 * p_);
    }
private:
    dsp::Noise noise_;
    double fs_ = 48000.0, from_ = 0.0, to_ = 0.0, p_ = 0.0;
    uint32_t seed_ = 1;
};

// --- levels ------------------------------------------------------------------------------
// Dry and wet at equal level in the middle, with the same power everywhere.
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
// The same without a boost in the middle, for a wet signal in phase with the dry one.
struct Fade { explicit Fade (double percentWet) noexcept : dry (1.0 - 0.01 * percentWet), wet (0.01 * percentWet) {} double dry, wet; };

// Changes a routing in silence: 4 ms down, over, 4 ms up.
class Changeover
{
public:
    void prepare (double sampleRate) noexcept { step_ = 1.0 / (0.004 * sampleRate); }
    void snap (int which) noexcept { now_ = which; gain_ = 1.0; }
    // True in the sample in which now() has changed.
    bool step (int wanted) noexcept
    {
        gain_ = std::clamp (gain_ + (wanted != now_ ? -step_ : step_), 0.0, 1.0);
        if (wanted == now_ || gain_ > 0.0) return false;
        now_ = wanted;
        return true;
    }
    int now() const noexcept     { return now_; }
    double gain() const noexcept { return gain_ * gain_ * (3.0 - 2.0 * gain_); }
private:
    double step_ = 1.0, gain_ = 1.0;
    int now_ = 0;
};

// --- filters --------------------------------------------------------------------------------
// Low cut and high cut of a wet signal, 12 dB per octave. At their ends, 20 Hz and 20 kHz,
// they are out of the way, and they come and go without a click.
class WetBand
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; for (auto& s : share_) s.seconds (sampleRate, 0.01); reset(); }
    void reset() noexcept { low_.reset(); high_.reset(); for (size_t i = 0; i < 2; ++i) share_[i].snap (wanted_[i]); }
    void set (double lowHz, double highHz) noexcept
    {
        wanted_[0] = std::clamp ((lowHz - 20.0) / 5.0, 0.0, 1.0); wanted_[1] = std::clamp ((20000.0 - highHz) / 1000.0, 0.0, 1.0);
        low_.set (fs_, lowHz, 0.7071); high_.set (fs_, highHz, 0.7071);
    }
    double process (double x) noexcept
    {
        x += share_[0].next (wanted_[0]) * (low_.process (x).high - x);
        return x + share_[1].next (wanted_[1]) * (high_.process (x).low - x);
    }
private:
    dsp::Svf low_, high_;
    std::array<Lag, 2> share_;
    std::array<double, 2> wanted_ {};
    double fs_ = 48000.0;
};

// Treble shelf of second order around `hz`, where half of the decibels are reached. Built
// on integrators, so the gain may move: with A squared as its gain it is A A high +
// A band / Q + low of a filter whose corner lies A to the half above `hz`.
class TrebleShelf
{
public:
    void reset() noexcept { f_.reset(); }
    void set (double sampleRate, double hz, double db) noexcept
    {
        const double a = std::pow (10.0, db / 40.0);
        high_ = a * a; band_ = a / kQ;
        f_.set (sampleRate, hz * std::sqrt (a), kQ);
    }
    double process (double x) noexcept { const auto o = f_.process (x); return high_ * o.high + band_ * o.band + o.low; }
private:
    static constexpr double kQ = 0.70710678;
    dsp::Svf f_;
    double high_ = 1.0, band_ = 1.0 / kQ;
};

// Two filters of fourth order whose sum is flat. The frequency may move.
class BandSplit
{
public:
    struct Bands { double low, high; };
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { both_.reset(); low_.reset(); high_.reset(); }
    void set (double hz) noexcept { for (auto* f : { &both_, &low_, &high_ }) f->set (fs_, hz, 0.70710678); }
    Bands process (double x) noexcept { const auto o = both_.process (x); return { low_.process (o.low).low, high_.process (o.high).high }; }
private:
    dsp::Svf both_, low_, high_;
    double fs_ = 48000.0;
};

// First-order damping in a feedback path: everything below one corner and above
// another gets quieter by the given gains. A straight line in its input, so that a
// loop without delay can be solved around it.
class Damping
{
public:
    void prepare (double sampleRate, double lowHz, double highHz) noexcept { low_ = share (sampleRate, lowHz); high_ = share (sampleRate, highHz); reset(); }
    void reset() noexcept { a_ = b_ = 0.0; }
    void set (double lowGain, double highGain) noexcept { bass_ = 1.0 - lowGain; top_ = 1.0 - highGain; }
    double slope() const noexcept  { return first() * second(); }
    double offset() const noexcept { return second() * (-bass_ * (1.0 - low_) * a_) + top_ * (1.0 - high_) * b_; }
    double process (double x) noexcept
    {
        const double v = (x - a_) * low_, p = v + a_;
        a_ = p + v;
        x -= bass_ * p;                          // less of the low-passed part
        const double w = (x - b_) * high_, q = w + b_;
        b_ = q + w;
        return x - top_ * (x - q);               // less of the high-passed part
    }
private:
    static double share (double fs, double hz) noexcept { const double g = std::tan (kPi * std::min (hz, 0.45 * fs) / fs); return g / (1.0 + g); }
    double first() const noexcept  { return 1.0 - bass_ * low_; }
    double second() const noexcept { return 1.0 - top_ * (1.0 - high_); }
    double low_ = 0.0, high_ = 1.0, bass_ = 0.0, top_ = 0.0, a_ = 0.0, b_ = 0.0;
};

// --- delayed voices ------------------------------------------------------------------------------
// Whole width of a chorus sweep at full depth. It narrows as the oscillator gets
// faster, so that the detuning stays musical: 3 to 40 cents over the range of the rate.
inline double chorusWidthMs (double hz, double depth) noexcept { return 7.0 * depth / (1.0 + hz / 1.2); }

// Shortest delay and sweep of a voice. Turning their dials slides both together, within
// about 0.2 s, so neither the delay nor its average jumps.
class Sway
{
public:
    void prepare (double sampleRate) noexcept { rest_.seconds (sampleRate, 0.06); half_.seconds (sampleRate, 0.06); }
    void set (double shortestMs, double widthMs) noexcept { shortest_ = shortestMs; width_ = 0.5 * widthMs; }
    void snap() noexcept { rest_.snap (shortest_); half_.snap (width_); }
    void step() noexcept { rest_.next (shortest_); half_.next (width_); }
    double at (double wave) const noexcept { return rest_.value() + half_.value() * (1.0 + wave); } // -1..1 to milliseconds
private:
    Lag rest_, half_;
    double shortest_ = 0.0, width_ = 0.0;
};
} // namespace mr::modulation::parts
