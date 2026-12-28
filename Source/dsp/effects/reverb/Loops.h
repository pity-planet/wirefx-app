#pragma once
// What every recirculating network here is made of: loss filters, delay lines and
// all-passes in banks, one lane per line, written as plain loops over lanes so that
// the compiler turns them into vector code.
//
// Decay. A delay of t seconds has to lose 60 t / T dB, where T is the wanted time
// for 60 dB. Every delay inside a loop has a filter of its own that does just that
// at low, middle and high frequencies, the delay inside an all-pass included, so all
// resonances of a network fade together. The decay on the display is the sum of the
// delays over the sum of the losses of the filters that are really running.
//
// Size. A network whose decay is shorter than a few of its own round trips cannot
// fade evenly, and one with few resonances rings when the decay is long. So the
// delays shrink and grow with the decay. The change is a crossfade between two
// places in the same memory and costs no allocation.

#include "Block.h"

#include <initializer_list>

namespace mr::reverb
{
// --- delays that share no factor --------------------------------------------------
inline bool isPrime (int n) noexcept
{
    if (n < 4) return n > 1;
    if (n % 2 == 0) return false;
    for (int i = 3; i * i <= n; i += 2) if (n % i == 0) return false;
    return true;
}

// Hands out the nearest primes and none of them twice.
class Primes
{
public:
    explicit Primes (bool nextLarger = false) noexcept : larger_ (nextLarger) {}
    int take (double samples, int least = 17) noexcept
    {
        const int n = std::max (least, (int) std::lround (samples));
        int up = n, down = n, found = 0;
        for (; found == 0; ++up, --down)
        {
            if (isPrime (up) && isFree (up)) found = up;
            else if (down >= least && isPrime (down) && isFree (down)) found = down;
        }
        if (larger_) do ++found; while (! isPrime (found) || ! isFree (found));
        if (count_ < (int) used_.size()) used_[(size_t) count_++] = found;
        return found;
    }
private:
    bool isFree (int n) const noexcept { return std::find (used_.begin(), used_.begin() + count_, n) == used_.begin() + count_; }
    std::array<int, 128> used_ {};
    int count_ = 0;
    bool larger_;
};

// --- decay ------------------------------------------------------------------------
// Time for 60 dB in the middle, and how long bass and treble last against it.
struct Curve { double mid = 2.0, low = 1.0, lowHz = 250.0, high = 0.5, highHz = 4000.0; };

struct LossGains { float b0 = 1, b1 = 0, a1 = 0, c0 = 1, c1 = 0, d1 = 0; }; // low shelf with the gain in it, then high shelf

// First-order shelf with exact end gains and half of its decibels at the corner.
struct Shelf
{
    double b0, b1, a1;
    static Shelf low (double tangent, double db) noexcept  { const double s = std::pow (10.0, db / 40.0), a0 = 1.0 + tangent / s; return { (1.0 + tangent * s) / a0, (tangent * s - 1.0) / a0, (tangent / s - 1.0) / a0 }; }
    static Shelf high (double tangent, double db) noexcept { const double s = std::pow (10.0, db / 40.0), a0 = 1.0 + tangent * s; return { (s * tangent + s * s) / a0, (s * tangent - s * s) / a0, (tangent * s - 1.0) / a0 }; }
};

// A decay curve made ready for one sample rate; at() gives the filter of one delay.
class Decay
{
public:
    Decay (const Curve& c, double fs) noexcept : curve_ (c), fs_ (fs),
        lowTan_ (std::tan (kPi * std::min (c.lowHz, 0.45 * fs) / fs)), highTan_ (std::tan (kPi * std::min (c.highHz, 0.45 * fs) / fs)),
        rate_ (c.mid >= kNever ? 0.0 : 60.0 / c.mid)
    {
        for (int b = 0; b < kBands; ++b) cosine_[(size_t) b] = std::cos (2.0 * kPi * kBandHz[b] / fs);
    }

    // `lift` gives back treble, in dB, that interpolation takes from a moving line.
    LossGains at (double seconds, double lift = 0.0) const noexcept { return at (seconds, seconds, seconds, lift); }
    // For sections whose delay is not the same at low, middle and high frequencies.
    LossGains at (double lowSeconds, double midSeconds, double highSeconds, double lift) const noexcept
    {
        const double mid = rate_ * midSeconds, low = rate_ * lowSeconds / curve_.low, high = rate_ * highSeconds / curve_.high;
        const double g = std::pow (10.0, -mid / 20.0);
        const Shelf l = Shelf::low (lowTan_, mid - low), h = Shelf::high (highTan_, mid - high + std::min (lift, 0.5 * high));
        return { (float) (l.b0 * g), (float) (l.b1 * g), (float) l.a1, (float) h.b0, (float) h.b1, (float) h.a1 };
    }

    // Loss of a filter in a band, in dB.
    double loss (const LossGains& f, int band) const noexcept
    {
        const double c = 2.0 * cosine_[(size_t) band];
        const auto part = [c] (double b0, double b1, double a1) { return (b0 * b0 + b1 * b1 + b0 * b1 * c) / (1.0 + a1 * a1 + a1 * c); };
        return -10.0 * std::log10 (part (f.b0, f.b1, f.a1) * part (f.c0, f.c1, f.d1));
    }
    double cosine (int band) const noexcept { return cosine_[(size_t) band]; }
    double sampleRate() const noexcept      { return fs_; }
    const Curve& curve() const noexcept     { return curve_; }

private:
    Curve curve_;
    double fs_, lowTan_, highTan_, rate_;
    std::array<double, kBands> cosine_ {};
};

// Adds up delays and losses.
struct Balance
{
    double seconds = 0.0;
    std::array<double, kBands> extra {}, loss {};
    void add (const Decay& d, double delay, const LossGains& f, double lift = 0.0) noexcept
    {
        seconds += delay;
        for (int b = 0; b < kBands; ++b) loss[(size_t) b] += d.loss (f, b);
        // What interpolation takes grows with the fourth power of the frequency.
        loss[6] += lift; loss[5] += 0.066 * lift; loss[4] += 0.004 * lift;
    }
    double decay (int band) const noexcept { const auto b = (size_t) band; return loss[b] > 1.0e-7 ? 60.0 * (seconds + extra[b]) / loss[b] : kNever; }
};

// Mean loss at 8 kHz, in dB, of the four-point read of a place that wanders by
// `peak` samples around a whole number of samples.
inline double interpolationLoss (double peak, double fs) noexcept
{
    const double w = std::min (2.0 * kPi * 8000.0 / fs, 0.9 * kPi), half = 1.125 * std::cos (0.5 * w) - 0.125 * std::cos (1.5 * w);
    const double a = std::clamp (std::abs (peak), 0.0, 1.0);
    return -20.0 * std::log10 (half) * 16.0 * a * a * (1.0 / 3.0 - 0.5 * a + 0.2 * a * a);
}

// How much larger or smaller than listed the delays have to be. `modes` is the sum
// of the loop delays in seconds, which is also the number of resonances per hertz.
inline double sizeFor (double decay, double usual, double longest, double modes) noexcept
{
    if (decay < 12.0 * longest) return decay / (12.0 * longest);
    const auto needed = [] (double t) { return std::min (0.6, 0.35 * t); };
    return std::clamp (needed (decay) / std::max (modes, needed (usual)), 1.0, 6.0);
}

// --- banks ------------------------------------------------------------------------
constexpr int lanesFor (int n) noexcept { return n <= 2 ? n : (n + 7) / 8 * 8; }

// The crossfade from one set of delays to another, common to a whole network.
class Morph
{
public:
    void prepare (double fs) noexcept { step_ = (float) (1.0 / (0.05 * fs)); quick_ = (float) (1.0 / (0.01 * fs)); reset(); }
    void reset() noexcept             { at_ = 0.0f; busy_ = false; }
    void start (bool moves) noexcept  { at_ = 0.0f; busy_ = true; moves_ = moves; }
    bool busy() const noexcept        { return busy_; }
    float place() const noexcept      { return busy_ && moves_ ? at_ : 0.0f; }   // share of the new delays
    float filters() const noexcept    { return at_; }
    int  length() const noexcept      { return (int) (1.0f / (moves_ ? step_ : quick_)); }
    bool advance() noexcept // true on the last sample
    {
        if (! busy_) return false;
        at_ += moves_ ? step_ : quick_;
        if (at_ < 1.0f) return false;
        reset();
        return true;
    }
private:
    float at_ = 0.0f, step_ = 0.001f, quick_ = 0.01f;
    bool busy_ = false, moves_ = false;
};

template <int N>
class LossBank
{
public:
    static constexpr int P = lanesFor (N);
    void reset() noexcept { for (int i = 0; i < P; ++i) z1_[i] = z2_[i] = 0.0f; }
    void set (int lane, const LossGains& g) noexcept { goal_[lane] = g; }
    const LossGains& goal (int lane) const noexcept  { return goal_[lane]; }

    // Straight to the new filters, or there in `samples` equal steps.
    void go (int samples) noexcept
    {
        left_ = samples;
        const float k = samples > 0 ? 1.0f / (float) samples : 1.0f;
        for (int i = 0; i < N; ++i)
        {
            const LossGains& g = goal_[i];
            const float want[6] { g.b0, g.b1, g.a1, g.c0, g.c1, g.d1 };
            for (int c = 0; c < 6; ++c) step_[c][i] = (want[c] - k_[c][i]) * k;
            if (samples <= 0) for (int c = 0; c < 6; ++c) k_[c][i] = want[c];
        }
    }

    void process (float* __restrict x) noexcept
    {
        if (left_ > 0) glide();
        const float* __restrict b0 = k_[0]; const float* __restrict b1 = k_[1]; const float* __restrict a1 = k_[2];
        const float* __restrict c0 = k_[3]; const float* __restrict c1 = k_[4]; const float* __restrict d1 = k_[5];
        float* __restrict z1 = z1_; float* __restrict z2 = z2_;
        for (int i = 0; i < P; ++i)
        {
            const float y = b0[i] * x[i] + z1[i];
            z1[i] = settled (b1[i] * x[i] - a1[i] * y);
            const float w = c0[i] * y + z2[i];
            z2[i] = settled (c1[i] * y - d1[i] * w);
            x[i] = w;
        }
    }

private:
    void glide() noexcept
    {
        for (int c = 0; c < 6; ++c) for (int i = 0; i < P; ++i) k_[c][i] += step_[c][i];
        if (--left_ == 0) go (0);
    }
    alignas (32) float k_[6][P] {};
    alignas (32) float z1_[P] {};
    alignas (32) float z2_[P] {};
    alignas (32) float step_[6][P] {};
    std::array<LossGains, (size_t) P> goal_ {};
    int left_ = 0;
};

template <int N>
class DelayBank
{
public:
    static constexpr int P = lanesFor (N);

    void prepare (int longest)
    {
        int size = 64;
        while (size < longest + 8) size <<= 1;
        mask_ = (uint32_t) size - 1;
        // The odd distance keeps the lanes out of each other's way in the cache.
        stride_ = (size_t) size + 80;
        memory_.assign (stride_ * N, 0.0f);
        reset();
    }
    void reset() noexcept { std::fill (memory_.begin(), memory_.end(), 0.0f); at_ = 0; for (int i = 0; i < P; ++i) { sway_[i] = swayStep_[i] = 0.0f; } }

    void aim (int lane, int samples) noexcept { next_[lane] = samples; }
    int  aimed (int lane) const noexcept      { return next_[lane]; }
    bool moves() const noexcept               { for (int i = 0; i < N; ++i) if (next_[i] != now_[i]) return true; return false; }
    void arrive() noexcept                    { for (int i = 0; i < N; ++i) now_[i] = next_[i]; }
    int  length (int lane) const noexcept     { return now_[lane]; }

    // Lanes that are read between the samples. Offsets are set once per grid step.
    void moving (std::initializer_list<int> lanes) noexcept { count_ = 0; for (int l : lanes) mover_[count_++] = l; }
    void allMoving() noexcept                 { count_ = N; for (int i = 0; i < N; ++i) mover_[i] = i; }
    int  movers() const noexcept              { return count_; }
    int  mover (int i) const noexcept         { return mover_[i]; }
    void sway (int lane, float samples) noexcept
    {
        const float room = (float) std::min (now_[lane], next_[lane]) - 4.0f;
        const float to = std::clamp (samples, -room, (float) mask_ - 8.0f - (float) std::max (now_[lane], next_[lane]));
        if (to == 0.0f && std::abs (sway_[lane]) < 1.0e-4f) swayNow (lane, 0.0f); // rests exactly on a sample
        else swayStep_[lane] = (to - sway_[lane]) / kGrid;
    }
    void swayNow (int lane, float samples) noexcept { sway_[lane] = samples; swayStep_[lane] = 0.0f; }
    float offset (int lane) const noexcept    { return sway_[lane]; }

    // The sample written `delay` samples before the one that comes next.
    float tap (int lane, int delay) const noexcept { return line (lane)[(at_ - (uint32_t) delay) & mask_]; }
    // Four-point read at `delay` + `offset`; the parts are kept apart for the sake of precision.
    float between (int lane, int delay, float offset) const noexcept
    {
        const float whole = std::floor (offset), f = offset - whole;
        const float* const d = line (lane); const uint32_t t = at_ - (uint32_t) (delay + (int) whole);
        const float a = d[(t + 1) & mask_], b = d[t & mask_], c = d[(t - 1) & mask_], e = d[(t - 2) & mask_];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    void read (float* __restrict out, float share) const noexcept
    {
        for (int i = 0; i < N; ++i) out[i] = tap (i, now_[i]);
        if (share > 0.0f) for (int i = 0; i < N; ++i) out[i] += share * (tap (i, next_[i]) - out[i]);
        for (int m = 0; m < count_; ++m)
        {
            const int i = mover_[m];
            if (sway_[i] == 0.0f) continue; // on a sample: nothing to interpolate, nothing lost
            const float a = between (i, now_[i], sway_[i]);
            out[i] = share > 0.0f ? a + share * (between (i, next_[i], sway_[i]) - a) : a;
        }
    }
    void write (const float* __restrict in) noexcept
    {
        for (int i = 0; i < N; ++i) line (i)[at_ & mask_] = settled (in[i]);
        ++at_;
        for (int m = 0; m < count_; ++m) { const int i = mover_[m]; sway_[i] += swayStep_[i]; }
    }

private:
    float* line (int lane) noexcept             { return memory_.data() + stride_ * (size_t) lane; }
    const float* line (int lane) const noexcept { return memory_.data() + stride_ * (size_t) lane; }
    std::vector<float> memory_;
    size_t stride_ = 0;
    uint32_t mask_ = 0, at_ = 0;
    std::array<int, (size_t) P> now_ {}, next_ {}, mover_ {};
    alignas (32) float sway_[P] {};
    float swayStep_[P] {};
    int count_ = 0;
};

// One all-pass per lane: v = x - g d, y = g v + d, with the loss on the delay d.
template <int N>
class AllpassBank
{
public:
    static constexpr int P = lanesFor (N);
    void prepare (double fs, int longest, bool lossy) { delay.prepare (longest); lossy_ = lossy; gain_.prepare (fs, 25.0); }
    void reset() noexcept { delay.reset(); loss.reset(); }
    void gain (float g) noexcept { gain_.set (g); }
    void snap() noexcept { gain_.snap(); }
    void tick() noexcept { gain_.tick(); }

    void process (float* __restrict x, float share) noexcept
    {
        alignas (32) float d[P] {}, v[P];
        delay.read (d, share);
        if (lossy_) loss.process (d);
        const float g = gain_.next();
        for (int i = 0; i < P; ++i) { v[i] = x[i] - g * d[i]; x[i] = g * v[i] + d[i]; }
        delay.write (v);
    }

    DelayBank<N> delay;
    LossBank<N> loss;
private:
    Glide gain_;
    bool lossy_ = false;
};

// --- mixing without gain or loss ----------------------------------------------------
template <int N>
inline void hadamard (float* __restrict v) noexcept
{
    for (int h = 1; h < N; h *= 2)
        for (int i = 0; i < N; i += 2 * h)
            for (int j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
    const float k = N == 16 ? 0.25f : (N == 8 ? 0.35355339f : (N == 4 ? 0.5f : 0.70710678f));
    for (int i = 0; i < N; ++i) v[i] *= k;
}

// A reflection, then every output moves on by one line, so that no line feeds
// straight back into itself.
template <int N>
inline void reflectAndTurn (float* __restrict v) noexcept
{
    float s = 0.0f;
    for (int i = 0; i < N; ++i) s += v[i];
    s *= 2.0f / N;
    const float first = v[0];
    for (int i = 0; i + 1 < N; ++i) v[i] = v[i + 1] - s;
    v[N - 1] = first - s;
}

template <int N> struct HadamardMix { void operator() (float* v) const noexcept { hadamard<N> (v); } };
template <int N> struct TurnedMix   { void operator() (float* v) const noexcept { reflectAndTurn<N> (v); } };

// Four groups of four: Hadamard inside a group, a reflection between the groups.
struct GroupedMix
{
    void operator() (float* v) const noexcept
    {
        for (int g = 0; g < 16; g += 4) hadamard<4> (v + g);
        for (int i = 0; i < 4; ++i)
        {
            const float s = 0.5f * (v[i] + v[4 + i] + v[8 + i] + v[12 + i]);
            for (int g = 0; g < 16; g += 4) v[g + i] -= s;
        }
    }
};

// Two groups that mix on their own and hand each other a part of their energy.
template <int A, int B>
struct CoupledMix
{
    float c = 1.0f, s = 0.0f;
    void angle (double radians) noexcept { c = (float) std::cos (radians); s = (float) std::sin (radians); }
    void operator() (float* v) const noexcept
    {
        reflectAndTurn<A> (v); reflectAndTurn<B> (v + A);
        for (int i = 0; i < std::min (A, B); ++i) { const float x = v[i], y = v[A + i]; v[i] = c * x - s * y; v[A + i] = s * x + c * y; }
    }
};
} // namespace mr::reverb
