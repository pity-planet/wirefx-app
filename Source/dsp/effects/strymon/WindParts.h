#pragma once
// What the twelve machines of Twelve Winds (TwelveWinds.cpp) are told and what more than one of them needs.
#include "Tremolos.h"

namespace mr::strymon
{
struct Wind
{
    double travel = 0.5, hz = 1.0, depth = 0.5;              // Speed as a share of its travel and in Hz, Depth
    struct { int mode; double mix, tone; } chorus {};
    struct { int mode; double regen, manual, mix; } flanger {};
    struct { double horn, drive, slow, haste; bool fast, rear; } rotary {};
    struct { double shape, low, room; bool vibrato; } vibe {};
    struct { int mode, shape, spread; double regen, room; } phaser {};
    struct { int mode, shape, spread; double mid, sharp, dry; } filter {};
    struct { int one, two, shape, spread; double pedal; } formant {};
    struct { int type, pan; } vintage {};
    struct { int shape, beat[8]; bool pan; } pattern {};
    struct { int rise, shape; } swell {};
    struct { int bits, rate, filter; double vinyl, mix; } destroyer {};
    struct { int mode, shape; double shift, mix; } quadrature {};
};

class Machine
{
public:
    virtual ~Machine() = default;
    virtual void prepare (double fs) = 0;
    virtual void clear() noexcept = 0;
    virtual void aim (const Wind&, bool now) noexcept = 0;
    virtual void tick() noexcept = 0;                                            // every kGrid samples
    virtual void run (float* l, float* r, int n, int from) noexcept = 0;         // in place; from: where in the grid
};

// Same power wherever the dial stands.
struct Share { Glide dry, wet; void prepare (double fs) noexcept { dry.prepare (fs, 12.0); wet.prepare (fs, 12.0); } void aim (double m, bool now, double sign = 1.0) noexcept { dry.aim (std::cos (0.5 * kPi * m), now); wet.aim (sign * std::sin (0.5 * kPi * m), now); } void tick() noexcept { dry.tick(); wet.tick(); } };

// What goes into an empty memory comes up within 4 ms: the first sample would come out of it again as a click.
struct Rise { float g = 0.0f, step = 0.005f; void prepare (double fs) noexcept { step = (float) (1.0 / (0.004 * fs)); } void clear() noexcept { g = 0.0f; } float next() noexcept { if (g >= 1.0f) return 1.0f; g = std::min (1.0f, g + step); return g * g * (3.0f - 2.0f * g); } };

// A value that is worked out every kGrid samples and goes straight in between.
struct Between { double was = 0.0, is = 0.0; void go (double v) noexcept { was = is; is = v; } void snap (double v) noexcept { was = is = v; } double at (float f) const noexcept { return was + f * (is - was); } };

// The waves of the oscillator, -1..1, with a hand that keeps corners from clicking, and what a player's own loudness makes.
class Mover
{
public:
    enum Shape { sine, triangle, square, ramp, saw, random, envelope, inverse };
    void prepare (double fs) noexcept { fs_ = fs; clear(); }
    void clear() noexcept { turn_.reset(); for (auto& s : state_) s = 0.0; held_[0] = held_[1] = 0.0; follow_ = 0.0; noise_ = dsp::Noise (0x2545F491u); fresh_ = true; }
    void aim (double hz, Shape s) noexcept { turn_.rate (fs_, hz); shape_ = s; soft_ = 1.0 - std::exp (-kGrid / (0.0016 * fs_)); const double t = 0.35 * std::pow (0.02, std::clamp (std::log (hz / 0.1) / std::log (120.0), 0.0, 1.0)); fall_ = 1.0 - std::exp (-1.0 / (t * fs_)); rise_ = 1.0 - std::exp (-1.0 / (0.12 * t * fs_)); }
    bool listens() const noexcept { return shape_ >= envelope; }
    void hear (double x) noexcept { const double a = std::abs (x); follow_ += (a > follow_ ? rise_ : fall_) * (a - follow_); }
    double loud() const noexcept { return follow_; }
    // True: a new turn has begun.
    bool advance() noexcept { const bool wraps = turn_.advance (kGrid); if (wraps || fresh_) { if (fresh_) held_[1] = noise_.next(); held_[0] = held_[1]; held_[1] = noise_.next(); } fresh_ = false; return wraps; }
    double phase (double off = 0.0) const noexcept { return turn_.at (off); }
    static double shaped (Shape s, double p, double held) noexcept { switch (s) { case sine: return -std::cos (2.0 * kPi * p); case triangle: return tent (p); case square: return p < 0.5 ? 1.0 : -1.0; case ramp: return 2.0 * p - 1.0; case saw: return 1.0 - 2.0 * p; default: return held; } }
    // `sense`: how strongly the loudness counts.
    double at (size_t side, double off, double sense) noexcept
    {
        double v; if (listens()) { v = 2.0 * (1.0 - std::exp (-sense * follow_)) - 1.0; if (shape_ == inverse) v = -v; return state_[side] = v; }
        v = shaped (shape_, turn_.at (off), held_[side == 1 && off > 0.0 ? 1 : 0]); state_[side] += soft_ * (v - state_[side]); if (shape_ == sine || shape_ == triangle) state_[side] = v; return state_[side];
    }
private:
    double fs_ = 48000.0, soft_ = 1.0, rise_ = 0.1, fall_ = 0.1, follow_ = 0.0; Turn turn_; Shape shape_ = sine; std::array<double, 2> state_ {}, held_ {}; dsp::Noise noise_; bool fresh_ = true;
};

// Buckets that are handed on at every tick of a clock, and the clock itself changes its pace: what is in the row leaves it at the new
// pace, not at the one it came in with. The ticks fall where they fall between the samples.
class Buckets
{
public:
    static constexpr int kRow = 512;
    void prepare (double fs) { fs_ = fs; row_.assign (kRow, 0.0f); for (auto& f : in_) f.lowpass (fs, 8200.0, &f == &in_[0] ? 0.54 : 1.31); for (auto& f : out_) f.lowpass (fs, 7600.0, &f == &out_[0] ? 0.54 : 1.31); clear(); }
    void clear() noexcept { std::fill (row_.begin(), row_.end(), 0.0f); at_ = 0; clock_ = 0.0; last_ = 0.0; held_ = 0.0; for (auto& f : in_) f.reset(); for (auto& f : out_) f.reset(); }
    double run (double x, double seconds) noexcept
    {
        double v = x; for (auto& f : in_) v = f.process (v); v = std::clamp (v, -1.6, 1.6); v += 0.035 * v * v - 0.055 * v * v * v;      // a bucket is a little fuller on one side
        const double ticks = kRow / (seconds * fs_), was = clock_; clock_ += ticks; double sum = 0.0, from = 0.0;
        for (double t = 1.0; t <= clock_; t += 1.0) { const double when = (t - was) / ticks; sum += held_ * (when - from); from = when; held_ = row_[(size_t) at_]; row_[(size_t) at_] = (float) (last_ + when * (v - last_)); at_ = (at_ + 1) % kRow; }
        sum += held_ * (1.0 - from); clock_ -= std::floor (clock_); last_ = v; for (auto& f : out_) sum = f.process (sum); return sum;
    }
private:
    double fs_ = 48000.0, clock_ = 0.0, last_ = 0.0, held_ = 0.0; int at_ = 0; std::vector<float> row_; std::array<dsp::Biquad, 2> in_, out_;
};

// Bends, but never past `room`; straight at the start.
inline double bend (double x, double room) noexcept { const double u = x / room; return x / std::sqrt (1.0 + u * u); }
} // namespace mr::strymon
