#pragma once
// Small parts shared by the pairs of lines, the backward echoes and the clouds:
// a dark voice, the stereo picture, a short wait, a change of routing nobody hears.

#include "Lines.h"

namespace mr::delay
{
// A few milliseconds of memory in front of a gain, so that the gain is there first.
class Wait
{
public:
    void prepare (int longest) { size_t n = 16; while ((int) n < longest + 2) n <<= 1; ring_.assign (n, 0.0f); w_ = 0; }
    void clear() noexcept { std::fill (ring_.begin(), ring_.end(), 0.0f); w_ = 0; }
    double process (double x, int samples) noexcept
    {
        const size_t mask = ring_.size() - 1;
        ring_[++w_ & mask] = (float) x;
        return ring_[(w_ - (size_t) samples) & mask];
    }

private:
    std::vector<float> ring_ = std::vector<float> (16, 0.0f);
    size_t w_ = 0;
};

// Fourth-order Butterworth low-pass and a soft curve of slope one behind it, the curve
// at twice the rate: repeats of a bucket-brigade pedal in general, no unit in particular.
class DarkVoice
{
public:
    explicit DarkVoice (double hz) noexcept : hz_ (hz) { over_.setFactor (2); }
    void prepare (double fs) noexcept
    {
        a_.set (fs, hz_, 0.54119610); b_.set (fs, hz_, 1.30656296);
        lag_ = 4.015 + 2.61312593 / (2.0 * kPi * hz_) * fs; // of the half-band filters and of the low-pass
    }
    void clear() noexcept { a_.reset(); b_.reset(); over_.reset(); }
    double lag() const noexcept { return lag_; }
    double process (double x) noexcept
    {
        return over_.process (b_.process (a_.process (x).low).low, [] (double v) { return std::tanh (0.7 * v) / 0.7; });
    }

private:
    double hz_, lag_ = 0.0;
    dsp::Svf a_, b_;
    dsp::Oversampler over_;
};

// Eighth-order Butterworth low-pass, -1.5 dB at `edge`: in front of converters and of
// readers that run faster than the pen, where high tones would come back folded.
class Steep
{
public:
    void clear() noexcept { for (auto& s : s_) s.reset(); }
    void set (double fs, double edge) noexcept
    {
        constexpr double q[4] { 0.50979558, 0.60134489, 0.89997622, 2.5629154 };
        const double f = std::atan (std::tan (kPi * std::min (edge, 0.45 * fs) / fs) / 0.9461) * fs / kPi;
        for (size_t k = 0; k < 4; ++k) s_[k].set (fs, f, q[k]);
    }
    double process (double x) noexcept { for (auto& s : s_) x = s.process (x).low; return x; }

private:
    std::array<dsp::Svf, 4> s_;
};

// Width and slow turning of a stereo picture. The sum of both sides never changes, so
// nothing gets lost on one loudspeaker. At full Movement the sides change places and
// come back every five seconds.
class Picture
{
public:
    void prepare (double fs) noexcept { width_.prepare (fs, 15.0); move_.prepare (fs, 30.0); step_ = 0.2 / fs; }
    void clear() noexcept             { phase_ = 0.0; }
    void set (double width, double move, bool now) noexcept { width_.to (width, now); move_.to (move, now); }
    void place (double& l, double& r) noexcept
    {
        const double width = width_.next(), move = move_.next();
        if (move > 0.0)
        {
            phase_ += step_; if (phase_ >= 1.0) phase_ -= 1.0;
            const double over = move * (0.5 - 0.5 * std::cos (2.0 * kPi * phase_)), d = over * (r - l);
            l += d; r -= d;
        }
        if (width != 1.0) { const double m = 0.5 * (l + r); l = m + width * (l - m); r = m + width * (r - m); }
    }

private:
    Glide width_, move_;
    double step_ = 0.0, phase_ = 0.0;
};

// Changes a choice while the effect is silent: it dips for 16 ms. `next()` is the gain;
// the new value shows in value() from the moment the gain has reached zero.
class Dip
{
public:
    void prepare (double fs) noexcept { step_ = 1.0 / (0.008 * fs); }
    void to (int v, bool now) noexcept { want_ = v; if (now) { have_ = v; gain_ = 1.0; } }
    int  value() const noexcept { return have_; }
    bool idle() const noexcept  { return want_ == have_ && gain_ >= 1.0; }
    double next() noexcept
    {
        if (idle()) return 1.0;
        if (want_ != have_) { gain_ -= step_; if (gain_ <= 0.0) { gain_ = 0.0; have_ = want_; } }
        else gain_ = std::min (1.0, gain_ + step_);
        return gain_ * gain_ * (3.0 - 2.0 * gain_);
    }

private:
    int have_ = 0, want_ = 0;
    double gain_ = 1.0, step_ = 0.01;
};

// The ducker with controls that may be turned while it works: its two depths glide.
class SoftDucker
{
public:
    void prepare (double fs) noexcept { duck_.prepare (fs); pre_.prepare (fs, 15.0); post_.prepare (fs, 15.0); }
    void reset() noexcept             { duck_.reset(); }
    void set (double sens, double pre, double post, bool now) noexcept
    {
        sens_ = sens; pre_.to (pre, now); post_.to (post, now);
        duck_.set (sens_, pre_.value(), post_.value());
    }
    void step (double left, double right) noexcept
    {
        if (pre_.moving() || post_.moving()) { const double pre = pre_.next(); duck_.set (sens_, pre, post_.next()); }
        duck_.step (left, right);
    }
    double pre() const noexcept  { return duck_.pre(); }
    double post() const noexcept { return duck_.post(); }

private:
    Ducker duck_;
    Glide pre_, post_;
    double sens_ = 0.5;
};

// Adds what a slow part delivers to the place in a line where it would have been in time.
// When the place has to move, the sound fades from the old one to the new one.
class Insert
{
public:
    void prepare (double fs) noexcept { step_ = 1.0 / (0.010 * fs); }
    void to (int place, bool now) noexcept { want_ = place; if (now) { here_ = there_ = place; fade_ = 1.0; } }
    void next() noexcept
    {
        if (fade_ < 1.0) fade_ = std::min (1.0, fade_ + step_);
        else if (want_ != there_) { here_ = there_; there_ = want_; fade_ = 0.0; }
    }
    void add (Line& line, double x) const noexcept
    {
        if (fade_ < 1.0) line.add (here_, (1.0 - fade_) * x);
        line.add (there_, fade_ * x);
    }

private:
    int here_ = 0, there_ = 0, want_ = 0;
    double fade_ = 1.0, step_ = 0.01;
};

// A cloud that is fed for long would grow far beyond full scale, and a limiter would square
// its waves. This slow hand on the gain holds the peaks at `top` and leaves the waves alone.
class SlowHand
{
public:
    void prepare (double fs) noexcept
    {
        fall_ = std::exp (-1.0 / (0.250 * fs)); down_ = 1.0 - std::exp (-1.0 / (0.005 * fs)); up_ = 1.0 - std::exp (-1.0 / (0.100 * fs));
        clear();
    }
    void clear() noexcept { level_ = 0.0; gain_ = 1.0; }
    double next (double height, double top) noexcept // height: the highest wave of all parts at this moment
    {
        level_ = std::max (height, level_ * fall_);
        const double want = level_ > top ? top / level_ : 1.0;
        gain_ += (want < gain_ ? down_ : up_) * (want - gain_);
        if (want == 1.0 && gain_ > 1.0 - 1.0e-9) gain_ = 1.0;
        return gain_;
    }

private:
    double fall_ = 0.0, down_ = 1.0, up_ = 1.0, level_ = 0.0, gain_ = 1.0;
};

// First-order tilt around `hz`: the ends move by `db` in opposite directions, `hz` stays.
// (g s + w) / (s + g w) is a split at g w with g on the upper and 1 / g on the lower part.
class Tilt
{
public:
    void prepare (double fs, double hz) noexcept { fs_ = fs; hz_ = hz; db_.prepare (fs / kFilterStep, 15.0); }
    void clear() noexcept { split_.reset(); count_ = 0; }
    void set (double db, bool now) noexcept { db_.to (db, now); tune(); }
    double process (double x) noexcept
    {
        if (db_.moving() && --count_ <= 0) { count_ = kFilterStep; db_.next(); tune(); }
        const double low = split_.low (x);
        return low_ * low + high_ * (x - low);
    }

private:
    void tune() noexcept { high_ = dsp::dbToGain (db_.value()); low_ = 1.0 / high_; split_.set (fs_, hz_ * high_); }
    dsp::OnePole split_;
    Glide db_;
    double fs_ = 48000.0, hz_ = 1000.0, low_ = 1.0, high_ = 1.0;
    int count_ = 0;
};
} // namespace mr::delay
