#pragma once
// What the engine is wired from: ramps, delays whose length can change while
// they run, the crossover, and the master section. Internal to the engine.
//
// prepare() runs off the audio thread and may allocate. Nothing else does.

#include "Engine.h"
#include "../dsp/core/Dsp.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
 #include <immintrin.h>
#endif

namespace mr::engine
{
// Decaying filters and reverbs end in denormal numbers, which are many times
// slower to compute. Restores the caller's setting.
class FlushDenormals
{
public:
#if defined(__SSE2__) || defined(_M_X64)
    FlushDenormals() noexcept : saved_ (_mm_getcsr()) { _mm_setcsr (saved_ | 0x8040u); }
    ~FlushDenormals()                                 { _mm_setcsr (saved_); }
private:
    unsigned saved_;
#elif defined(__aarch64__)
    FlushDenormals() noexcept { __asm__ volatile ("mrs %0, fpcr" : "=r" (saved_)); set (saved_ | (1ull << 24)); }
    ~FlushDenormals()         { set (saved_); }
private:
    static void set (unsigned long long v) noexcept { __asm__ volatile ("msr fpcr, %0" : : "r" (v)); }
    unsigned long long saved_ = 0;
#else
    FlushDenormals() noexcept {}
    ~FlushDenormals() {}
#endif
    FlushDenormals (const FlushDenormals&) = delete;
    FlushDenormals& operator= (const FlushDenormals&) = delete;
};

constexpr float kSilentDb = -96.0f;     // the bottom of every fader is silence
constexpr float kLoudestDb = 24.0f;

inline float faderGain (float db) noexcept { return db <= kSilentDb ? 0.0f : (float) dsp::dbToGain (db); }

// Balance: the centre leaves both sides alone, the far ends silence one of them.
inline float panLeft (float pan) noexcept  { return pan <= 0.0f ? 1.0f : (float) std::cos (0.5 * dsp::kPi * std::min (pan, 1.0f)); }
inline float panRight (float pan) noexcept { return panLeft (-pan); }

// Any sample that is NaN, infinite or beyond `limit`. It compares bit patterns,
// because fast-math builds are allowed to assume that NaN does not exist.
inline bool anyBeyond (const float* x, int n, float limit) noexcept
{
    const uint32_t bound = std::bit_cast<uint32_t> (limit);
    uint32_t bad = 0;
    for (int i = 0; i < n; ++i) bad |= (uint32_t) ((std::bit_cast<uint32_t> (x[i]) & 0x7fffffffu) > bound);
    return bad != 0;
}

inline float peakOf (const float* l, const float* r, int n) noexcept
{
    float p = 0.0f;
    for (int i = 0; i < n; ++i) p = std::max (p, std::max (std::abs (l[i]), std::abs (r[i])));
    return p;
}

inline void copyTo (float* to, const float* from, int n) noexcept { std::memcpy (to, from, sizeof (float) * (size_t) n); }
inline void clear (float* x, int n) noexcept                      { std::memset (x, 0, sizeof (float) * (size_t) n); }

// Eases a straight fade in and out. shape (x) + shape (1 - x) = 1, so a cross
// fade between two equal signals stays invisible.
inline float shape (float x) noexcept { return x * x * (3.0f - 2.0f * x); }

// A straight line to a target in a fixed time, if wanted after a delay.
class Ramp
{
public:
    void snap (float v) noexcept { value_ = target_ = v; left_ = wait_ = 0; }
    void glide (float target, int samples, int wait = 0) noexcept
    {
        if (target == target_) return;
        target_ = target;
        if (value_ == target) { left_ = wait_ = 0; return; }
        // Still closed and waiting for something: a new target does not change that.
        wait_ = left_ > 0 && value_ == 0.0f ? std::max (wait, wait_) : std::max (0, wait);
        left_ = std::max (1, samples);
        step_ = (target_ - value_) / (float) left_;
    }
    float next() noexcept
    {
        if (left_ == 0) return value_;
        if (wait_ > 0) { --wait_; return value_; }
        value_ = --left_ == 0 ? target_ : value_ + step_;
        return value_;
    }
    float value() const noexcept            { return value_; }
    float target() const noexcept           { return target_; }
    bool  moving() const noexcept           { return left_ != 0; }
    bool  restsAt (float v) const noexcept  { return left_ == 0 && value_ == v; }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 0.0f;
    int left_ = 0, wait_ = 0;
};

// Whole-sample stereo delay that lines up signals of different latency. A new
// length is faded in, and only once enough of the past has been recorded: until
// then the old length goes on, so a change never opens a gap.
class AlignDelay
{
public:
    void prepare (int maxDelay, int maxBlock, int fadeSamples)
    {
        size_t n = 64;
        while (n < (size_t) maxDelay + (size_t) maxBlock + 1) n <<= 1;
        for (auto& d : data_) d.assign (n, 0.0f);
        mask_ = n - 1;
        maxDelay_ = (int) n - maxBlock - 1;
        fade_ = std::max (1, fadeSamples);
        write_ = 0;
        setDelay (0, true);
    }

    int maxDelay() const noexcept { return maxDelay_; }

    // `restart`: forget the past and use the new length at once.
    void setDelay (int samples, bool restart) noexcept
    {
        want_ = std::clamp (samples, 0, maxDelay_);
        if (! restart) return;
        now_ = want_;
        next_ = -1;
        if (now_ > 0) begin(); else recording_ = false;
    }

    // Carries on from a shorter line. Copies, so it can run on the audio thread.
    void takeOver (const AlignDelay& older) noexcept
    {
        now_ = older.now_; next_ = older.next_; want_ = older.want_; at_ = older.at_;
        recording_ = older.recording_; filled_ = older.filled_;
        if (! recording_) return;
        const size_t n = std::min (data_[0].size(), older.data_[0].size());
        for (size_t c = 0; c < 2; ++c)
            for (size_t k = 1; k <= n; ++k) data_[c][(write_ - k) & mask_] = older.data_[c][(older.write_ - k) & older.mask_];
        filled_ = std::min (filled_, (int) n);
    }

    // In place is fine.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        if (! recording_)
        {
            if (want_ == 0)
            {
                if (outL != inL) copyTo (outL, inL, n);
                if (outR != inR) copyTo (outR, inR, n);
                return;
            }
            begin();
        }

        const size_t base = write_;
        const bool enough = filled_ >= want_;
        put (data_[0], inL, n);
        put (data_[1], inR, n);
        write_ = (write_ + (size_t) n) & mask_;
        filled_ = std::min (filled_ + n, 1 << 30);

        if (next_ < 0 && want_ != now_ && enough) { next_ = want_; at_ = 0; }
        int i = 0;
        for (; next_ >= 0 && i < n; ++i)
        {
            const float s = shape ((float) ++at_ / (float) fade_);
            const size_t a = (base + (size_t) i - (size_t) now_) & mask_, b = (base + (size_t) i - (size_t) next_) & mask_;
            outL[i] = data_[0][a] + s * (data_[0][b] - data_[0][a]);
            outR[i] = data_[1][a] + s * (data_[1][b] - data_[1][a]);
            if (at_ >= fade_) { now_ = next_; next_ = -1; }
        }
        if (i < n)
        {
            get (data_[0], base + (size_t) i - (size_t) now_, outL + i, n - i);
            get (data_[1], base + (size_t) i - (size_t) now_, outR + i, n - i);
        }
        if (now_ == 0 && want_ == 0 && next_ < 0) recording_ = false;
    }

private:
    // Zeros in front of the first sample, not what an earlier use left behind.
    void begin() noexcept
    {
        for (auto& d : data_) std::fill (d.begin(), d.end(), 0.0f);
        recording_ = true;
        filled_ = 0;
    }
    void put (std::vector<float>& d, const float* x, int n) noexcept
    {
        const size_t first = std::min ((size_t) n, d.size() - write_);
        std::memcpy (d.data() + write_, x, sizeof (float) * first);
        std::memcpy (d.data(), x + first, sizeof (float) * ((size_t) n - first));
    }
    void get (const std::vector<float>& d, size_t from, float* x, int n) const noexcept
    {
        from &= mask_;
        const size_t first = std::min ((size_t) n, d.size() - from);
        std::memcpy (x, d.data() + from, sizeof (float) * first);
        std::memcpy (x + first, d.data(), sizeof (float) * ((size_t) n - first));
    }

    std::array<std::vector<float>, 2> data_;
    size_t mask_ = 0, write_ = 0;
    int maxDelay_ = 0, fade_ = 1;
    int now_ = 0, next_ = -1, want_ = 0, at_ = 0, filled_ = 0;
    bool recording_ = false;
};

// Fourth-order Linkwitz-Riley crossover. low + high is an all-pass: the level is
// flat at every frequency, so a split signal can be put together again. Which
// output is heard is a mix of three weights, which makes the switch a fade.
class BandSplit
{
public:
    static constexpr int kStep = 16;

    void snap (Band band, double hz) noexcept
    {
        for (int b = 0; b < 3; ++b) weight_[(size_t) b].snap (b == (int) band ? 1.0f : 0.0f);
        octave_.snap ((float) std::log2 (hz));
        for (auto& c : channels_) for (auto& f : c) f.reset();
        stale_ = true;
    }
    void glide (Band band, double hz, int samples) noexcept
    {
        for (int b = 0; b < 3; ++b) weight_[(size_t) b].glide (b == (int) band ? 1.0f : 0.0f, samples);
        octave_.glide ((float) std::log2 (hz), std::max (1, samples / kStep));
    }
    void process (float* l, float* r, int n, double fs) noexcept
    {
        if (weight_[0].restsAt (1.0f))
        {
            // Not in use. The filters start from rest when they are next.
            if (! resting_) { for (auto& c : channels_) for (auto& f : c) f.reset(); resting_ = true; }
            if (octave_.moving()) { octave_.snap (octave_.target()); stale_ = true; }
            return;
        }
        resting_ = false;
        for (int i = 0; i < n; ++i)
        {
            if (stale_ || (octave_.moving() && --until_ <= 0))
            {
                const double hz = std::exp2 ((double) octave_.next());
                for (auto& c : channels_) for (auto& f : c) f.set (fs, hz, 0.70710678118654752);
                until_ = kStep;
                stale_ = false;
            }
            const float full = weight_[0].next(), low = weight_[1].next(), high = weight_[2].next();
            l[i] = split (channels_[0], l[i], full, low, high);
            r[i] = split (channels_[1], r[i], full, low, high);
        }
    }

private:
    using Channel = std::array<dsp::Svf, 3>;   // both outputs share the first stage
    static float split (Channel& c, float x, float full, float low, float high) noexcept
    {
        const auto first = c[0].process (x);
        const double lo = c[1].process (first.low).low, hi = c[2].process (first.high).high;
        return (float) (full * (double) x + low * lo + high * hi);
    }

    std::array<Channel, 2> channels_;
    std::array<Ramp, 3> weight_;
    Ramp octave_;
    int until_ = 0;
    bool stale_ = true, resting_ = true;
};

// Five bands on the main output. A band that is off is a band at 0 dB, so
// switching one is a move like any other.
class MasterEq
{
public:
    static constexpr int kStep = 16;
    using Bands = std::array<GlobalSettings::EqBand, 5>;

    void prepare (double sampleRate) noexcept
    {
        fs_ = sampleRate;
        glide_ = std::max (1, (int) (0.03 * fs_ / kStep));
        for (auto& b : bands_) b = {};
    }
    void set (const Bands& wanted, bool atOnce) noexcept
    {
        for (size_t i = 0; i < bands_.size(); ++i)
        {
            Band& b = bands_[i];
            const auto& w = wanted[i];
            const float db = w.on ? w.db : 0.0f, octave = std::log2 (w.hz), sharp = std::log2 (w.q);
            // An idle band has no sound of its own yet: it takes its place first.
            if (atOnce || ! b.running) { b.octave.snap (octave); b.sharp.snap (sharp); }
            else { b.octave.glide (octave, glide_); b.sharp.glide (sharp, glide_); }
            if (atOnce) b.db.snap (db); else b.db.glide (db, glide_);
            if (! b.running && ! b.db.restsAt (0.0f)) { b.running = b.stale = true; b.idle = 0; b.filter[0].reset(); b.filter[1].reset(); }
        }
    }
    void process (float* l, float* r, int n) noexcept
    {
        for (size_t k = 0; k < bands_.size(); ++k)
        {
            Band& b = bands_[k];
            if (! b.running) continue;
            for (int i = 0; i < n; ++i)
            {
                if (b.stale || --b.until <= 0)
                {
                    if (b.stale || b.octave.moving() || b.sharp.moving() || b.db.moving()) design (b, k);
                    b.stale = false;
                    b.until = kStep;
                }
                l[i] = (float) b.filter[0].process (l[i]);
                r[i] = (float) b.filter[1].process (r[i]);
            }
            // At 0 dB the filter passes everything, but what it still holds has
            // to ring out before it can be left alone.
            b.idle = b.db.restsAt (0.0f) ? b.idle + n : 0;
            if (b.idle > (int) fs_) b.running = false;
        }
    }

private:
    struct Band { Ramp octave, sharp, db; std::array<dsp::Biquad, 2> filter; bool running = false, stale = true; int until = 0, idle = 0; };
    void design (Band& b, size_t index) noexcept
    {
        const double hz = std::exp2 ((double) b.octave.next()), q = std::exp2 ((double) b.sharp.next()), db = b.db.next();
        for (auto& f : b.filter)
        {
            if (index == 0) f.lowShelf (fs_, hz, q, db);
            else if (index == 4) f.highShelf (fs_, hz, q, db);
            else f.peak (fs_, hz, q, db);
        }
    }

    double fs_ = 48000.0;
    int glide_ = 1;
    std::array<Band, 5> bands_;
};

// A studio preamplifier in front of the equaliser. Three kinds of iron and glass:
//
//   Console   an input transformer whose core is filled by the lows (what the winding has to give for that is lost: the lower and louder, the more), then one
//             transistor stage in class A that stands a little beside its middle
//   Tube      one triode: the grid holds back on one side soon, the other side runs into its cut-off late
//   Tape      highs lifted before the oxide and let down behind it, so that they are the first to be full; a little bump where the head is as long as the wave
//
// Drive changes how full it is and not how loud: every stage is measured with a tone of its own and set right again. Off, not one bit is changed.
class MasterPre
{
public:
    static constexpr int kStep = 32;
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; for (auto& s : side_) { s = {}; s.over.setFactor (fs_ > 80000.0 ? 2 : 4); } until_ = 0; runs_ = false; }
    void set (const GlobalSettings::Pre& p, bool atOnce) noexcept
    {
        const int glide = (int) (0.03 * fs_); wanted_ = p.type; on_ = p.on; if (atOnce || ! runs_) type_ = p.type; const float share = p.on && type_ == wanted_ ? 1.0f : 0.0f;
        const auto to = [&] (Ramp& r, float v) { if (atOnce || ! runs_) r.snap (v); else r.glide (v, glide); }; to (drive_, p.drive); to (tone_, p.tone); to (level_, dsp::dbToGain (p.levelDb)); if (atOnce) share_.snap (share); else share_.glide (share, glide);
    }
    void process (float* l, float* r, int n) noexcept
    {
        if (share_.restsAt (0.0f)) { if (on_ && type_ != wanted_) { type_ = wanted_; share_.glide (1.0f, (int) (0.03 * fs_)); } if (share_.restsAt (0.0f)) { runs_ = false; return; } }
        if (! runs_) { runs_ = true; until_ = 0; for (auto& s : side_) { const int factor = s.over.factor(); s = {}; s.over.setFactor (factor); } }
        float* const x[2] { l, r };
        for (int i = 0; i < n; ++i)
        {
            if (--until_ < 0) { until_ = kStep - 1; design(); }
            const float share = share_.next(), level = level_.next(); drive_.next(); tone_.next(); now_ += glide_ * (want_ - now_); even_ += glide_ * (evenWant_ - even_); low_ += glide_ * (lowWant_ - low_); high_ += glide_ * (highWant_ - high_);
            for (int c = 0; c < 2; ++c) { const double wet = play (side_[(size_t) c], x[c][i]); x[c][i] += share * ((float) wet * level - x[c][i]); }
        }
    }

private:
    struct Side { dsp::Oversampler over; double core = 0.0, lift = 0.0, drop = 0.0, bumpA = 0.0, bumpB = 0.0, rest = 0.0, tilt = 0.0; };
    static double stage (int type, double u) noexcept
    {
        if (type == 0) { const double a = u + 0.16, b = std::abs (a); return a / std::sqrt (std::sqrt (1.0 + b * b * b * b)); }
        if (type == 1) return u > 0.0 ? (1.0 - std::exp (-1.25 * u)) / 1.25 : u > -2.2 ? u * (1.0 + 0.10 * u) : -2.2 * 0.78;
        const double a = u * u; return u * (27.0 + a) / (27.0 + 9.0 * a) * (a < 9.0 ? 1.0 : 0.0) + (a < 9.0 ? 0.0 : u > 0.0 ? 1.0 : -1.0);
    }
    void design() noexcept
    {
        const double d = std::clamp ((double) drive_.value(), 0.0, 10.0), g = std::pow (10.0, (-9.0 + 2.9 * d) / 20.0); want_ = g;
        // Two tones, a loud one that peaks at -12 dBFS and what is left of it when it has rung for a while, come out as loud as they went in, taken together.
        double even = 1.0; for (const double peak : { 0.25, 0.07 }) { double in = 0.0, out = 0.0, mean = 0.0, y[24]; for (int k = 0; k < 24; ++k) { const double v = peak * std::sin (6.283185307179586 * k / 24.0); y[k] = stage (type_, g * v); mean += y[k] / 24.0; in += v * v; } for (double v : y) out += (v - mean) * (v - mean); even *= std::sqrt (std::sqrt (in / std::max (1.0e-12, out))); } evenWant_ = even;
        const double t = std::clamp ((double) tone_.value(), -5.0, 5.0); lowWant_ = std::pow (10.0, -0.9 * t / 20.0); highWant_ = std::pow (10.0, 0.9 * t / 20.0);
        pivot_ = 1.0 - std::exp (-6.283185307179586 * 800.0 / fs_); dc_ = 1.0 - std::exp (-6.283185307179586 * 6.0 / fs_); shelf_ = 1.0 - std::exp (-6.283185307179586 * 3200.0 / fs_); leak_ = 6.283185307179586 * 14.0 / fs_; full_ = 6.283185307179586 * 60.0 / fs_;
        bump_ = 2.0 * std::sin (3.141592653589793 * 62.0 / fs_); glide_ = 1.0 - std::exp (-1.0 / (0.010 * fs_)); if (now_ <= 0.0) { now_ = want_; even_ = evenWant_; low_ = lowWant_; high_ = highWant_; }
    }
    double play (Side& s, double x) noexcept
    {
        double v = x * now_;
        if (type_ == 0)
        {
            // The voltage at the winding, added up, is what the core holds. The more of it, the more current it takes, and that is missing behind the source.
            const double held = s.core, takes = 0.045 * held + 0.55 * held * held * held; v -= takes; s.core += full_ * v - leak_ * held;
        }
        else if (type_ == 2) { s.lift += shelf_ * (v - s.lift); v += 0.9 * (v - s.lift); }
        const int type = type_; double y = s.over.process (v, [type] (double u) noexcept { return stage (type, u); });
        if (type_ == 2)
        {
            // (1 + 0.9 h) taken back again: h is what lies above the shelf.
            const double a = (y + 0.9 * (1.0 - shelf_) * s.drop) / (1.0 + 0.9 * (1.0 - shelf_)); s.drop += shelf_ * (a - s.drop); y = a; const double high = y - s.bumpA - 1.1 * s.bumpB; s.bumpB += bump_ * high; s.bumpA += bump_ * s.bumpB; y += 0.16 * s.bumpB;
        }
        s.rest += dc_ * (y - s.rest); y = (y - s.rest) * even_; s.tilt += pivot_ * (y - s.tilt); return low_ * s.tilt + high_ * (y - s.tilt);
    }
    double fs_ = 48000.0, want_ = 1.0, now_ = 0.0, even_ = 1.0, evenWant_ = 1.0, low_ = 1.0, lowWant_ = 1.0, high_ = 1.0, highWant_ = 1.0, pivot_ = 0.1, dc_ = 0.001, shelf_ = 0.3, leak_ = 0.0, full_ = 0.0, bump_ = 0.0, glide_ = 0.01;
    int type_ = 0, wanted_ = 0, until_ = 0; bool on_ = false, runs_ = false; std::array<Side, 2> side_; Ramp share_, drive_, tone_, level_;
};

// The compressor of the output: both sides together, peaks, a knee of 6 dB. The reduction itself is
// smoothed, so its times are the same however far the sound goes over.
class MasterComp
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reduction_ = 0.0; }
    void set (const GlobalSettings::Comp& c, bool atOnce) noexcept
    {
        threshold_ = c.thresholdDb; slope_ = 1.0 - 1.0 / std::max (1.0, (double) c.ratio);
        press_ = 1.0 - std::exp (-1000.0 / (std::max (0.05, (double) c.attackMs) * fs_)); let_ = 1.0 - std::exp (-1000.0 / (std::max (5.0, (double) c.releaseMs) * fs_));
        const float share = c.on ? c.mix : 0.0f; const int glide = (int) (0.03 * fs_);
        if (atOnce) { share_.snap (share); makeup_.snap (c.makeupDb); } else { share_.glide (share, glide); makeup_.glide (c.makeupDb, glide); }
    }
    void process (float* l, float* r, int n) noexcept
    {
        if (share_.restsAt (0.0f)) { reduction_ = 0.0; return; }
        for (int i = 0; i < n; ++i)
        {
            const double over = 20.0 * std::log10 (std::max ({ (double) std::abs (l[i]), (double) std::abs (r[i]), 1.0e-6 })) - threshold_;
            const double wanted = over <= -3.0 ? 0.0 : over >= 3.0 ? slope_ * over : slope_ * (over + 3.0) * (over + 3.0) / 12.0;
            reduction_ += (wanted > reduction_ ? press_ : let_) * (wanted - reduction_); if (reduction_ < 1.0e-6) reduction_ = 0.0;
            const double g = std::exp (0.11512925464970228 * ((double) makeup_.next() - reduction_)); const auto k = (float) (1.0 + (double) share_.next() * (g - 1.0));
            l[i] *= k; r[i] *= k;
        }
    }
    float pressedDb() const noexcept { return (float) reduction_; }

private:
    double fs_ = 48000.0, threshold_ = 0.0, slope_ = 0.0, press_ = 1.0, let_ = 1.0, reduction_ = 0.0;
    Ramp share_, makeup_;
};

// Keeps the main output below full scale. No look-ahead, so no latency: the gain
// drops on the very sample that would exceed the ceiling, holds for longer than
// half a cycle of the lowest note, and recovers slowly. Below the ceiling it
// changes nothing, not even the last bit.
class SafetyLimiter
{
public:
    static constexpr float kCeiling = 0.966f;    // -0.3 dBFS

    void prepare (double sampleRate) noexcept
    {
        hold_ = (int) (0.02 * sampleRate);
        recover_ = 1.0 - std::exp (-1.0 / (0.15 * sampleRate));
        gain_ = 1.0; left_ = 0;
    }
    void process (float* l, float* r, int n, bool on) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float peak = std::max (std::abs (l[i]), std::abs (r[i]));
            if (left_ > 0) --left_;
            else if (gain_ < 1.0) { gain_ += recover_ * (1.0 - gain_); if (gain_ > 0.99999) gain_ = 1.0; }
            if (on && peak * gain_ > kCeiling) { gain_ = (double) kCeiling / peak; left_ = hold_; }
            if (gain_ < 1.0) { l[i] = (float) (l[i] * gain_); r[i] = (float) (r[i] * gain_); }
        }
    }

    float pressedDb() const noexcept { return gain_ < 1.0 ? (float) (-20.0 * std::log10 (gain_)) : 0.0f; }

private:
    // Double: in single precision the last steps towards 1 round to nothing.
    double gain_ = 1.0, recover_ = 0.0;
    int hold_ = 0, left_ = 0;
};

// Peak meter that falls slowly enough for a display to see every peak.
inline void updateMeter (std::atomic<float>& meter, float peak, float fall) noexcept
{
    const float held = meter.load (std::memory_order_relaxed) * fall;
    const float shown = std::max (peak, held);
    meter.store (shown < 1.0e-7f ? 0.0f : shown, std::memory_order_relaxed);
}

// A knob's travel 0..1 against the value it stands for.
inline double travelOf (const ParamSpec& s, double value) noexcept
{
    if (! (s.max > s.min)) return 0.0;
    const double x = std::clamp ((value - s.min) / ((double) s.max - s.min), 0.0, 1.0);
    return s.skew == 1.0f || s.skew <= 0.0f ? x : std::pow (x, (double) s.skew);
}
inline double valueAt (const ParamSpec& s, double travel) noexcept
{
    const double x = std::clamp (travel, 0.0, 1.0);
    return s.min + ((double) s.max - s.min) * (s.skew == 1.0f || s.skew <= 0.0f ? x : std::pow (x, 1.0 / s.skew));
}
inline bool isDiscrete (const ParamSpec& s) noexcept { return s.unit == Unit::choice || s.unit == Unit::onOff; }
} // namespace mr::engine
