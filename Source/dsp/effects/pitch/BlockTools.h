#pragma once
// Pieces that several blocks of the family put around the engines.

#include "MonoShifter.h"
#include "PolyShifter.h"

namespace mr::pitch
{
// A digital delay: a change of time fades from the old place to the new one, the
// pitch never bends.
class FadeDelay
{
public:
    void prepare (double sampleRate, double longestMs)
    {
        line_.prepare ((int) std::ceil (0.001 * longestMs * sampleRate) + 8);
        step_ = 1.0 / (0.02 * sampleRate);
        reset();
    }
    void reset() noexcept               { line_.reset(); from_ = to_ = want_; mix_ = 1.0; }
    void setSamples (double n) noexcept { want_ = std::clamp ((int) std::lround (n), 0, line_.maxDelay()); }
    double process (double x) noexcept
    {
        line_.push (x);
        if (mix_ >= 1.0)
        {
            if (want_ == to_) return line_.tap (to_);
            from_ = to_; to_ = want_; mix_ = 0.0;
        }
        mix_ = std::min (1.0, mix_ + step_);
        return dsp::lerp (line_.tap (from_), line_.tap (to_), smoothStep (mix_));
    }
private:
    dsp::DelayLine line_;
    int from_ = 0, to_ = 0, want_ = 0;
    double mix_ = 1.0, step_ = 0.001;
};

// A shelf whose gain may be turned while it sounds: the state of a state-variable filter
// stays right when its gain changes, that of a direct form does not and clicks. The
// response is that of dsp::Biquad's shelves. At 0 dB the signal passes untouched.
class Shelf
{
public:
    enum class Side { low, high };
    void prepare (double sampleRate, Side side, double hertz, double q, double glideMs = 12.0) noexcept
    {
        side_ = side; k_ = 1.0 / q; tangent_ = std::tan (kPi * std::min (hertz, 0.49 * sampleRate) / sampleRate);
        db_.prepare (sampleRate, glideMs); db_.snap(); tune();
    }
    void reset() noexcept          { state_ = {}; db_.snap(); tune(); }
    void set (double db) noexcept  { db_.set (db); }
    void next() noexcept           { if (db_.value() != db_.target()) { db_.next(); tune(); } }    // once per sample
    double process (int channel, double x) noexcept
    {
        auto& s = state_[(size_t) channel];
        const double high = (x - (g_ + k_) * s[0] - s[1]) * d_, band = g_ * high + s[0], low = g_ * band + s[1];
        s[0] = g_ * high + band; s[1] = g_ * band + low;
        return direct_ * x + band_ * band + low_ * low;
    }
private:
    void tune() noexcept
    {
        const double a = std::pow (10.0, db_.value() / 40.0);
        g_ = tangent_ * (side_ == Side::high ? std::sqrt (a) : 1.0 / std::sqrt (a));
        d_ = 1.0 / (1.0 + g_ * (g_ + k_));
        if (side_ == Side::high) { direct_ = a * a; band_ = k_ * (1.0 - a) * a; low_ = 1.0 - a * a; }
        else                     { direct_ = 1.0;   band_ = k_ * (a - 1.0);     low_ = a * a - 1.0; }
    }
    std::array<std::array<double, 2>, 2> state_ {};
    Glide db_;
    Side side_ = Side::high;
    double k_ = 1.0, tangent_ = 0.1, g_ = 0.1, d_ = 1.0, direct_ = 1.0, band_ = 0.0, low_ = 0.0;
};

// "Auto EQ": a shelf against the tilt of a shifted spectrum. Up by an octave makes
// everything brighter, so the treble comes down, and the other way round.
class TiltShelf
{
public:
    void prepare (double sampleRate) noexcept { shelf_.prepare (sampleRate, Shelf::Side::high, 1500.0, 0.5, 4.0); }
    void reset() noexcept { shelf_.reset(); }
    // amount 0..10; 10 is 12 dB per octave of shift, at most 18 dB.
    void set (double amount, double semitones) noexcept { shelf_.set (std::clamp (-1.2 * amount * semitones / 12.0, -18.0, 18.0)); }
    void next() noexcept { shelf_.next(); }
    double process (int channel, double x) noexcept { return shelf_.process (channel, x); }
private:
    Shelf shelf_;
};

// A low-pass that is not there at all when it stands fully open. On the way there and
// back it fades, and its corner glides.
class ToneCut
{
public:
    void prepare (double sampleRate, double fullyOpen, double q = 0.7071) noexcept
    {
        fs_ = sampleRate; open_ = fullyOpen; q_ = q;
        cut_.prepare (fs_, 10.0); share_.prepare (fs_, 5.0);
        set (open_); reset();
    }
    void reset() noexcept
    {
        filter_.reset(); cut_.snap (goal_); share_.snap();
        idle_ = share_.value() <= 0.0;
        filter_.set (fs_, std::exp2 (cut_.value()), q_);
    }
    void set (double hertz) noexcept
    {
        const bool open = hertz >= open_ * 0.999;
        goal_ = std::log2 (std::min (hertz, open_));
        share_.set (open ? 0.0 : 1.0); cut_.set (goal_);
    }
    double process (double x) noexcept
    {
        const double share = share_.next();
        if (share <= 0.0) { idle_ = true; return x; }
        if (idle_)
        {
            // Nothing of what it heard the last time may come out now.
            idle_ = false; filter_.reset();
            cut_.snap (std::log2 (open_)); cut_.set (goal_);
            filter_.set (fs_, open_, q_);
        }
        if (cut_.value() != cut_.target()) filter_.set (fs_, std::exp2 (cut_.next()), q_);
        return dsp::lerp (x, filter_.process (x).low, share);
    }
private:
    dsp::Svf filter_;
    Glide cut_, share_;
    double fs_ = 48000.0, open_ = 16000.0, q_ = 0.7071, goal_ = 14.0;
    bool idle_ = true;
};

// Everything the four fully wet chord blocks have in common: the shifter, the input
// brought to the same delay for the mix, the shelf, mix and level.
class ChordPath
{
public:
    void prepare (double sampleRate)
    {
        shifter_.prepare (sampleRate, true);
        for (auto& d : dry_) d.prepare (8192 * (int) std::ceil (sampleRate / 48000.0));
        shelf_.prepare (sampleRate);
        mix_.prepare (sampleRate, 15.0); level_.prepare (sampleRate, 15.0);
    }
    void reset (double semitones) noexcept
    {
        last_ = semitones;
        shifter_.setSpeed (ratioOf (semitones));
        shelf_.set (autoEq_, semitones);
        shifter_.reset(); shelf_.reset();
        for (auto& d : dry_) d.reset();
        mix_.snap(); level_.snap(); count_ = 0;
    }
    void setTracking (int index) noexcept  { shifter_.setTracking ((PolyShifter::Tracking) index); }
    void setMix (double m) noexcept        { mix_.set (m); }
    void setLevel (double g) noexcept      { level_.set (g); }
    void setAutoEq (double a) noexcept     { autoEq_ = a; count_ = 0; }
    int  latency() const noexcept          { return shifter_.latency(); }
    int  delay() const noexcept            { return shifter_.delay(); }

    // Same content on both sides: one calculation serves both.
    static bool differs (const Block& b) noexcept
    {
        for (int i = 0; i < b.numSamples; ++i) if (b.left[i] != b.right[i]) return true;
        return false;
    }
    void process (float& left, float& right, double semitones, bool stereo) noexcept
    {
        if (semitones != last_) { last_ = semitones; shifter_.setSpeed (ratioOf (semitones)); }
        if (--count_ <= 0) { count_ = 16; shelf_.set (autoEq_, semitones); }
        shelf_.next();
        double l = left, r = right;
        dry_[0].push (l); dry_[1].push (r);
        shifter_.process (l, r, stereo);
        l = shelf_.process (0, l); r = shelf_.process (1, r);
        const double m = mix_.next(), g = level_.next();
        if (m < 1.0)
        {
            // It keeps to the delay of the shifter, and is silent with it while that changes.
            const double here = shifter_.presence();
            l = dsp::lerp (here * dry_[0].tap (delay()), l, m); r = dsp::lerp (here * dry_[1].tap (delay()), r, m);
        }
        left = (float) (g * l); right = (float) (g * r);
    }

private:
    PolyShifter shifter_;
    std::array<dsp::DelayLine, 2> dry_;
    TiltShelf shelf_;
    Glide mix_, level_;
    double autoEq_ = 5.0, last_ = 0.0;
    int count_ = 0;
};

inline NoteRange rangeFor (int instrument) noexcept { return instrument == 0 ? NoteRange::guitar() : NoteRange::bass(); }

// A small unsteadiness that keeps a voice apart from the direct sound; averages out.
class Drift
{
public:
    explicit Drift (uint32_t seed) noexcept : noise_ (seed), seed_ (seed) {}
    void prepare (double sampleRate, double hertz) noexcept { step_ = hertz / sampleRate; reset(); }
    void reset() noexcept { noise_ = dsp::Noise (seed_); phase_ = 0.0; from_ = 0.0; to_ = noise_.next(); }
    double next() noexcept // -1 .. 1
    {
        phase_ += step_;
        if (phase_ >= 1.0) { phase_ -= 1.0; from_ = to_; to_ = noise_.next(); }
        return dsp::lerp (from_, to_, smoothStep (phase_));
    }
private:
    dsp::Noise noise_;
    uint32_t seed_;
    double step_ = 0.0, phase_ = 0.0, from_ = 0.0, to_ = 0.0;
};
} // namespace mr::pitch
