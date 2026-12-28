#pragma once
// Small parts of the reverbs that are asked for by name: lines side by side, their losses, all-passes side by side, a
// chain of all-passes, a slower clock with its filters, a pre-delay. No network is in here; every block has one of its
// own, drawn at the head of its file.
#include "Parts.h"

#include <cstring>
#include <initializer_list>

namespace mr::reverb::icon
{
inline double toGain (double seconds, double decay) noexcept { return decay >= kNever ? 1.0 : std::pow (10.0, -3.0 * seconds / std::max (decay, 0.01)); }
inline int prime (double wanted) noexcept
{
    for (int n = std::max (5, (int) std::lround (wanted)) | 1;; n += 2) { bool is = true; for (int d = 3; d * d <= n && is; d += 2) is = n % d != 0; if (is) return n; }
}

// N lines of memory side by side. Every length glides to its goal, by at most a third of a sample per sample, and may
// be swayed. Whole samples are read as they are.
template <int N>
class Bank
{
public:
    void prepare (double longest) { size_t n = 64; while ((double) n < longest + 16.0) n <<= 1; mask_ = (uint32_t) n - 1; stride_ = n + 80; mem_.assign (stride_ * N, 0.0f); for (auto& g : goal_) g = 8.0; clear(); }
    void clear() noexcept { std::fill (mem_.begin(), mem_.end(), 0.0f); at_ = 0; for (int i = 0; i < N; ++i) { pos_[i] = goal_[i] + sway_[i]; step_[i] = 0.0; } }
    void length (int i, double samples) noexcept { goal_[i] = std::clamp (samples, 4.0, (double) mask_ - 8.0); }
    void sway (int i, double samples) noexcept { sway_[i] = samples; }
    double goal (int i) const noexcept { return goal_[i]; }
    void jump() noexcept { for (int i = 0; i < N; ++i) { pos_[i] = at (i); step_[i] = 0.0; } }
    // Once per grid step.
    void tick() noexcept { for (int i = 0; i < N; ++i) { const double d = std::clamp (at (i) - pos_[i], -0.33 * kGrid, 0.33 * kGrid); step_[i] = std::abs (d) < 1.0e-9 ? 0.0 : d / kGrid; } }
    void read (float* __restrict out) noexcept { for (int i = 0; i < N; ++i) { out[i] = one (i, pos_[i]); pos_[i] += step_[i]; } }
    void write (const float* __restrict in) noexcept { for (int i = 0; i < N; ++i) mem_[stride_ * (size_t) i + (at_ & mask_)] = settled (in[i]); ++at_; }
    // What went into line i `samples` ago, 1 is the last one.
    float tap (int i, int samples) const noexcept { return mem_[stride_ * (size_t) i + ((at_ - (uint32_t) samples) & mask_)]; }

private:
    double at (int i) const noexcept { return std::clamp (goal_[i] + sway_[i], 3.0, (double) mask_ - 6.0); }
    float one (int lane, double place) const noexcept
    {
        const int i = (int) place; const float f = (float) (place - i); const float* const m = mem_.data() + stride_ * (size_t) lane; const uint32_t p = at_ - (uint32_t) i;
        const float b = m[p & mask_]; if (f == 0.0f) return b;
        const float a = m[(p + 1) & mask_], c = m[(p - 1) & mask_], e = m[(p - 2) & mask_];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    std::vector<float> mem_ = std::vector<float> (64 * N, 0.0f);
    size_t stride_ = 64; uint32_t mask_ = 63, at_ = 0;
    double pos_[N] {}, goal_[N] {}, sway_[N] {}, step_[N] {};
};

// What every line has to lose per pass at low, middle and high frequencies, so that all of them fade together.
template <int N>
class Losses
{
public:
    void clear() noexcept { for (int i = 0; i < N; ++i) a_[i] = b_[i] = 0.0f; }
    void corners (double fs, double lowHz, double highHz) noexcept { fs_ = fs; kl_ = (float) (1.0 - std::exp (-2.0 * kPi * lowHz / fs)); kh_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (highHz, 0.45 * fs) / fs)); }
    // `low`, `high`: the decay down there and up there against the middle.
    void set (int i, double samples, double decay, double low, double high) noexcept
    {
        const double t = samples / fs_, m = toGain (t, decay), l = decay >= kNever ? 1.0 : toGain (t, decay * low), h = decay >= kNever ? 1.0 : toGain (t, decay * high);
        want_[0][i] = (float) h; want_[1][i] = (float) (m - h); want_[2][i] = (float) (l - m);
    }
    void jump() noexcept { for (int c = 0; c < 3; ++c) for (int i = 0; i < N; ++i) k_[c][i] = want_[c][i]; }
    void tick() noexcept { for (int c = 0; c < 3; ++c) for (int i = 0; i < N; ++i) k_[c][i] += 0.05f * (want_[c][i] - k_[c][i]); }
    void process (float* __restrict x) noexcept
    {
        for (int i = 0; i < N; ++i) { a_[i] = settled (a_[i] + kh_ * (x[i] - a_[i])); b_[i] = settled (b_[i] + kl_ * (x[i] - b_[i])); x[i] = k_[0][i] * x[i] + k_[1][i] * a_[i] + k_[2][i] * b_[i]; }
    }
    // Decay that the filter of line i really gives at a frequency.
    double decay (int i, double samples, double hz) const noexcept
    {
        const double w = 2.0 * kPi * hz / fs_, c = std::cos (w), s = std::sin (w); double re = want_[0][i], im = 0.0;
        for (const auto& [gain, k] : { std::pair { (double) want_[1][i], (double) kh_ }, std::pair { (double) want_[2][i], (double) kl_ } }) { const double p = 1.0 - (1.0 - k) * c, q = (1.0 - k) * s, n = gain * k / (p * p + q * q); re += n * p; im -= n * q; }
        const double db = 10.0 * std::log10 (re * re + im * im); return db > -1.0e-6 ? kNever : -60.0 * samples / fs_ / db;
    }

private:
    alignas (32) float k_[3][N] {}, want_[3][N] {}, a_[N] {}, b_[N] {};
    float kl_ = 0.0f, kh_ = 1.0f; double fs_ = 48000.0;
};

// One all-pass per lane.
template <int N>
class Passes
{
public:
    Bank<N> line;
    void clear() noexcept { line.clear(); }
    void process (float* __restrict x, float g) noexcept
    {
        alignas (32) float d[N], v[N]; line.read (d);
        for (int i = 0; i < N; ++i) { v[i] = x[i] - g * d[i]; x[i] = d[i] + g * v[i]; }
        line.write (v);
    }
};

// One line, one all-pass, a chain of them.
class Line
{
public:
    void prepare (double longest) { size_t n = 32; while ((double) n < longest + 8.0) n <<= 1; d_.assign (n, 0.0f); mask_ = (uint32_t) n - 1; w_ = 0; }
    void clear() noexcept { std::fill (d_.begin(), d_.end(), 0.0f); w_ = 0; }
    void write (float x) noexcept { d_[w_++ & mask_] = settled (x); }
    float at (int samples) const noexcept { return d_[(w_ - (uint32_t) samples) & mask_]; }
    float read (double place) const noexcept
    {
        const int i = (int) place; const float f = (float) (place - i), a = at (i - 1), b = at (i), c = at (i + 1), e = at (i + 2);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    int room() const noexcept { return (int) mask_ - 6; }

private:
    std::vector<float> d_ = std::vector<float> (32, 0.0f);
    uint32_t mask_ = 31, w_ = 0;
};
template <int K>
class Chain
{
public:
    void prepare (double fs, const std::array<double, (size_t) K>& ms, double most = 1.0) { fs_ = fs; ms_ = ms; for (int k = 0; k < K; ++k) line_[k].prepare (0.001 * ms[(size_t) k] * most * fs + 4.0); scale (1.0); }
    void scale (double s) noexcept { for (int k = 0; k < K; ++k) n_[k] = std::min (prime (0.001 * ms_[(size_t) k] * s * fs_), line_[k].room()); }
    void clear() noexcept { for (auto& l : line_) l.clear(); }
    float process (float x, float g) noexcept { for (int k = 0; k < K; ++k) { const float d = line_[k].at (n_[k]), v = x - g * d; line_[k].write (v); x = d + g * v; } return x; }

private:
    Line line_[K]; std::array<double, (size_t) K> ms_ {}; int n_[K] {}; double fs_ = 48000.0;
};

// Two channels at a part of the host's rate, as close to `wanted` as whole parts allow, behind filters of eighth order.
class SlowClock
{
public:
    void prepare (double fs, double wanted, double edge) noexcept
    {
        by_ = std::max (1, (int) std::lround (fs / wanted)); constexpr double q[4] { 0.50979558, 0.60134489, 0.89997622, 2.5629154 };
        for (auto* set : { &in_, &out_ }) for (auto& side : *set) for (size_t k = 0; k < 4; ++k) side[k].set (fs, std::min (edge, 0.42 * fs / by_), q[k]);
        inner_ = fs / by_; clear();
    }
    void clear() noexcept { for (auto* set : { &in_, &out_ }) for (auto& side : *set) for (auto& f : side) f.reset(); count_ = 0; was_[0] = was_[1] = now_[0] = now_[1] = 0.0; }
    double rate() const noexcept { return inner_; }
    // `net (l, r, outL, outR)` runs once per tick of the slower clock.
    template <typename Net>
    void process (const float* l, const float* r, float* outL, float* outR, int n, Net&& net) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            double a = l[i], b = r[i]; for (auto& f : in_[0]) a = f.process (a).low; for (auto& f : in_[1]) b = f.process (b).low;
            if (--count_ <= 0) { count_ = by_; was_[0] = now_[0]; was_[1] = now_[1]; float x = 0.0f, y = 0.0f; net ((float) a, (float) b, x, y); now_[0] = x; now_[1] = y; }
            const double f = 1.0 - (double) (count_ - 1) / by_; double u = was_[0] + f * (now_[0] - was_[0]), v = was_[1] + f * (now_[1] - was_[1]);
            for (auto& q : out_[0]) u = q.process (u).low; for (auto& q : out_[1]) v = q.process (v).low;
            outL[i] = (float) u; outR[i] = (float) v;
        }
    }

private:
    std::array<std::array<dsp::Svf, 4>, 2> in_, out_;
    int by_ = 2, count_ = 0; double inner_ = 24000.0, was_[2] {}, now_[2] {};
};

// One pole for two channels whose corner glides on the grid.
class SoftPole
{
public:
    void prepare (double fs) noexcept { fs_ = fs; pitch_.prepare (fs, 25.0); }
    void clear() noexcept { for (auto& p : p_) p.reset(); }
    void set (double hz, bool now) noexcept { pitch_.set (std::log2 (hz)); if (now) { pitch_.snap(); tune(); } }
    void tick() noexcept { if (pitch_.resting()) return; pitch_.tick(); tune(); }
    float low (int c, float x) noexcept { return (float) p_[c].low (x); }
    float high (int c, float x) noexcept { return (float) p_[c].high (x); }

private:
    void tune() noexcept { for (auto& p : p_) p.set (fs_, std::exp2 ((double) pitch_.end())); }
    dsp::OnePole p_[2]; Glide pitch_; double fs_ = 48000.0;
};

// Bass, middle and treble of two channels. The filters stand still while a knob moves, only their shares are changed.
class Shares
{
public:
    void prepare (double fs, double lowHz, double midHz, double highHz) noexcept { fs_ = fs; for (auto* g : { &bass_, &mid_, &treble_, &ring_ }) g->prepare (fs, 25.0); corners (lowHz, highHz); for (auto& f : band_) f.set (fs, midHz, 0.6); }
    void corners (double lowHz, double highHz) noexcept { for (int c = 0; c < 2; ++c) { low_[c].set (fs_, lowHz); high_[c].set (fs_, highHz); edge_[(size_t) c].set (fs_, lowHz, 3.0); edge_[(size_t) c + 2].set (fs_, highHz, 3.0); } }
    void clear() noexcept { for (int c = 0; c < 2; ++c) { low_[c].reset(); high_[c].reset(); band_[(size_t) c].reset(); } for (auto& e : edge_) e.reset(); }
    // In dB. `ring`: how much both corners stand out, 0 to 1.
    void set (double bass, double mid, double treble, double ring, bool now) noexcept { bass_.set (dsp::dbToGain (bass) - 1.0); mid_.set ((dsp::dbToGain (mid) - 1.0) / 0.6); treble_.set (dsp::dbToGain (treble) - 1.0); ring_.set (ring); if (now) for (auto* g : { &bass_, &mid_, &treble_, &ring_ }) g->snap(); }
    void tick() noexcept { for (auto* g : { &bass_, &mid_, &treble_, &ring_ }) g->tick(); }
    void process (float& l, float& r) noexcept
    {
        const float b = bass_.next(), m = mid_.next(), t = treble_.next(), q = ring_.next(); float* const side[2] { &l, &r };
        for (size_t c = 0; c < 2; ++c)
        {
            const double x = *side[c]; double y = x + b * low_[c].low (x) + t * high_[c].high (x); if (m != 0.0f) y += m * band_[c].process (x).band; if (q > 0.0f) y += q * (edge_[c].process (x).band + edge_[c + 2].process (x).band); *side[c] = (float) y;
        }
    }

private:
    dsp::OnePole low_[2], high_[2]; std::array<dsp::Svf, 2> band_; std::array<dsp::Svf, 4> edge_; Glide bass_, mid_, treble_, ring_; double fs_ = 48000.0;
};

// A number that eases to its goal on the grid. It is written and read like a float.
class Ease
{
public:
    Ease (double v = 0.0) noexcept : now_ ((float) v), goal_ ((float) v) {}
    Ease& operator= (double v) noexcept { goal_ = (float) v; return *this; }
    operator float() const noexcept { return now_; }
    float goal() const noexcept { return goal_; }
    void tick() noexcept { now_ += 0.05f * (goal_ - now_); }
    void jump() noexcept { now_ = goal_; }

private:
    float now_, goal_;
};

// A length that is turned while it sounds: never faster than a third of a sample per sample.
class Slide
{
public:
    void set (double samples, bool now) noexcept { goal_ = samples; if (now) { at_ = goal_; step_ = 0.0; } }
    void tick() noexcept { const double d = goal_ - at_; step_ = std::abs (d) < 1.0e-9 ? 0.0 : std::clamp (d, -0.33 * kGrid, 0.33 * kGrid) / kGrid; if (step_ == 0.0) at_ = goal_; }
    double next() noexcept { const double v = at_; at_ += step_; return v; }
    bool rests() const noexcept { return step_ == 0.0; }

private:
    double at_ = 8.0, goal_ = 8.0, step_ = 0.0;
};

// K places in the lines of both sides, each with a height. A row that is asked for while another one sounds comes up beside
// it, and what is asked for meanwhile waits until that is done: places that jump would be heard as clicks.
template <int K>
class Places
{
public:
    struct Row { int at[2][K] {}; float tall[2][K] {}; };
    Row next;                            // filled in by the block, then go()
    void prepare (double fs, double ms) noexcept { step_ = (float) (1000.0 / (ms * fs)); }
    void go (bool now) noexcept { if (now) { row_ = next; mix_ = 1.0f; } }
    // Once per sample.
    void tick() noexcept
    {
        if (mix_ < 1.0f) { mix_ = std::min (1.0f, mix_ + step_); return; }
        if (++count_ < 32) return;       // what the dials ask for comes in steps anyway
        count_ = 0; if (std::memcmp (&next, &row_, sizeof (Row)) != 0) { was_ = row_; row_ = next; mix_ = 0.0f; }
    }
    float read (int c, const Line& l) const noexcept
    {
        float x = 0.0f; for (int k = 0; k < K; ++k) x += row_.tall[c][k] * l.at (row_.at[c][k]); if (mix_ >= 1.0f) return x;
        float y = 0.0f; for (int k = 0; k < K; ++k) y += was_.tall[c][k] * l.at (was_.at[c][k]); return y + mix_ * (x - y);
    }

private:
    Row row_, was_; float mix_ = 1.0f, step_ = 0.001f; int count_ = 0;
};

// One place that goes over to another in the same way.
class Hop
{
public:
    void prepare (double fs, double ms) noexcept { step_ = (float) (1000.0 / (ms * fs)); }
    void set (int samples, bool now) noexcept { next_ = samples; if (now) { at_ = samples; mix_ = 1.0f; } }
    void tick() noexcept { if (mix_ < 1.0f) mix_ = std::min (1.0f, mix_ + step_); else if (next_ != at_) { was_ = at_; at_ = next_; mix_ = 0.0f; } }
    float read (const Line& l, int more = 0) const noexcept { const int most = l.room(); const float x = l.at (std::min (most, at_ + more)); if (mix_ >= 1.0f) return x; const float y = l.at (std::min (most, was_ + more)); return y + mix_ * (x - y); }

private:
    int at_ = 1, was_ = 1, next_ = 1; float mix_ = 1.0f, step_ = 0.001f;
};

// Decay of a loop of `seconds` that loses `gain` per turn.
inline double decayOf (double seconds, double gain) noexcept { return gain >= 0.99999 ? kNever : -3.0 * seconds / std::log10 (std::max (gain, 1.0e-6)); }
// Height of a part `share` of the sound beside the rest behind one pole at `k` per sample.
inline double shelfed (double share, double k, double hz, double fs) noexcept { const double w = 2.0 * kPi * hz / fs, a = 1.0 - (1.0 - k) * std::cos (w), b = (1.0 - k) * std::sin (w), n = (1.0 - share) * k / (a * a + b * b); return std::hypot (share + n * a, n * b); }

// Another programme: the wet sound goes down, the parts are set anew in silence, and it comes back.
class Change
{
public:
    void prepare (double fs) noexcept { step_ = (float) (kGrid / (0.010 * fs)); rise_ = (float) (1.0 / (0.012 * fs)); }
    void ask (int program, bool now) noexcept { want_ = program; if (now) { now_ = program; gain_ = last_ = entry_ = 1.0f; place_ = 0; } }
    int program() const noexcept { return now_; }
    bool going() const noexcept { return want_ != now_; }                    // another one has been asked for and the old one still sounds
    bool tick() noexcept // true on the step on which the new one takes over
    {
        last_ = gain_; if (want_ == now_) { gain_ = std::min (1.0f, gain_ + step_); return false; }
        gain_ = std::max (0.0f, gain_ - step_); if (gain_ > 0.0f || last_ > 0.0f) return false; now_ = want_; entry_ = 0.0f; return true;
    }
    // For what goes into lines that were emptied at the change, once per sample: its first sample would come back as a click.
    float enter() noexcept { if (entry_ >= 1.0f) return 1.0f; entry_ = std::min (1.0f, entry_ + rise_); return entry_ * entry_ * (3.0f - 2.0f * entry_); }
    void process (float* l, float* r, int n) noexcept
    {
        if (last_ != 1.0f || gain_ != 1.0f) for (int i = 0; i < n; ++i) { const float g = last_ + (gain_ - last_) * (float) (place_ + i) / kGrid; l[i] *= g; r[i] *= g; }
        place_ = (place_ + n) % kGrid;
    }

private:
    int now_ = 0, want_ = 0, place_ = 0; float gain_ = 1.0f, last_ = 1.0f, step_ = 0.1f, entry_ = 1.0f, rise_ = 0.002f;
};

// Longer tails hold more energy; most of that is taken back. `pass`: mean time once around, in seconds.
inline double evened (double pass, double decay) noexcept { return std::pow (1.0 - std::pow (10.0, -6.0 * pass / std::min (decay, 60.0)), 0.36); }

inline ParamSpec percent (std::string id, std::string name, float def, float min = 0.0f, float max = 100.0f) { return linear (std::move (id), std::move (name), Unit::percent, min, max, def); }
inline ParamSpec knob (std::string id, std::string name, float def)  { return linear (std::move (id), std::move (name), Unit::none, 0.0f, 10.0f, def); }
inline ParamSpec toggle (std::string id, std::string name, bool on)  { return { std::move (id), std::move (name), Unit::onOff, 0.0f, 1.0f, on ? 1.0f : 0.0f }; }
inline ParamSpec outLevel()                                          { return linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f); }
inline ParamSpec tailSwitch()                                        { return choices ("trails", "Trails", { "Off", "On" }, 1); }
} // namespace mr::reverb::icon
