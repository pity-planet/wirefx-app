#include "StudioTank.h"

#include "Loops.h"
#include "Parts.h"
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using studio::between;
constexpr int N = 16;
constexpr double kSound = 343.0;                            // m/s

// Sixteen-point Hadamard matrix without gain or loss.
inline void mix (float* v) noexcept
{
#if defined (MR_STUDIO_AVX)
    __m256 a = _mm256_load_ps (v), b = _mm256_load_ps (v + 8);
    const auto fold = [] (__m256 x) noexcept
    {
        const __m256 one = _mm256_castsi256_ps (_mm256_setr_epi32 (0, (int) 0x80000000, 0, (int) 0x80000000, 0, (int) 0x80000000, 0, (int) 0x80000000));
        const __m256 two = _mm256_castsi256_ps (_mm256_setr_epi32 (0, 0, (int) 0x80000000, (int) 0x80000000, 0, 0, (int) 0x80000000, (int) 0x80000000));
        const __m256 four = _mm256_castsi256_ps (_mm256_setr_epi32 (0, 0, 0, 0, (int) 0x80000000, (int) 0x80000000, (int) 0x80000000, (int) 0x80000000));
        x = _mm256_add_ps (_mm256_moveldup_ps (x), _mm256_xor_ps (_mm256_movehdup_ps (x), one));
        x = _mm256_add_ps (_mm256_shuffle_ps (x, x, 0x44), _mm256_xor_ps (_mm256_shuffle_ps (x, x, 0xEE), two));
        return _mm256_add_ps (_mm256_permute2f128_ps (x, x, 0x00), _mm256_xor_ps (_mm256_permute2f128_ps (x, x, 0x11), four));
    };
    a = fold (a); b = fold (b);
    const __m256 k = _mm256_set1_ps (0.25f);
    _mm256_store_ps (v, _mm256_mul_ps (k, _mm256_add_ps (a, b)));
    _mm256_store_ps (v + 8, _mm256_mul_ps (k, _mm256_sub_ps (a, b)));
#else
    hadamard<N> (v);
#endif
}

// Two sums over the lines with signs of their own.
inline void gather (const float* v, const float* toL, const float* toR, float& l, float& r) noexcept
{
#if defined (MR_STUDIO_AVX)
    const __m256 a = _mm256_load_ps (v), b = _mm256_load_ps (v + 8);
    const __m256 x = _mm256_fmadd_ps (a, _mm256_load_ps (toL), _mm256_mul_ps (b, _mm256_load_ps (toL + 8)));
    const __m256 y = _mm256_fmadd_ps (a, _mm256_load_ps (toR), _mm256_mul_ps (b, _mm256_load_ps (toR + 8)));
    const __m256 h = _mm256_hadd_ps (x, y), k = _mm256_hadd_ps (h, h);
    const __m128 s = _mm_add_ps (_mm256_castps256_ps128 (k), _mm256_extractf128_ps (k, 1));
    l += _mm_cvtss_f32 (s); r += _mm_cvtss_f32 (_mm_shuffle_ps (s, s, 1));
#else
    float p[8] {}, q[8] {};
    for (int i = 0; i < 8; ++i) { p[i] = v[i] * toL[i] + v[i + 8] * toL[i + 8]; q[i] = v[i] * toR[i] + v[i + 8] * toR[i + 8]; }
    for (int i = 0; i < 8; ++i) { l += p[i]; r += q[i]; }
#endif
}

// --- sixteen delays that share one clock --------------------------------------------------
class Lines
{
public:
    void prepare (int longest)
    {
        int size = 64;
        while (size < longest + 24) size <<= 1;
        mask_ = (uint32_t) size - 1;
        stride_ = (size_t) size + kGuard + 80;             // the odd distance keeps the lanes apart in the cache
        memory_.assign (stride_ * N, 0.0f);
        reset();
    }
    void reset() noexcept
    {
        std::fill (memory_.begin(), memory_.end(), 0.0f);
        at_ = 0;
        for (int i = 0; i < N; ++i) sway_[i] = step_[i] = 0.0f;
    }
    void aim (int lane, int samples) noexcept { next_[lane] = std::clamp (samples, 24, (int) mask_ - 24); }
    int  length (int lane) const noexcept     { return now_[lane]; }
    int  aimed (int lane) const noexcept      { return next_[lane]; }
    bool moves() const noexcept               { for (int i = 0; i < N; ++i) if (next_[i] != now_[i]) return true; return false; }
    void arrive() noexcept                    { for (int i = 0; i < N; ++i) now_[i] = next_[i]; }

    // Where every line shall have wandered to at the end of this grid step, in samples.
    void sway (const float* samples, bool now = false) noexcept
    {
        for (int i = 0; i < N; ++i)
        {
            const float room = (float) std::min (now_[i], next_[i]) - 6.0f, far = (float) mask_ - 16.0f - (float) std::max (now_[i], next_[i]);
            const float to = std::clamp (samples[i], -room, std::max (far, 0.0f));
            step_[i] = now ? 0.0f : (to - sway_[i]) / kGrid;
            if (now) sway_[i] = to;
        }
    }

    float tap (int lane, int delay) const noexcept { return line (lane)[(at_ - (uint32_t) delay) & mask_]; }

    void read (float* __restrict out, float share) const noexcept
    {
        alignas (32) int32_t whole[N]; alignas (32) float part[N];
        for (int i = 0; i < N; ++i) { const float w = std::floor (sway_[i]); part[i] = sway_[i] - w; whole[i] = (int32_t) w; }
        const float* m = memory_.data();
        for (int i = 0; i < N; ++i, m += stride_) out[i] = between (m + ((at_ - (uint32_t) (now_[i] + whole[i] + 4)) & mask_), part[i]);
        if (share <= 0.0f) return;
        m = memory_.data();
        for (int i = 0; i < N; ++i, m += stride_) out[i] += share * (between (m + ((at_ - (uint32_t) (next_[i] + whole[i] + 4)) & mask_), part[i]) - out[i]);
    }
    void readStill (float* __restrict out, float share) const noexcept
    {
        for (int i = 0; i < N; ++i) out[i] = tap (i, now_[i]);
        if (share > 0.0f) for (int i = 0; i < N; ++i) out[i] += share * (tap (i, next_[i]) - out[i]);
    }
    void write (const float* __restrict in) noexcept
    {
        const uint32_t w = at_ & mask_;
        float* m = memory_.data() + w;
        for (int i = 0; i < N; ++i, m += stride_) *m = settled (in[i]);
        if (w < kGuard) { m = memory_.data() + w; for (int i = 0; i < N; ++i, m += stride_) m[mask_ + 1] = *m; }
        ++at_;
        for (int i = 0; i < N; ++i) sway_[i] += step_[i];
    }

private:
    static constexpr uint32_t kGuard = 8;                   // the first samples again behind the last
    const float* line (int lane) const noexcept { return memory_.data() + stride_ * (size_t) lane; }
    std::vector<float> memory_;
    size_t stride_ = 0;
    uint32_t mask_ = 0, at_ = 0;
    int now_[N] {}, next_[N] {};
    alignas (32) float sway_[N] {};
    alignas (32) float step_[N] {};
};

// Two sines per line, each with a rate of its own, as turning pointers.
class Wander
{
public:
    void prepare (double fs, uint32_t seed) noexcept
    {
        seconds_ = kGrid / fs; seed_ = seed;
        dsp::Noise n (seed);
        for (auto& s : speed_) for (float& v : s) v = (float) std::exp2 (0.75 * n.next());
        reset();
    }
    void reset() noexcept
    {
        dsp::Noise n (seed_ * 7u + 1u);
        for (int s = 0; s < 2; ++s) for (int i = 0; i < N; ++i) { const double p = kPi * n.next(); x_[s][i] = (float) std::cos (p); y_[s][i] = (float) std::sin (p); }
        turn();
    }
    void rate (double hz) noexcept { if (hz != hz_) { hz_ = hz; turn(); } }
    void tick (float* __restrict out, float depth) noexcept
    {
        for (int s = 0; s < 2; ++s)
        {
            float* __restrict x = x_[s]; float* __restrict y = y_[s]; const float* __restrict c = c_[s]; const float* __restrict d = d_[s];
            for (int i = 0; i < N; ++i)
            {
                const float a = c[i] * x[i] - d[i] * y[i], b = d[i] * x[i] + c[i] * y[i], k = 1.5f - 0.5f * (a * a + b * b);
                x[i] = k * a; y[i] = k * b;
            }
        }
        for (int i = 0; i < N; ++i) out[i] = depth * (0.6f * y_[0][i] + 0.4f * y_[1][i]);
    }
private:
    void turn() noexcept
    {
        for (int s = 0; s < 2; ++s)
            for (int i = 0; i < N; ++i)
            {
                const double w = 2.0 * kPi * hz_ * (s == 0 ? 0.85 : 1.37) * speed_[s][i] * seconds_;
                c_[s][i] = (float) std::cos (w); d_[s][i] = (float) std::sin (w);
            }
    }
    double seconds_ = 0.001, hz_ = 0.5;
    uint32_t seed_ = 1;
    alignas (32) float x_[2][N] {};
    alignas (32) float y_[2][N] {};
    alignas (32) float c_[2][N] {};
    alignas (32) float d_[2][N] {};
    alignas (32) float speed_[2][N] {};
};

// --- in front of the loop -------------------------------------------------------------------
// A delay that is written and read in stretches of up to kGrid samples.
class Strip
{
public:
    void prepare (int longest) { int n = 64; while (n < longest + 2 * kGrid) n <<= 1; mask_ = (uint32_t) n - 1; data_.assign ((size_t) n + kGrid, 0.0f); at_ = 0; }
    void reset() noexcept      { std::fill (data_.begin(), data_.end(), 0.0f); at_ = 0; }
    int  longest() const noexcept { return (int) mask_ - 2 * kGrid; }
    void write (const float* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const uint32_t w = (at_ + (uint32_t) i) & mask_;
            data_[w] = settled (x[i]);
            if (w < kGrid) data_[(size_t) w + mask_ + 1] = data_[w];
        }
        at_ += (uint32_t) n;
    }
    // Where the stretch written last (or about to be written, `ahead`) lay `delay` samples earlier.
    const float* read (int delay, int n) const noexcept         { return data_.data() + ((at_ - (uint32_t) (n + delay)) & mask_); }
    const float* before (int delay) const noexcept              { return data_.data() + ((at_ - (uint32_t) delay) & mask_); }
private:
    std::vector<float> data_ = std::vector<float> (64 + kGrid, 0.0f);
    uint32_t mask_ = 63, at_ = 0;
};

// A list of taps that turns into another one without a click.
template <int Most>
class Taps
{
public:
    void prepare (double fs, double fadeMs) noexcept { step_ = (float) (1000.0 / (fadeMs * fs)); }
    struct List { std::array<int, Most> delay {}; std::array<float, Most> gain {}; int count = 0; };
    List& next() noexcept          { return list_[now_ ^ 1]; }
    void start (bool now) noexcept { if (now) { now_ ^= 1; busy_ = false; } else { fade_ = 0.0f; busy_ = true; } }
    bool busy() const noexcept     { return busy_; }
    void process (const Strip& from, float* __restrict out, int n) noexcept
    {
        for (int i = 0; i < n; ++i) out[i] = 0.0f;
        sum (list_[now_], from, out, n);
        if (! busy_) return;
        float other[kGrid] {};
        sum (list_[now_ ^ 1], from, other, n);
        for (int i = 0; i < n; ++i) { out[i] += fade_ * (other[i] - out[i]); fade_ = std::min (1.0f, fade_ + step_); }
        if (fade_ >= 1.0f) { now_ ^= 1; busy_ = false; }
    }
private:
    static void sum (const List& l, const Strip& from, float* out, int n) noexcept { for (int k = 0; k < l.count; ++k) addScaled (out, from.read (l.delay[(size_t) k], n), l.gain[(size_t) k], n); }
    std::array<List, 2> list_;
    int now_ = 0;
    float fade_ = 0.0f, step_ = 0.001f;
    bool busy_ = false;
};

// All-passes in a row for one channel. A new length is faded in.
template <int K>
class Row
{
public:
    void prepare (double fs, int longest) { for (auto& s : strip_) s.prepare (longest); step_ = (float) (1.0 / (0.04 * fs)); gain_.prepare (fs, 30.0); }
    void reset() noexcept          { for (auto& s : strip_) s.reset(); busy_ = false; now_ = next_; gain_.snap(); }
    void aim (int k, double samples) noexcept { next_[(size_t) k] = std::clamp ((int) std::lround (samples), kGrid, strip_[(size_t) k].longest()); }
    void start (bool now) noexcept { if (now) { now_ = next_; busy_ = false; } else if (now_ != next_) { fade_ = 0.0f; busy_ = true; } }
    bool busy() const noexcept     { return busy_; }
    void gain (double g) noexcept  { gain_.set (g); }
    void tick() noexcept           { gain_.tick(); }
    void process (float* __restrict x, int n) noexcept
    {
        float g[kGrid], share[kGrid];
        for (int i = 0; i < n; ++i) g[i] = gain_.next();
        const bool fading = busy_;
        if (fading) for (int i = 0; i < n; ++i) { share[i] = fade_; fade_ = std::min (1.0f, fade_ + step_); }
        for (size_t k = 0; k < K; ++k)
        {
            const float* const d = strip_[k].before (now_[k]); const float* const e = strip_[k].before (next_[k]);
            float v[kGrid];
            if (fading) for (int i = 0; i < n; ++i) { const float y = d[i] + share[i] * (e[i] - d[i]); v[i] = x[i] - g[i] * y; x[i] = g[i] * v[i] + y; }
            else        for (int i = 0; i < n; ++i) { v[i] = x[i] - g[i] * d[i]; x[i] = g[i] * v[i] + d[i]; }
            strip_[k].write (v, n);
        }
        if (fading && fade_ >= 1.0f) { now_ = next_; busy_ = false; }
    }
private:
    std::array<Strip, K> strip_;
    std::array<int, K> now_ {}, next_ {};
    Glide gain_;
    float fade_ = 0.0f, step_ = 0.001f;
    bool busy_ = false;
};

// --- proportions ------------------------------------------------------------------------------
// Lengths against the mean, spread evenly on a logarithmic scale with some disorder, and dealt
// out so that neighbours in the matrix differ.
constexpr double kLine[N]  { 0.6031, 1.2287, 0.8093, 1.4713, 0.6857, 1.0891, 0.7649, 1.3411, 0.9157, 0.6397, 1.1593, 0.8623, 1.4051, 0.7211, 1.0289, 0.9719 };
constexpr double kFirst[N] { 0.5231, 0.3109, 0.4567, 0.2741, 0.5839, 0.3701, 0.4889, 0.2917, 0.4241, 0.6047, 0.3313, 0.4391, 0.2609, 0.5477, 0.3529, 0.3947 };
constexpr double kSecond[N]{ 0.1361, 0.2683, 0.1811, 0.2389, 0.1517, 0.2857, 0.2011, 0.1259, 0.2243, 0.1697, 0.1453, 0.2543, 0.1901, 0.3049, 0.1607, 0.2131 };
constexpr double kInside[N]{ 0.071, 0.533, 0.313, 0.127, 0.619, 0.229, 0.441, 0.181, 0.097, 0.577, 0.271, 0.367, 0.053, 0.487, 0.151, 0.402 };
constexpr double kRow[2][6] { { 0.00431, 0.00713, 0.01129, 0.01787, 0.00289, 0.02657 }, { 0.00457, 0.00673, 0.01193, 0.01709, 0.00313, 0.02531 } }; // s at 25 m
// Signs. In each pair the two sides are at right angles.
constexpr float kInL[N] { 1, -1, -1, 1, 1, 1, -1, -1, 1, -1, 1, 1, -1, 1, -1, -1 };
constexpr float kInR[N] { 1, 1, -1, -1, -1, 1, 1, -1, -1, -1, 1, -1, -1, -1, 1, -1 };
alignas (32) constexpr float kOutL[N] { 1, 1, -1, 1, -1, -1, 1, 1, 1, -1, -1, -1, 1, 1, -1, 1 };
alignas (32) constexpr float kOutR[N] { 1, -1, -1, -1, -1, 1, 1, -1, -1, -1, 1, -1, 1, 1, 1, -1 };
constexpr float kIn = 0.6f;                                 // of the taps inside the lines
alignas (32) constexpr float kInsideL[N] { -kIn, kIn, kIn, kIn, -kIn, kIn, -kIn, kIn, kIn, kIn, -kIn, -kIn, -kIn, -kIn, kIn, kIn };
alignas (32) constexpr float kInsideR[N] { kIn, kIn, kIn, -kIn, kIn, kIn, -kIn, -kIn, -kIn, kIn, -kIn, kIn, kIn, -kIn, -kIn, kIn };

constexpr int kEarly = 22, kOnset = 40;
struct Reflection { float seconds, gain; };                 // for a box one metre long
using Pattern = std::array<std::array<Reflection, kEarly>, 2>;

// Image sources of a box; the strongest ones for two microphones. After the first few the signs
// alternate at random, as the phase does at real walls: no comb filter in the bass.
Pattern reflectionsOf (StudioWalls walls)
{
    Pattern out {};
    dsp::Noise noise (0x51A7u + (uint32_t) walls);
    if (walls == StudioWalls::scatter)
    {
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < kEarly; ++k)
            {
                const double x = (k + 0.5 + 0.45 * noise.next()) / kEarly;
                out[(size_t) c][(size_t) k] = { (float) (0.0045 * x), (float) ((noise.next() > 0.0 ? 1.0 : -1.0) * std::exp (-1.6 * x)) };
            }
    }
    else
    {
        struct Box { double y, z, source[3], microphone[3], apart, keeps; };
        const Box b = walls == StudioWalls::concert ? Box { 0.61, 0.43, { 0.16, 0.27, 0.10 }, { 0.61, 0.325, 0.13 }, 0.11, 0.84 }
                    : walls == StudioWalls::chamber ? Box { 0.79, 0.67, { 0.21, 0.23, 0.29 }, { 0.72, 0.55, 0.37 }, 0.17, 0.92 }
                                                    : Box { 0.77, 0.51, { 0.23, 0.31, 0.21 }, { 0.66, 0.43, 0.27 }, 0.13, 0.78 };
        for (int c = 0; c < 2; ++c)
        {
            struct Image { double r, g; };
            std::vector<Image> images;
            const double at[3] { b.microphone[0], b.microphone[1] + (c == 0 ? -b.apart : b.apart), b.microphone[2] }, side[3] { 1.0, b.y, b.z };
            double direct = 0.0;
            for (int x = -3; x <= 3; ++x) for (int y = -3; y <= 3; ++y) for (int z = -3; z <= 3; ++z)
            {
                const int n[3] { x, y, z };
                double r2 = 0.0;
                for (int a = 0; a < 3; ++a) { const double p = n[a] * side[a] + (n[a] % 2 == 0 ? b.source[a] : side[a] - b.source[a]); r2 += (p - at[a]) * (p - at[a]); }
                const double r = std::sqrt (r2);
                const int order = std::abs (x) + std::abs (y) + std::abs (z);
                if (order == 0) direct = r; else images.push_back ({ r, std::pow (b.keeps, order) / r });
            }
            std::sort (images.begin(), images.end(), [] (const Image& p, const Image& q) { return p.g > q.g; });
            images.resize ((size_t) kEarly);
            std::sort (images.begin(), images.end(), [] (const Image& p, const Image& q) { return p.r < q.r; });
            for (size_t k = 0; k < images.size(); ++k)
                out[(size_t) c][k] = { (float) ((images[k].r - direct) / kSound), (float) (images[k].g * direct * (k < 3 || noise.next() > 0.0 ? 1.0 : -1.0)) };
        }
    }
    for (auto& side : out)
    {
        double e = 0.0;
        for (const auto& r : side) e += (double) r.gain * r.gain;
        for (auto& r : side) r.gain *= (float) std::sqrt (0.5 / e);
    }
    return out;
}
} // namespace

struct StudioTank::Core
{
    double fs = 48000.0;
    StudioTankSettings want;                                // as given
    StudioTankSettings s;                                   // the same, inside its limits
    bool dirty = true, lateDue = false, earlyDue = false, onsetDue = false;

    Strip inL, inR;
    std::array<Taps<kEarly>, 2> earlyTaps;
    std::array<Taps<kOnset>, 2> onsetTaps;
    std::array<Row<2>, 2> earlyRow;
    std::array<Row<6>, 2> row;
    std::array<Pattern, 4> patterns;

    Lines line, first, second;
    LossBank<N> lineLoss, firstLoss, secondLoss;
    Morph morph;
    Wander lineWander, firstWander;
    int insideNow[N] {}, insideNext[N] {};

    Cut lowCut { Cut::Kind::low }, highCut { Cut::Kind::high }, bandA { Cut::Kind::high }, bandB { Cut::Kind::high };
    Glide depth, density, earlyGain, lateGain, feed, spread, grit, send, turnBack;
    dsp::Noise noise { 0x7A31u };
    float followed = 0.0f, fall = 0.99f, listen = 0.01f;
    double ring = 0.0, scale = 1.0;                         // mean square in the lines; gain that evens out the decays
    int phase = 0, coarse = 0, quiet = 0, calm = 0;
    bool sleeping = false;
    float held[2][N] {};

    double earlyShare() const noexcept { return 0.45 * std::min (1.0, s.early); }

    void prepare (double rate)
    {
        fs = rate;
        const auto samples = [this] (double seconds) { return (int) (seconds * fs) + 64; };
        inL.prepare (samples (3.4)); inR.prepare (samples (3.4));
        for (auto& t : earlyTaps) t.prepare (fs, 60.0);
        for (auto& t : onsetTaps) t.prepare (fs, 80.0);
        for (auto& r : earlyRow) r.prepare (fs, samples (0.01));
        for (auto& r : row) r.prepare (fs, samples (0.06));
        for (int w = 0; w < 4; ++w) patterns[(size_t) w] = reflectionsOf ((StudioWalls) w);
        const double mean = 90.0 / kSound;
        line.prepare (samples (1.48 * mean + 0.004)); first.prepare (samples (0.61 * mean + 0.004)); second.prepare (samples (0.31 * mean));
        morph.prepare (fs);
        lineWander.prepare (fs, 0xA13Fu); firstWander.prepare (fs, 0x5C71u);
        lowCut.prepare (fs); highCut.prepare (fs); bandA.prepare (fs); bandB.prepare (fs);
        depth.prepare (fs, 120.0); density.prepare (fs, 30.0); earlyGain.prepare (fs, 15.0); lateGain.prepare (fs, 25.0);
        feed.prepare (fs, 20.0); spread.prepare (fs, 20.0); grit.prepare (fs, 30.0); send.prepare (fs, 30.0); turnBack.prepare (fs, 20.0);
        fall = (float) std::exp (-1.0 / (0.03 * fs)); listen = (float) (1.0 - std::exp (-kGrid / (0.06 * fs)));
        reset();
    }

    void reset() noexcept
    {
        inL.reset(); inR.reset();
        line.reset(); first.reset(); second.reset(); lineLoss.reset(); firstLoss.reset(); secondLoss.reset();
        lineWander.reset(); firstWander.reset(); morph.reset();
        lowCut.clear(); highCut.clear(); bandA.clear(); bandB.clear();
        noise = dsp::Noise (0x7A31u);
        followed = 0.0f; ring = 0.0; phase = coarse = calm = 0; quiet = 1 << 29; sleeping = false;
        apply (true);
        for (auto& r : earlyRow) r.reset();
        for (auto& r : row) r.reset();
        turnBack.snap (1.0);
        wander (true);
    }

    // --- settings ---
    void apply (bool now) noexcept
    {
        dirty = false;
        const StudioTankSettings before = s;
        const auto in = [] (double v, double lo, double hi) { return v > lo ? std::min (v, hi) : lo; };
        s = want;
        s.size = in (s.size, 2, 90); s.decay = s.decay > 60.0 ? kEndless : in (s.decay, 0.1, 60);
        s.lowDecay = in (s.lowDecay, 0.2, 3); s.lowHz = in (s.lowHz, 40, 1500); s.highDecay = in (s.highDecay, 0.05, 1); s.highHz = in (s.highHz, 500, 16000);
        s.preDelayMs = in (s.preDelayMs, 0, 1000); s.attackMs = in (s.attackMs, 0, 2000); s.shape = in (s.shape, -1, 1);
        s.diffusion = in (s.diffusion, 0, 1); s.density = in (s.density, 0, 1); s.modRate = in (s.modRate, 0.02, 8); s.modDepth = in (s.modDepth, 0, 1);
        s.early = in (s.early, 0, 2); s.earlySize = in (s.earlySize, 1, 80); s.late = in (s.late, 0, 2); s.width = in (s.width, 0, 1.5);
        s.lowCutHz = in (s.lowCutHz, 10, 2000); s.highCutHz = in (s.highCutHz, 500, 20000);

        const bool seventies = s.colour == StudioColour::seventies, eighties = s.colour == StudioColour::eighties;
        lowCut.set (s.lowCutHz, s.lowCutHz > 10.5, now);
        highCut.set (std::min (s.highCutHz, 0.45 * fs), s.highCutHz < 19900.0, now);
        bandA.set (seventies ? 6800.0 : 10500.0, seventies || eighties, now); bandB.set (seventies ? 8200.0 : 10500.0, seventies || eighties, now);
        grit.set (eighties ? 0.0011 : 0.0);
        spread.set (s.width); earlyGain.set (s.early); feed.set (earlyShare()); send.set (s.hold ? 0.0 : 1.0);
        density.set (0.72 * s.density);
        for (auto& r : row) r.gain (0.74 * std::sqrt (s.diffusion));
        for (auto& r : earlyRow) r.gain (0.5 * s.diffusion);
        const double rate = s.modRate * (seventies ? 1.5 : 1.0), room = std::clamp (std::sqrt (s.size / 25.0), 0.35, 1.3);
        lineWander.rate (rate); firstWander.rate (1.31 * rate);
        depth.set (0.0009 * fs * s.modDepth * room * std::pow (0.5 / std::max (rate, 0.1), 0.7) * (seventies ? 2.2 : 1.0));

        lateDue = lateDue || now || s.size != before.size || s.decay != before.decay || s.lowDecay != before.lowDecay || s.lowHz != before.lowHz
               || s.highDecay != before.highDecay || s.highHz != before.highHz || s.colour != before.colour || s.hold != before.hold || s.attackMs != before.attackMs;
        earlyDue = earlyDue || now || s.earlySize != before.earlySize || s.walls != before.walls || s.preDelayMs != before.preDelayMs;
        onsetDue = onsetDue || now || s.attackMs != before.attackMs || s.shape != before.shape || s.preDelayMs != before.preDelayMs;
        lateGain.set (s.late * scale);
        build (now);
        if (now) for (Glide* g : { &grit, &spread, &earlyGain, &feed, &send, &density, &depth, &lateGain }) g->snap();
    }

    void build (bool now) noexcept
    {
        if (earlyDue && (now || (! earlyTaps[0].busy() && ! earlyTaps[1].busy())))
        {
            earlyDue = false;
            for (size_t c = 0; c < 2; ++c)
            {
                auto& l = earlyTaps[c].next();
                l.count = kEarly;
                for (size_t k = 0; k < kEarly; ++k)
                {
                    const Reflection& r = patterns[(size_t) s.walls][c][k];
                    l.delay[k] = std::clamp ((int) std::lround ((0.001 * s.preDelayMs + r.seconds * s.earlySize) * fs), 0, inL.longest());
                    l.gain[k] = r.gain;
                }
                earlyTaps[c].start (now);
                earlyRow[c].aim (0, (c == 0 ? 0.00171 : 0.00183) * fs); earlyRow[c].aim (1, (c == 0 ? 0.00397 : 0.00371) * fs);
                earlyRow[c].start (now);
            }
        }
        if (onsetDue && (now || (! onsetTaps[0].busy() && ! onsetTaps[1].busy())))
        {
            onsetDue = false;
            dsp::Noise random (0x3D0Bu);
            for (auto& t : onsetTaps)
            {
                auto& l = t.next();
                l.count = s.attackMs < 0.5 ? 1 : std::clamp ((int) (s.attackMs / 4.0), 3, kOnset);
                double sum = 0.0;
                for (size_t k = 0; k < (size_t) l.count; ++k)
                {
                    const double x = l.count == 1 ? 0.0 : std::clamp ((k + 0.5 + 0.42 * random.next()) / l.count, 0.0, 1.0);
                    // rising: with the square of the time; falling: 30 dB over it
                    const double g = s.shape >= 0.0 ? (1.0 - s.shape) + s.shape * x * x * 2.0 : std::pow (10.0, 1.5 * s.shape * x);
                    l.delay[k] = std::clamp ((int) std::lround (0.001 * (s.preDelayMs + s.attackMs * x) * fs), 0, inL.longest());
                    l.gain[k] = (float) (g * (l.count == 1 || random.next() > 0.0 ? 1.0 : -1.0));
                    sum += g * g;
                }
                for (size_t k = 0; k < (size_t) l.count; ++k) l.gain[k] *= (float) (1.0 / std::sqrt (sum));
                t.start (now);
            }
        }
        if (lateDue && (now || (! morph.busy() && ! row[0].busy() && ! row[1].busy())))
        {
            lateDue = false;
            const bool seventies = s.colour == StudioColour::seventies;
            // A tail shorter than a few of its own round trips would fall in steps.
            // One that lasts long needs more resonances than a small room has, or it rings.
            const double lasts = std::min (s.decay, 60.0), least = 6.0 * std::sqrt (lasts), size = std::clamp (s.size, least, std::max (0.13 * lasts * kSound, least)), mean = size / kSound;
            Curve curve { s.hold ? kNever : s.decay, s.lowDecay, s.lowHz, s.highDecay * (seventies ? 0.75 : 1.0), s.highHz * (seventies ? 0.7 : 1.0) };
            const Decay decay (curve, fs);
            double all = 0.0;
            const auto place = [&] (Lines& lines, LossBank<N>& loss, const double* ratio)
            {
                for (int i = 0; i < N; ++i)
                {
                    lines.aim (i, (int) std::lround (ratio[i] * mean * fs));
                    const double t = lines.aimed (i) / fs;
                    loss.set (i, decay.at (t));
                    all += t;
                }
            };
            place (line, lineLoss, kLine); place (first, firstLoss, kFirst); place (second, secondLoss, kSecond);
            for (int i = 0; i < N; ++i) insideNext[i] = std::max (2, (int) (kInside[i] * line.aimed (i)));
            const bool moves = line.moves() || first.moves() || second.moves();
            if (now) morph.reset(); else morph.start (moves);
            const int samples = now ? 0 : morph.length();
            lineLoss.go (samples); firstLoss.go (samples); secondLoss.go (samples);
            if (now) arrive();
            const double small = std::clamp (std::sqrt (size / 25.0), 0.45, 1.5);
            for (size_t c = 0; c < 2; ++c) { for (int k = 0; k < 6; ++k) row[c].aim (k, kRow[c][k] * small * fs); row[c].start (now); }
            // Sustained sound comes out about as loud whatever the decay, long tails a little louder.
            const double kept = std::pow (10.0, -6.0 * all / N / std::min (s.decay, 14.0));
            scale = 0.62 * std::pow ((1.0 - kept) / (2.0 * std::max (kept, 0.02)), 0.4);
            lateGain.set (s.late * scale);
        }
    }
    void arrive() noexcept { line.arrive(); first.arrive(); second.arrive(); for (int i = 0; i < N; ++i) insideNow[i] = insideNext[i]; }

    // --- while it runs ---
    void wander (bool now) noexcept
    {
        alignas (32) float a[N], b[N];
        const float d = depth.end();
        lineWander.tick (a, d); firstWander.tick (b, 0.5f * d);
        if (s.colour == StudioColour::eighties)             // moved in steps of a quarter sample, every 2.7 ms, as slow processors did
        {
            const int every = std::max (1, (int) (0.0027 * fs / kGrid));
            if (++coarse >= every || now) { coarse = 0; for (int i = 0; i < N; ++i) { held[0][i] = 0.25f * std::round (4.0f * a[i]); held[1][i] = 0.25f * std::round (4.0f * b[i]); } }
            line.sway (held[0], now); first.sway (held[1], now);
        }
        else { line.sway (a, now); first.sway (b, now); }
    }

    void tick() noexcept
    {
        if (dirty) apply (false);
        else if (lateDue || earlyDue || onsetDue) build (false);
        lowCut.tick(); highCut.tick(); bandA.tick(); bandB.tick();
        for (Glide* g : { &depth, &density, &earlyGain, &lateGain, &feed, &spread, &grit, &send, &turnBack }) g->tick();
        for (auto& r : earlyRow) r.tick();
        for (auto& r : row) r.tick();
        wander (false);
        // Without loss the sound could pile up for ever: above -3 dBFS the loop gives way.
        const double loud = std::sqrt (ring) * 4.0 * scale / 0.7;
        turnBack.set (1.0 - 0.2 * std::clamp (loud - 1.0, 0.0, 1.0));
        calm = ring < 1.0e-15 ? calm + 1 : 0;
        if (quiet > (int) ((0.001 * (s.preDelayMs + s.attackMs) + 0.1) * fs) && calm * kGrid > (int) (0.6 * fs)) sleeping = true;
    }

    void run (const float* l, const float* r, float* earlyL, float* earlyR, float* lateL, float* lateR, int n, const float* loopL, const float* loopR) noexcept
    {
        float xl[kGrid], xr[kGrid], el[kGrid], er[kGrid], tl[kGrid], tr[kGrid];
        float most = 0.0f;
        for (int i = 0; i < n; ++i) most = std::max (most, std::max (std::abs (l[i]), std::abs (r[i])));
        if (loopL != nullptr) for (int i = 0; i < n; ++i) most = std::max (most, std::max (std::abs (loopL[i]), std::abs (loopR[i])));
        if (most > 1.0e-7f) { quiet = 0; if (sleeping) { sleeping = false; calm = 0; } } else quiet = std::min (quiet + n, 1 << 29);
        if (sleeping)
        {
            for (int i = 0; i < n; ++i) earlyL[i] = earlyR[i] = lateL[i] = lateR[i] = 0.0f;
            return;
        }

        for (int i = 0; i < n; ++i) { xl[i] = l[i]; xr[i] = r[i]; }
        lowCut.process (xl, xr, n); bandA.process (xl, xr, n); bandB.process (xl, xr, n);
        if (grit.end() != 0.0f || ! grit.resting())         // converters whose noise follows the level
            for (int i = 0; i < n; ++i)
            {
                followed = settled (std::max (followed * fall, std::max (std::abs (xl[i]), std::abs (xr[i]))));
                const float g = grit.next() * followed;
                xl[i] += g * (float) noise.next(); xr[i] += g * (float) noise.next();
            }
        inL.write (xl, n); inR.write (xr, n);
        earlyTaps[0].process (inL, el, n); earlyTaps[1].process (inR, er, n);
        earlyRow[0].process (el, n); earlyRow[1].process (er, n);
        onsetTaps[0].process (inL, tl, n); onsetTaps[1].process (inR, tr, n);
        for (int i = 0; i < n; ++i)
        {
            const float g = send.next(), f = feed.next();
            tl[i] = g * (tl[i] + f * el[i]); tr[i] = g * (tr[i] + f * er[i]);
        }
        row[0].process (tl, n); row[1].process (tr, n);
        if (loopL != nullptr) for (int i = 0; i < n; ++i) { tl[i] += loopL[i]; tr[i] += loopR[i]; }

        alignas (32) float v[N] {}, d[N], u[N], in[N];
        for (int t = 0; t < n; ++t)
        {
            const float share = morph.place(), g = density.next(), back = turnBack.next();
            line.read (v, share);
            for (int i = 0; i < N; ++i) in[i] = line.tap (i, insideNow[i]);
            if (share > 0.0f) for (int i = 0; i < N; ++i) in[i] += share * (line.tap (i, insideNext[i]) - in[i]);
            lineLoss.process (v);
            first.read (d, share); firstLoss.process (d);
            for (int i = 0; i < N; ++i) { u[i] = v[i] - g * d[i]; v[i] = g * u[i] + d[i]; }
            first.write (u);
            second.readStill (d, share); secondLoss.process (d);
            for (int i = 0; i < N; ++i) { u[i] = v[i] - 0.85f * g * d[i]; v[i] = 0.85f * g * u[i] + d[i]; }
            second.write (u);
            float a = 0.0f, b = 0.0f;
            gather (v, kOutL, kOutR, a, b); gather (in, kInsideL, kInsideR, a, b);
            mix (v);
            const float p = 0.25f * tl[t], q = 0.25f * tr[t];
            for (int i = 0; i < N; ++i) v[i] = back * v[i] + p * kInL[i] + q * kInR[i];
            line.write (v);
            if (morph.advance()) arrive();
            tl[t] = a; tr[t] = b;
        }
        double sum = 0.0;
        for (int i = 0; i < N; ++i) sum += (double) v[i] * v[i];
        if (phase + n >= kGrid) ring += listen * (sum / N - ring);

        highCut.process (tl, tr, n);
        for (int i = 0; i < n; ++i)
        {
            const float e = earlyGain.next(), g = lateGain.next(), w = spread.next(), m = 0.5f * (1.0f + w), o = 0.5f * (1.0f - w);
            earlyL[i] = e * (m * el[i] + o * er[i]); earlyR[i] = e * (m * er[i] + o * el[i]);
            lateL[i] = g * (m * tl[i] + o * tr[i]); lateR[i] = g * (m * tr[i] + o * tl[i]);
        }
    }
};

StudioTank::StudioTank() : core_ (std::make_unique<Core>()) {}
StudioTank::~StudioTank() = default;
StudioTank::StudioTank (StudioTank&&) noexcept = default;
StudioTank& StudioTank::operator= (StudioTank&&) noexcept = default;

void StudioTank::prepare (double sampleRate) { core_->prepare (sampleRate); }
void StudioTank::reset() noexcept            { core_->reset(); }
void StudioTank::set (const StudioTankSettings& s) noexcept { if (! (s == core_->want)) { core_->want = s; core_->dirty = true; } }

void StudioTank::process (const float* inL, const float* inR, float* earlyL, float* earlyR, float* lateL, float* lateR, int numSamples, const float* loopL, const float* loopR) noexcept
{
    Core& c = *core_;
    for (int i = 0; i < numSamples;)
    {
        if (c.phase == 0 && ! c.sleeping) c.tick();
        else if (c.sleeping && c.dirty) c.apply (true);     // nothing is heard: no need to fade
        const int n = std::min (kGrid - c.phase, numSamples - i);
        c.run (inL + i, inR + i, earlyL + i, earlyR + i, lateL + i, lateR + i, n, loopL != nullptr ? loopL + i : nullptr, loopR != nullptr ? loopR + i : nullptr);
        c.phase = (c.phase + n) % kGrid;
        i += n;
    }
}

void StudioTank::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
{
    float el[kGrid], er[kGrid], tl[kGrid], tr[kGrid];
    for (int i = 0; i < numSamples;)
    {
        const int n = std::min (kGrid - core_->phase, numSamples - i);
        process (inL + i, inR + i, el, er, tl, tr, n);
        for (int k = 0; k < n; ++k) { outL[i + k] = el[k] + tl[k]; outR[i + k] = er[k] + tr[k]; }
        i += n;
    }
}

double StudioTank::tailSeconds() const noexcept
{
    const auto& s = core_->want;
    if (s.hold || s.decay > 60.0) return 3600.0;
    return s.decay * std::max ({ 1.0, s.lowDecay, s.highDecay }) + 0.001 * (s.preDelayMs + s.attackMs) + 0.3;
}
double StudioTank::level() const noexcept { return std::sqrt (core_->ring) * 4.0 * core_->scale; }
bool   StudioTank::asleep() const noexcept { return core_->sleeping; }
const StudioTankSettings& StudioTank::settings() const noexcept { return core_->want; }
} // namespace mr::reverb
