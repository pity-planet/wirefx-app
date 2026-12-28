#pragma once
// What the twelve machines of Clock Tower (ClockTower.cpp) have in common: the dials they are given, the frame each one
// stands in, and the voice of the digital ones. How an echo is made is the business of every machine alone.
#include "Grit.h"
#include "Lines.h"
#include "Stage.h"
#include "Swell.h"
#include "Tape.h"

namespace mr::delay::tower
{
constexpr int kStrip = 32;                             // samples worked at a time
constexpr double kRoom = 2.56;                         // seconds of a line

struct Hands
{
    double seconds = 0.5, repeats = 0.4, filter = 0.0, grit = 0.0, speed = 0.3, depth = 0.0, smear = 0.0;    // 0 .. 1 but the time
    double ratio2 = 1.0, repeats2 = -1.0, wet = 0.5, wet2 = 0.5, blend = 0.5, sense = 0.5, release = 0.2, rise = 0.5, pace = 1.0, sweep = 0.5, q = 2.0, rate = 12000.0, bits = 12.0, lofi = 1.0, vinyl = 0.0, contour = 0.0;
    int pattern = 0, interval = 0, slice = 1, wave = 0, travel = 0, shape = 0; bool dynamics = false, parallel = false, gate = false, after = true, fast = false, twice = false, hold = false;
};

// One clock work. `run` adds nothing to the dry sound: it gives the wet one, already as loud as the Mix dial says.
class Work
{
public:
    virtual ~Work() = default;
    virtual void setup (double fs) = 0;
    virtual void clear() noexcept = 0;
    virtual void aim (const Hands&, bool now) noexcept = 0;
    virtual void run (const double (*in)[2], double (*out)[2], int n) noexcept = 0;
    virtual double tail() const noexcept = 0;
    virtual double takesAway() const noexcept { return 0.0; }      // dB, Duck
    virtual double opens() const noexcept { return 0.0; }          // dB and below, Repeat Dynamics
};

// Feedback of the digital machines: the end of the dial is almost for ever, Hold is.
inline double around (const Hands& h) noexcept { return h.hold ? 1.0 : 0.985 * h.repeats; }

// Grit. More and more of an overloaded input stage, then of what a poor converter adds: a signal that sinks into
// coarser steps, and a slope it can no longer follow. 0 is a wire. Soft sounds pass at the height they had, or the loop
// would run away; what the dial adds in loudness is put on behind the loop, see height().
class Dirt
{
public:
    Dirt() { over_.setFactor (2); }
    void prepare (double fs) noexcept { fs_ = fs; amount_.prepare (fs, 45.0); }
    void clear() noexcept { over_.reset(); hum_ = held_ = 0.0; }
    void set (double amount, bool now) noexcept { amount_.to (amount, now); if (now) height_ = lift (amount); }
    // How much louder the machine has to play to make up for it, in step with the dial.
    double height() const noexcept { return height_; }
    double process (double x) noexcept
    {
        const bool turns = amount_.moving(); const double a = amount_.next(); if (turns) height_ = lift (a); if (a <= 0.0 && ! turns) return x;
        const double push = pushOf (a), share = std::min (1.0, 8.0 * a), lean = 0.22 * a;
        double y = over_.process (x * push, [lean] (double v) { const double u = v + lean * v * v / (1.0 + std::abs (v)); return u / std::sqrt (1.0 + u * u); });
        // The follower: what moves faster than this is cut to a straight line.
        const double most = (0.9 - 0.82 * a) * 48000.0 / fs_; held_ += std::clamp (y - held_, -most, most); y = held_ / push;
        hum_ += 0.0007 * (y - hum_); y -= std::min (1.0, 4.0 * a) * hum_;
        return x + share * (y - x);
    }
private:
    static double lift (double a) noexcept { return std::pow (pushOf (a), 0.5 * std::sqrt (std::max (0.0, a))); }
    static double pushOf (double a) noexcept { return 1.0 + 22.0 * a * a; }
    dsp::Oversampler over_; Glide amount_; double fs_ = 48000.0, hum_ = 0.0, held_ = 0.0, height_ = 1.0;
};

// Smear. Four all-passes take the edge off an attack and leave its spectrum.
class Smear
{
public:
    void prepare (double fs, int side) { constexpr double ms[2][4] { { 4.1, 7.3, 11.9, 18.7 }, { 4.7, 6.7, 12.7, 17.3 } }; for (int k = 0; k < 4; ++k) { size_[k] = (int) (0.001 * ms[side][k] * fs) | 1; ring_[k].assign ((size_t) size_[k], 0.0f); } amount_.prepare (fs, 25.0); clear(); }
    void clear() noexcept { for (int k = 0; k < 4; ++k) { std::fill (ring_[k].begin(), ring_[k].end(), 0.0f); at_[k] = 0; } }
    void set (double amount, bool now) noexcept { amount_.to (amount, now); }
    double process (double x) noexcept
    {
        // The rings listen all the time: one that is filled only when the dial goes up would begin with a click.
        const double a = amount_.next(), g = 0.72 * a, w = std::min (1.0, 5.0 * a); double y = x;
        for (int k = 0; k < 4; ++k) { float& cell = ring_[k][(size_t) at_[k]]; const double d = cell, v = y - g * d; cell = std::abs (v) < 1.0e-20 ? 0.0f : (float) v; y = d + g * v; if (++at_[k] == size_[k]) at_[k] = 0; }
        return x + w * (y - x);
    }
private:
    std::vector<float> ring_[4]; int size_[4] {}, at_[4] {}; Glide amount_;
};

// Filter of nine machines, with the course the manual draws (page 4). At the left stop it is a wire. From there the top comes down until
// noon, where three poles make the curve of a delay with buckets, and goes on to its darkest place between noon and two
// o'clock. Behind that the dial does two things at once: a high-pass takes the bass away and the top comes back, one pole softer,
// until at the right stop the repeats have the curve of a tape. The turning points are published, the corners in Hz are our own.
class Course
{
public:
    void prepare (double fs) noexcept { fs_ = fs; dial_.prepare (fs / kFilterStep, 18.0); on_.prepare (fs, 10.0); }
    void clear() noexcept { top_.reset(); low_.reset(); pole_.reset(); count_ = 0; }
    void set (double dial, bool active, bool now) noexcept { active = active && dial > 0.004; if (active) dial_.to (dial, now || (on_.value() == 0.0 && ! on_.moving())); on_.to (active ? 1.0 : 0.0, now); tune(); }
    double process (double x) noexcept
    {
        const double on = on_.next(); if (on == 0.0 && ! on_.moving()) return x;
        if (dial_.moving() && --count_ <= 0) { count_ = kFilterStep; dial_.next(); tune(); }
        double y = top_.process (x).low; y += third_ * (pole_.low (y) - y); const double thin = low_.process (y).high; y += less_ * (thin - y);
        return x + on * share_ * (y - x);
    }
private:
    struct Place { double at, top, third, low, less; };        // dial, corner of the top, share of the third pole, corner of the bass, share of that
    static constexpr Place kWay[7] { { 0.0, 18000.0, 0.0, 30.0, 0.0 }, { 0.25, 7000.0, 0.45, 30.0, 0.0 }, { 0.5, 2700.0, 1.0, 30.0, 0.0 }, { 0.6, 1700.0, 1.0, 30.0, 0.0 }, { 0.7, 1900.0, 0.9, 45.0, 1.0 }, { 0.85, 3300.0, 0.5, 95.0, 1.0 }, { 1.0, 5600.0, 0.2, 170.0, 1.0 } };
    void tune() noexcept
    {
        const double a = std::clamp (dial_.value(), 0.0, 1.0); size_t k = 0; while (k < 5 && a > kWay[k + 1].at) ++k; const auto &p = kWay[k], &q = kWay[k + 1]; const double t = (a - p.at) / (q.at - p.at), top = p.top * std::pow (q.top / p.top, t);
        top_.set (fs_, top, kButterworth); pole_.set (fs_, 1.15 * top); low_.set (fs_, p.low * std::pow (q.low / p.low, t), kButterworth); third_ = p.third + t * (q.third - p.third); less_ = p.less + t * (q.less - p.less); share_ = std::min (1.0, 20.0 * a);
    }
    dsp::Svf top_, low_; dsp::OnePole pole_; Glide dial_, on_; double fs_ = 48000.0, third_ = 0.0, less_ = 0.0, share_ = 0.0; int count_ = 0;
};

// The way of the repeats through the digital machines: Grit, Filter, Smear. It stands in the loop, so every round adds to it.
class Voice
{
public:
    void prepare (double fs, int side) { dirt_.prepare (fs); dull_.prepare (fs); smear_.prepare (fs, side); }
    void clear() noexcept { dirt_.clear(); dull_.clear(); smear_.clear(); }
    void set (const Hands& h, bool now, bool filtered = true) noexcept { dirt_.set (h.hold ? 0.0 : h.grit, now); dull_.set (h.filter, filtered && ! h.hold, now); smear_.set (h.smear, now); }
    double process (double x) noexcept { return smear_.process (dull_.process (dirt_.process (x))); }
    double height() const noexcept { return dirt_.height(); }
private:
    Dirt dirt_; Course dull_; Smear smear_;
};

// The sway of a digital read place: up to 3.6 ms each way, a sine with a quarter turn between the sides.
struct Sway
{
    Sweep s;
    void prepare (double fs) noexcept { s.prepare (fs); rate = fs; }
    void clear() noexcept { s.clear(); }
    void set (const Hands& h, bool now) noexcept { const double hz = 0.08 * std::pow (90.0, h.speed); s.set (hz, h.hold ? 0.0 : h.depth * h.depth * rate * std::min (0.0036, 0.0021 / hz), now); }
    double at (size_t c) const noexcept { return s.sine (c == 0 ? 0.0 : 0.25); }
    double rate = 48000.0;
};

// The slow wave of Trem and Filter, bound to the delay time. Its corners are rounded over two milliseconds.
class Wave
{
public:
    enum Shape { triangle, square, sine, rampUp, rampDown, random };
    void prepare (double fs) noexcept { fs_ = fs; ease_ = 1.0 - std::exp (-1.0 / (0.0016 * fs)); clear(); }
    void clear() noexcept { phase_ = 0.0; dice_ = dsp::Noise (0x71C70C4Bu); was_ = 0.0; next_ = dice_.next(); value_ = second_ = 0.0; }
    void set (double hz, int shape, bool upside) noexcept { step_ = std::min (hz, 40.0) / fs_; shape_ = shape; sign_ = upside ? -1.0 : 1.0; }
    // -1 .. 1; it begins at its top.
    double next() noexcept
    {
        phase_ += step_; if (phase_ >= 1.0) { phase_ -= 1.0; was_ = next_; next_ = dice_.next(); } const double p = phase_; double v = 0.0;
        switch (shape_) { case triangle: v = std::abs (4.0 * p - 2.0) - 1.0; break; case square: v = p < 0.5 ? 1.0 : -1.0; break; case sine: v = std::cos (2.0 * kPi * p); break; case rampUp: v = 2.0 * p - 1.0; break; case rampDown: v = 1.0 - 2.0 * p; break; default: v = was_; break; }
        value_ += ease_ * (sign_ * v - value_); second_ += ease_ * (value_ - second_); return second_;
    }
private:
    double fs_ = 48000.0, phase_ = 0.0, step_ = 0.0, ease_ = 0.01, sign_ = 1.0, was_ = 0.0, next_ = 0.0, value_ = 0.0, second_ = 0.0; int shape_ = sine; dsp::Noise dice_;
};
} // namespace mr::delay::tower
