#pragma once
// Elementary parts of the boutique reverbs: memory, all-pass, slow movement, filter, pitch
// reader, converter, clipper. No reverb is in here. Every block has a network of its own,
// drawn at the head of its file.

#include "Parts.h"
#include "PitchVoice.h"
#include "../delay/Grit.h"

namespace mr::reverb::boutique
{
inline double between (double low, double high, double t) noexcept  { return low * std::pow (high / low, std::clamp (t, 0.0, 1.0)); } // even in ratio
inline double smooth (double t) noexcept                            { t = std::clamp (t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
inline float tame (float x) noexcept                                { return x / std::sqrt (1.0f + x * x); }
// Gain for a stretch of a loop, so that the whole loop fades by 60 dB in `seconds`.
inline double fading (double samples, double seconds, double fs) noexcept { return seconds >= kNever ? 1.0 : std::pow (10.0, -3.0 * samples / (seconds * fs)); }
// Longer tails add up to more. This takes most of it back.
inline double evened (double loopSeconds, double seconds) noexcept  { return std::pow (1.0 - std::pow (10.0, -6.0 * loopSeconds / std::min (seconds, 120.0)), 0.38); }
inline int prime (double wanted) noexcept
{
    for (int n = std::max (3, (int) wanted) | 1;; n += 2)
    {
        bool is = true;
        for (int d = 3; d * d <= n && is; d += 2) is = n % d != 0;
        if (is) return n;
    }
}

inline ParamSpec toggle (std::string id, std::string name)               { return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, 0.0f }; }
inline ParamSpec turnedOn (std::string id, std::string name)             { return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, 1.0f }; }
inline ParamSpec percent (std::string id, std::string name, float def)   { return linear (std::move (id), std::move (name), Unit::percent, 0, 100, def); }
inline ParamSpec outLevel (float def = 0)                                { return linear ("level", "Level", Unit::decibel, -24, 12, def); }
inline ParamSpec tailSwitch()                                            { return choices ("trails", "Trails", { "Off", "On" }, 1); }

// Memory. A delay of 1 is the sample written last; read first, then write.
class Ring
{
public:
    void prepare (double longest) { size_t n = 16; while ((double) n < longest + 8.0) n <<= 1; d_.assign (n, 0.0f); mask_ = (uint32_t) n - 1; w_ = 0; }
    void clear() noexcept         { std::fill (d_.begin(), d_.end(), 0.0f); }
    void write (float x) noexcept { d_[w_++ & mask_] = settled (x); }
    float at (int k) const noexcept { return d_[(w_ - (uint32_t) k) & mask_]; }
    float read (double k) const noexcept
    {
        const int i = (int) k; const float f = (float) (k - i), a = at (i - 1), b = at (i), c = at (i + 1), e = at (i + 2);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    std::vector<float> d_ = std::vector<float> (16, 0.0f);
    uint32_t mask_ = 15, w_ = 0;
};

class Pass
{
public:
    void prepare (double longest)  { ring_.prepare (longest); n_ = prime (longest) ; if (n_ > longest + 4.0) n_ = (int) longest; }
    void length (int n) noexcept   { n_ = n; }
    int length() const noexcept    { return n_; }
    void clear() noexcept          { ring_.clear(); }
    float run (float x, float g) noexcept            { const float d = ring_.at (n_), v = x - g * d; ring_.write (v); return d + g * v; }
    float run (float x, float g, double at) noexcept { const float d = ring_.read (at), v = x - g * d; ring_.write (v); return d + g * v; }
private:
    Ring ring_;
    int n_ = 3;
};

// A reading place on its way to the next grid step.
struct Mover
{
    double at = 8.0, step = 0.0;
    void jump (double v) noexcept { at = v; step = 0.0; }
    void aim (double v) noexcept  { step = (v - at) / kGrid; }
    double next() noexcept        { const double v = at; at += step; return v; }
};
// A length that is turned by hand: it gets there bending the pitch by a third at most.
struct Stretch
{
    double now = 100.0, goal = 100.0;
    void set (double v, bool jump) noexcept { goal = v; if (jump) now = v; }
    double tick (double most = 0.26) noexcept { const double d = goal - now; now = std::abs (d) < 0.01 ? goal : now + std::clamp (0.01 * d, -most * kGrid, most * kGrid); return now; }
};
// N slow sines with periods that never meet.
template <int N>
class Sways
{
public:
    void clear() noexcept { for (int i = 0; i < N; ++i) phase_[i] = i * 0.6180339887 - std::floor (i * 0.6180339887); }
    void tick (double hz, double fs) noexcept
    {
        for (int i = 0; i < N; ++i) { phase_[i] += hz * (1.0 + 0.37 * std::sin (1.7 * i + 0.4)) * kGrid / fs; phase_[i] -= std::floor (phase_[i]); at[i] = std::sin (2.0 * kPi * phase_[i]); }
    }
    double at[N] {};
private:
    double phase_[N] {};
};

struct Dull   // one-pole loss
{
    float k = 1.0f, s = 0.0f;
    static double of (double hz, double fs) noexcept { return 1.0 - std::exp (-2.0 * kPi * std::min (hz, 0.45 * fs) / fs); }
    float run (float x) noexcept { s += k * (x - s); return s; }
};

// How loud the player is.
class Ear
{
public:
    void prepare (double fs, double attackMs, double releaseMs) noexcept
    {
        up_ = (float) (1.0 - std::exp (-1000.0 / (attackMs * fs))); down_ = (float) (1.0 - std::exp (-1000.0 / (releaseMs * fs))); clear();
    }
    void clear() noexcept { e_ = 0.0f; }
    void listen (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { const float x = std::max (std::abs (l[i]), std::abs (r[i])); e_ += (x > e_ ? up_ : down_) * (x - e_); }
        e_ = settled (e_);
    }
    float value() const noexcept { return e_; }
    double db() const noexcept   { return dsp::gainToDb (e_); }
private:
    float up_ = 1.0f, down_ = 1.0f, e_ = 0.0f;
};

// A hand on the level of a loop: nothing below the limit, and nothing gets far above it.
class Keeper
{
public:
    void prepare (double fs, double limit) noexcept { limit_ = (float) limit; fall_ = (float) std::exp (-1.0 / (0.15 * fs)); clear(); }
    void clear() noexcept { peak_ = 0.0f; gain_ = 1.0f; }
    void process (float* l, float* r, int n) noexcept
    {
        float top = peak_ * std::pow (fall_, (float) n);
        for (int i = 0; i < n; ++i) top = std::max (top, std::max (std::abs (l[i]), std::abs (r[i])));
        peak_ = settled (top);
        const float want = peak_ > limit_ ? limit_ / peak_ : 1.0f, step = (want - gain_) / (float) n;
        for (int i = 0; i < n; ++i) { gain_ += step; l[i] = edge (l[i] * gain_); r[i] = edge (r[i] * gain_); }
        gain_ = want;
    }
private:
    float edge (float x) const noexcept
    {
        const float over = std::abs (x) - limit_;
        return over <= 0.0f ? x : std::copysign (limit_ * (1.0f + 0.5f * std::tanh (2.0f * over / limit_)), x);
    }
    float limit_ = 1.0f, fall_ = 1.0f, peak_ = 0.0f, gain_ = 1.0f;
};

// What went out one grid step ago, for a way back around a whole block of parts.
class Behind
{
public:
    void clear() noexcept { for (auto& s : d_) for (float& v : s) v = 0.0f; at_ = 0; }
    void read (float* l, float* r, int n) const noexcept { for (int i = 0; i < n; ++i) { const int k = (at_ + i) & (kGrid - 1); l[i] = d_[0][k]; r[i] = d_[1][k]; } }
    void write (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { const int k = (at_ + i) & (kGrid - 1); d_[0][k] = settled (l[i]); d_[1][k] = settled (r[i]); }
        at_ = (at_ + n) & (kGrid - 1);
    }
private:
    float d_[2][kGrid] {};
    int at_ = 0;
};

// Two channels moved by an interval each. At zero the sound passes as it is.
class Shifter
{
public:
    void prepare (double fs, double highestSemitones, uint32_t seed, double windowMs = 84.0)
    {
        top_ = std::min (15000.0, 0.42 * fs);
        for (size_t c = 0; c < 2; ++c) side_[c].prepare (fs, { 2, windowMs, 9.0, 0.0 }, PitchVoice::ratioOf (std::max (0.0, highestSemitones)) + 0.01, seed + 77u * (uint32_t) c);
        on_.prepare (fs, 25.0);
    }
    void clear() noexcept { for (auto& s : side_) s.reset(); }
    void set (double left, double right, bool now) noexcept
    {
        side_[0].tune (PitchVoice::ratioOf (left), top_); side_[1].tune (PitchVoice::ratioOf (right), top_);
        on_.set (std::max (std::abs (left), std::abs (right)) < 0.01 ? 0.0 : 1.0); if (now) on_.snap();
    }
    void tick() noexcept { on_.tick(); }
    void process (float* l, float* r, int n) noexcept
    {
        if (on_.resting() && on_.end() == 0.0f) { for (int i = 0; i < n; ++i) { side_[0].hear (l[i]); side_[1].hear (r[i]); } return; }
        for (int i = 0; i < n; ++i)
        {
            const float m = on_.next();
            l[i] += m * (side_[0].process (l[i]) - l[i]);
            r[i] += m * (side_[1].process (r[i]) - r[i]);
        }
    }
private:
    std::array<PitchVoice, 2> side_;
    Glide on_;
    double top_ = 15000.0;
};

// Vibrato of two channels: a sine, and a drift that is never the same.
class Wow
{
public:
    void prepare (double fs, uint32_t seed)
    {
        fs_ = fs; for (auto& l : line_) l.prepare (0.03 * fs + 80.0);
        drift_.prepare (fs, seed); depth_.prepare (fs, 80.0); clear();
    }
    void clear() noexcept { for (auto& l : line_) l.clear(); drift_.reset(); phase_ = 0.0; for (auto& p : place_) p.jump (middle()); }
    // Peak deviation in cents; `wild` is the share of the drift.
    void set (double hz, double cents, double wild, bool now) noexcept
    {
        hz_ = hz; wild_ = wild; drift_.pace (std::clamp (0.4 / hz, 0.05, 2.0));
        depth_.set (std::min (0.0125, (std::exp2 (cents / 1200.0) - 1.0) / (2.0 * kPi * hz)) * fs_); if (now) depth_.snap();
    }
    void tick() noexcept
    {
        depth_.tick(); drift_.tick(); phase_ += hz_ * kGrid / fs_; phase_ -= std::floor (phase_);
        for (int c = 0; c < 2; ++c) place_[c].aim (middle() + depth_.end() * ((1.0 - wild_) * std::sin (2.0 * kPi * (phase_ + 0.22 * c)) + wild_ * drift_.at (c)));
    }
    void process (float* l, float* r, int n) noexcept
    {
        float* const side[2] { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float y = line_[c].read (place_[c].next()); line_[c].write (side[c][i]); side[c][i] = y; }
    }
private:
    double middle() const noexcept { return 0.0126 * fs_ + 20.0; }
    Ring line_[2];
    Mover place_[2];
    Drift<2> drift_;
    Glide depth_;
    double fs_ = 48000.0, hz_ = 0.5, wild_ = 0.3, phase_ = 0.0;
};

// Resonant filter for two channels; a modulator may push each side by octaves.
class Tone
{
public:
    enum class Kind { low, band, high };
    void prepare (double fs, double ms = 20.0) noexcept { fs_ = fs; pitch_.prepare (fs, ms); q_.prepare (fs, ms); clear(); }
    void clear() noexcept { for (auto& s : f_) for (auto& f : s) f.reset(); }
    void set (double hz, double q, bool now) noexcept { pitch_.set (std::log2 (hz)); q_.set (std::log2 (q)); if (now) { pitch_.snap(); q_.snap(); tune(); } }
    void push (double left, double right) noexcept { push_[0] = left; push_[1] = right; }
    void tick() noexcept { pitch_.tick(); q_.tick(); tune(); }
    void process (float* l, float* r, int n, Kind kind, bool steep = false) noexcept
    {
        float* const side[2] { l, r };
        for (size_t c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            const auto o = f_[c][0].process (side[c][i]);
            double y = kind == Kind::low ? o.low : kind == Kind::high ? o.high : o.band * edge_;
            if (steep) { const auto p = f_[c][1].process (y); y = kind == Kind::low ? p.low : kind == Kind::high ? p.high : 1.11 * p.band; }
            side[c][i] = (float) y;
        }
    }
private:
    void tune() noexcept
    {
        const double q = std::exp2 ((double) q_.end()); edge_ = 1.0 / q;
        for (size_t c = 0; c < 2; ++c)
        {
            const double hz = std::clamp (std::exp2 (pitch_.end() + push_[c]), 20.0, 0.44 * fs_);
            f_[c][0].set (fs_, hz, q); f_[c][1].set (fs_, hz, std::min (q, 0.9));
        }
    }
    double fs_ = 48000.0, push_[2] {}, edge_ = 1.0;
    Glide pitch_, q_;
    std::array<std::array<dsp::Svf, 2>, 2> f_;
};

// Fewer steps and fewer samples.
class Crush
{
public:
    void prepare (double fs) noexcept { fs_ = fs; for (auto& c : side_) c.prepare (fs); amount_.prepare (fs, 30.0); on_.prepare (fs, 15.0); clear(); }
    void clear() noexcept { for (auto& c : side_) c.clear(); }
    void set (double amount, bool now) noexcept { amount_.set (amount); on_.set (amount > 0.001 ? 1.0 : 0.0); if (now) { amount_.snap(); on_.snap(); } tune(); }
    void tick() noexcept { const bool moving = ! amount_.resting(); amount_.tick(); on_.tick(); if (moving) tune(); }
    void process (float* l, float* r, int n) noexcept
    {
        if (on_.resting() && on_.end() == 0.0f) return;
        for (int i = 0; i < n; ++i)
        {
            const float m = on_.next();
            l[i] += m * ((float) side_[0].process (l[i]) - l[i]);
            r[i] += m * ((float) side_[1].process (r[i]) - r[i]);
        }
    }
private:
    void tune() noexcept { const double a = amount_.end(); for (auto& c : side_) { c.set (13.0 - 7.5 * a, std::min (0.95 * fs_, between (36000.0, 2200.0, a)), true); c.fade (true); } }
    double fs_ = 48000.0;
    std::array<delay::Converter, 2> side_;
    Glide amount_, on_;
};

// Two stages that clip, four times oversampled at ordinary rates. The first is lopsided.
// Comes out within about 1 either side.
class Fuzz
{
public:
    void prepare (double fs) noexcept { over_.setFactor (fs > 80000.0 ? 2 : 4); gain_.prepare (fs, 20.0); block_.set (fs, 14.0); clear(); }
    void clear() noexcept { over_.reset(); block_.reset(); }
    void set (double gainDb, double lean, bool now) noexcept { gain_.set (dsp::dbToGain (gainDb)); lean_ = lean; if (now) gain_.snap(); }
    void tick() noexcept { gain_.tick(); }
    float process (float x) noexcept
    {
        const double g = gain_.next(), b = lean_, g1 = std::sqrt (g) * 1.4, g2 = g / g1, rest = b / std::sqrt (1.0 + b * b);
        return (float) block_.high (over_.process (x, [=] (double v)
        {
            const double u = g1 * v + b, w = g2 * (u / std::sqrt (1.0 + u * u) - rest), q = w * w;
            return w / std::sqrt (std::sqrt (1.0 + q * q));
        }));
    }
private:
    dsp::Oversampler over_;
    dsp::OnePole block_;
    Glide gain_;
    double lean_ = 0.0;
};

// What a coil does to a pulse: low notes first, those near `edge` Hz last. All-passes over
// several samples, one behind the other.
class Chirp
{
public:
    static constexpr int kMost = 72, kLongest = 48;
    void prepare (double fs, double edge, int sections, double bend) noexcept
    {
        every_ = std::clamp ((int) std::lround (0.5 * fs / edge), 1, kLongest); sections_ = std::min (sections, kMost); a_ = (float) bend; clear();
    }
    void clear() noexcept { for (auto& s : state_) s.fill (0.0f); at_ = 0; }
    float run (float x) noexcept
    {
        auto& s = state_[(size_t) at_];
        for (size_t k = 0; k < (size_t) sections_; ++k) { const float y = a_ * x + s[k]; s[k] = settled (x - a_ * y); x = y; }
        if (++at_ >= every_) at_ = 0;
        return x;
    }
    double delay() const noexcept { return sections_ * every_ * (1.0 - a_) / (1.0 + a_); } // of low notes, samples
private:
    std::array<std::array<float, kMost>, kLongest> state_ {};
    int every_ = 5, sections_ = 40, at_ = 0;
    float a_ = 0.6f;
};

// Another program: the wet sound goes down, the parts are set anew in silence, and it comes back.
class Changeover
{
public:
    void prepare (double fs) noexcept { step_ = (float) (kGrid / (0.012 * fs)); }
    void ask (int program, bool now) noexcept { want_ = program; if (now) { now_ = program; gain_ = last_ = 1.0f; place_ = 0; } }
    int program() const noexcept { return now_; }
    // True on the one step on which the new program takes over.
    bool tick() noexcept
    {
        last_ = gain_;
        if (want_ == now_) { gain_ = std::min (1.0f, gain_ + step_); return false; }
        gain_ = std::max (0.0f, gain_ - step_);
        if (gain_ > 0.0f || last_ > 0.0f) return false;
        now_ = want_; return true;
    }
    void process (float* l, float* r, int n) noexcept
    {
        if (last_ != 1.0f || gain_ != 1.0f) for (int i = 0; i < n; ++i) { const float g = last_ + (gain_ - last_) * (float) (place_ + i) / kGrid; l[i] *= g; r[i] *= g; }
        place_ = (place_ + n) % kGrid;
    }
private:
    int now_ = 0, want_ = 0, place_ = 0;
    float gain_ = 1.0f, last_ = 1.0f, step_ = 0.1f;
};
} // namespace mr::reverb::boutique
