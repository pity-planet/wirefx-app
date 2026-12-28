#pragma once
// Everything around the networks: cut filters, tilt, pre-delay, ducking, and the
// slow movements that keep a tail from standing still.

#include "Block.h"

namespace mr::reverb
{
// Second-order cut for two channels. Off, it passes the signal untouched; it may be
// turned while it runs.
class Cut
{
public:
    enum class Kind { low, high };                        // the end that is taken away
    explicit Cut (Kind kind) noexcept : kind_ (kind) {}
    void prepare (double fs) noexcept { fs_ = fs; pitch_.prepare (fs, 15.0); blend_.prepare (fs, 10.0); clear(); }
    void clear() noexcept             { for (auto& f : f_) f.reset(); }
    void set (double hz, bool on, bool now = false) noexcept
    {
        pitch_.set (std::log (hz)); blend_.set (on ? 1.0 : 0.0);
        if (now) blend_.snap();
        if (now || (blend_.end() == 0.0f && blend_.resting())) { pitch_.snap(); tune(); }
    }
    void tick() noexcept
    {
        const bool moving = ! pitch_.resting();
        pitch_.tick(); blend_.tick();
        if (moving) tune();
    }
    void process (float* l, float* r, int n) noexcept
    {
        if (blend_.resting() && blend_.end() == 0.0f) return;
        for (int i = 0; i < n; ++i)
        {
            const float b = blend_.next();
            l[i] += b * (one (f_[0], l[i]) - l[i]);
            r[i] += b * (one (f_[1], r[i]) - r[i]);
        }
    }
private:
    float one (dsp::Svf& f, float x) noexcept { const auto o = f.process (x); return (float) (kind_ == Kind::low ? o.high : o.low); }
    void tune() noexcept                      { const double hz = std::exp ((double) pitch_.end()); for (auto& f : f_) f.set (fs_, hz, 0.70710678); }
    Kind kind_;
    double fs_ = 48000.0;
    Glide pitch_, blend_;
    std::array<dsp::Svf, 2> f_;
};

// First-order low-pass or high-pass, two channels, not adjustable while running.
class Corner
{
public:
    void set (double fs, double hz) noexcept { for (auto& f : f_) f.set (fs, hz); }
    void clear() noexcept                    { for (auto& f : f_) f.reset(); }
    float low (int c, float x) noexcept      { return (float) f_[(size_t) c].low (x); }
    float high (int c, float x) noexcept     { return (float) f_[(size_t) c].high (x); }
private:
    std::array<dsp::OnePole, 2> f_;
};

// Tilt around 1 kHz: `db` at the top, -`db` at the bottom, first order.
class Tilt
{
public:
    void prepare (double fs) noexcept { tangent_ = std::tan (kPi * 1000.0 / fs); amount_.prepare (fs, 40.0); clear(); }
    void clear() noexcept             { z_[0] = z_[1] = 0.0f; }
    void set (double db, bool now) noexcept { amount_.set (db); if (now) { amount_.snap(); tune(); } }
    void tick() noexcept              { const bool moving = ! amount_.resting(); amount_.tick(); if (moving) tune(); }
    void process (float* l, float* r, int n) noexcept
    {
        if (amount_.resting() && amount_.end() == 0.0f) return;
        float* const side[2] { l, r };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float x = side[c][i], y = b0_ * x + z_[c];
                z_[c] = settled (b1_ * x - a1_ * y);
                side[c][i] = y;
            }
    }
private:
    void tune() noexcept
    {
        const double db = amount_.end(), g = std::pow (10.0, 2.0 * db / 20.0), s = std::sqrt (g), k = tangent_, a0 = (1.0 + k * s) * s;
        b0_ = (float) ((s * k + g) / a0); b1_ = (float) ((s * k - g) / a0); a1_ = (float) ((k * s - 1.0) / (1.0 + k * s));
    }
    double tangent_ = 0.1;
    Glide amount_;
    float b0_ = 1.0f, b1_ = 0.0f, a1_ = 0.0f, z_[2] {};
};

// Two channels of delay from nothing to `longest`. A new time is faded in within
// 30 ms, as a digital delay does it; turning the knob does not bend the pitch.
class PreDelay
{
public:
    void prepare (double fs, double longestMs)
    {
        fs_ = fs;
        for (auto& d : d_) d.prepare ((int) (0.001 * longestMs * fs) + 4);
        step_ = (float) (1.0 / (0.03 * fs));
        clear();
    }
    void clear() noexcept { for (auto& d : d_) d.reset(); fade_ = 0.0f; busy_ = false; now_ = goal_; }
    void set (double ms, bool now) noexcept { goal_ = std::clamp ((int) std::lround (0.001 * ms * fs_), 0, d_[0].maxDelay()); if (now) { now_ = goal_; busy_ = false; } }
    void process (float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            d_[0].push (l[i]); d_[1].push (r[i]);
            if (! busy_ && now_ != goal_) { next_ = goal_; fade_ = 0.0f; busy_ = true; }
            l[i] = (float) d_[0].tap (now_); r[i] = (float) d_[1].tap (now_);
            if (! busy_) continue;
            l[i] += fade_ * ((float) d_[0].tap (next_) - l[i]); r[i] += fade_ * ((float) d_[1].tap (next_) - r[i]);
            if ((fade_ += step_) >= 1.0f) { now_ = next_; busy_ = false; }
        }
    }
private:
    std::array<dsp::DelayLine, 2> d_;
    double fs_ = 48000.0;
    int now_ = 0, next_ = 0, goal_ = 0;
    float fade_ = 0.0f, step_ = 0.001f;
    bool busy_ = false;
};

// Turns the reverb down while somebody plays. A fast peak detector on the dry input
// decides, over the last 6 dB below the threshold, how far; attack and release work
// on the decibels.
class Ducker
{
public:
    void prepare (double fs, double attackMs, double releaseMs) noexcept
    {
        const auto k = [fs] (double ms, int n) { return (float) (1.0 - std::exp (-1000.0 * n / (ms * fs))); };
        fall_ = 1.0f - k (15.0, 1); attack_ = k (attackMs, kGrid); release_ = k (releaseMs, kGrid);
        clear();
    }
    void clear() noexcept { level_ = amount_ = 0.0f; }
    void threshold (double dbfs) noexcept { threshold_ = dbfs; }
    void listen (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i) level_ = settled (std::max (level_ * fall_, std::max (std::abs (l[i]), std::abs (r[i]))));
    }
    void tick() noexcept
    {
        const double over = (dsp::gainToDb (level_) - (threshold_ - 6.0)) / 6.0, x = std::clamp (over, 0.0, 1.0);
        const auto want = (float) (x * x * (3.0 - 2.0 * x));
        amount_ += (want > amount_ ? attack_ : release_) * (want - amount_);
    }
    // 0: untouched, 1: all the way down.
    double amount() const noexcept { return amount_; }
    double gain (double depthDb) const noexcept { return std::pow (10.0, -0.05 * depthDb * (double) amount_); }
private:
    float level_ = 0.0f, amount_ = 0.0f, fall_ = 0.99f, attack_ = 0.5f, release_ = 0.1f;
    double threshold_ = -35.0;
};

// --- slow movements ----------------------------------------------------------------
// One sine, read at any phase.
class Turn
{
public:
    void prepare (double fs) noexcept { seconds_ = kGrid / fs; reset(); }
    void reset() noexcept             { phase_ = 0.0; }
    void rate (double hz) noexcept    { hz_ = hz; }
    void tick() noexcept              { phase_ += hz_ * seconds_; phase_ -= std::floor (phase_); }
    double at (double offset = 0.0) const noexcept { return std::sin (2.0 * kPi * (phase_ + offset)); }
    double phase() const noexcept     { return phase_; }
private:
    double phase_ = 0.0, hz_ = 0.5, seconds_ = 0.001;
};

// N smooth random paths between -1 and 1. Each one starts at 0, picks a new goal after
// a time of its own and goes there along half a cosine.
template <int N>
class Drift
{
public:
    void prepare (double fs, uint32_t seed) noexcept { seconds_ = kGrid / fs; seed_ = seed; reset(); }
    void reset() noexcept
    {
        noise_ = dsp::Noise (seed_);
        for (auto& p : paths_) { p.from = 0.0; p.to = noise_.next(); p.stretch = 1.0 + 0.6 * noise_.next(); p.phase = 0.0; }
    }
    void pace (double seconds) noexcept { pace_ = seconds; }    // mean time from goal to goal
    void tick() noexcept
    {
        for (auto& p : paths_)
        {
            p.phase += seconds_ / (pace_ * p.stretch);
            if (p.phase < 1.0) continue;
            p.phase -= std::floor (p.phase);
            p.from = p.to; p.to = noise_.next(); p.stretch = 1.0 + 0.6 * noise_.next();
        }
    }
    double at (int i) const noexcept { const Path& p = paths_[(size_t) i]; return p.from + (p.to - p.from) * (0.5 - 0.5 * std::cos (kPi * p.phase)); }
private:
    struct Path { double from = 0.0, to = 0.0, phase = 0.0, stretch = 1.0; };
    std::array<Path, (size_t) N> paths_;
    dsp::Noise noise_;
    double seconds_ = 0.001, pace_ = 0.7;
    uint32_t seed_ = 1;
};
} // namespace mr::reverb
