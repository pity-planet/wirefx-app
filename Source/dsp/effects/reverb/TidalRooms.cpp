// Tidal Rooms: six reverbs behind three large dials and two small ones that change their job.
//
//   in -> swell -> pre-delay -> [ what the program puts in front ] -> tank -> low, high, width -> out
//
// The tank of five programs holds every sound twice, a quarter of a turn apart, so that it can be turned: a line does not get longer and
// shorter to move the tail, the phase of what comes out of it is turned to and fro. Sixteen lines are joined by one angle A,
//   out = cos A x own + i sin A x (sum of all sixteen with signs / 4)
// which loses nothing at any angle: at A = 0 there are sixteen separate echoes, at a quarter turn every echo goes everywhere.
// That angle is X of the program BFR; the others stand near its end.
//
//   Hall     walls of a real shape in front, X is the size of all of it
//   Plate    the way over the sheet in front: treble first, drawn once from the law of bending waves; X drives what goes in
//   BFR      very long lines
//   Refract  pieces of the last second and a half, repeated, twice or half as fast or turned round, above the tank
//   Air      an octave above what goes in, and wind that rises and falls with the tail
//   Spring   no tank: three coils at a low rate. One pass over a coil is drawn from the law of a helix, lows first, and goes to and fro.
//
// Sustain has two tanks: the one that sounds is held and hears nothing more, the other one takes over what is played.
#include "IconCells.h"
#include "Wires.h"

#include <complex>
#if defined (__AVX2__)
 #include <immintrin.h>
#endif

namespace mr::reverb
{
namespace
{
using namespace icon;
enum Program { spring, hall, plate, bfr, refract, air };

// A pulse that takes `late (f)` seconds to arrive at every frequency f, as loud as `loud (f)`: the inverse transform of that law.
template <typename Late, typename Loud>
std::vector<float> drawn (double rate, int size, Late&& late, Loud&& loud)
{
    std::vector<std::complex<double>> a ((size_t) size); double turn = 0.0; const double df = rate / size;
    for (int k = 0; k <= size / 2; ++k)
    {
        const double f = k * df; turn += 2.0 * kPi * df * 0.5 * (late (std::max (0.0, f - df)) + late (f));
        const auto v = std::polar (loud (f), -turn); a[(size_t) k] = v; if (k > 0 && k < size / 2) a[(size_t) (size - k)] = std::conj (v);
    }
    a[0] = 0.0; a[(size_t) size / 2] = 0.0;
    for (int i = 1, j = 0; i < size; ++i) { int bit = size >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[(size_t) i], a[(size_t) j]); }
    for (int len = 2; len <= size; len <<= 1)
    {
        const auto step = std::polar (1.0, 2.0 * kPi / len);
        for (int i = 0; i < size; i += len) { std::complex<double> w = 1.0; for (int k = 0; k < len / 2; ++k, w *= step) { const auto u = a[(size_t) (i + k)], v = a[(size_t) (i + k + len / 2)] * w; a[(size_t) (i + k)] = u + v; a[(size_t) (i + k + len / 2)] = u - v; } }
    }
    std::vector<float> h; for (const auto& v : a) h.push_back ((float) (v.real() / size));
    return h;
}

// A drawn pulse at work: sixteen samples in, sixteen out.
class Pulse
{
public:
    void prepare (std::vector<float> h, int least)
    {
        float top = 0.0f; for (const float v : h) top = std::max (top, std::abs (v));
        size_t n = h.size() * 3 / 4; while (n > 64 && std::abs (h[n - 1]) < 0.004f * top) --n; h.resize (n); const auto fade = (int) std::min<size_t> (64, n);
        for (int i = 0; i < fade; ++i) h[n - 1 - (size_t) i] *= (float) i / (float) fade;
        first_ = 0; while (first_ < (int) n - 1 && std::abs (h[(size_t) first_]) < 0.001f * top) ++first_; first_ = std::max (first_, least); h_ = std::move (h);
        size_ = 64; while (size_ < h_.size() + 64) size_ <<= 1; past_.assign (2 * size_, 0.0f); at_ = 0;
    }
    void clear() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; }
    // What has come up to now, sixteen new samples of it included; with `least` 16 or more: what comes now is not needed yet.
    void hear (const float* x) noexcept { for (int i = 0; i < kGrid; ++i) past_[at_ + (size_t) i] = past_[at_ + size_ + (size_t) i] = settled (x[i]); at_ = (at_ + kGrid) & (size_ - 1); }
    void add (float* y, float gain, int ahead) const noexcept
    {
        // `ahead` 16: the answer for the sixteen samples that hear() has not been told yet.
        const float* const end = past_.data() + at_ + size_ - kGrid + ahead;
        const int from = std::max (first_, ahead), to = (int) h_.size(); alignas (32) float sum[kGrid] {};
#if defined (__AVX2__)
        __m256 a = _mm256_setzero_ps(), b = a, c = a, d = a; int k = from;
        for (; k + 1 < to; k += 2)
        {
            const __m256 g = _mm256_broadcast_ss (&h_[(size_t) k]), h = _mm256_broadcast_ss (&h_[(size_t) k + 1]);
            a = _mm256_fmadd_ps (g, _mm256_loadu_ps (end - k), a); b = _mm256_fmadd_ps (g, _mm256_loadu_ps (end - k + 8), b); c = _mm256_fmadd_ps (h, _mm256_loadu_ps (end - k - 1), c); d = _mm256_fmadd_ps (h, _mm256_loadu_ps (end - k + 7), d);
        }
        _mm256_store_ps (sum, _mm256_add_ps (a, c)); _mm256_store_ps (sum + 8, _mm256_add_ps (b, d)); for (; k < to; ++k) addScaled (sum, end - k, h_[(size_t) k], kGrid);
#else
        for (int k = from; k < to; ++k) addScaled (sum, end - k, h_[(size_t) k], kGrid);
#endif
        for (int i = 0; i < kGrid; ++i) y[i] += gain * sum[i];
    }
private:
    std::vector<float> h_, past_; size_t size_ = 64, at_ = 0; int first_ = 0;
};

// Turns one sound into two that stand a quarter of a turn apart: two rows of all-passes, laid out as an elliptic half-band filter and moved
// up by a quarter of the rate.
class Quarter
{
public:
    Quarter() noexcept
    {
        double k = std::tan ((1.0 - 2.0 * 0.0012) * kPi / 4.0); k *= k; const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), q = e * (1.0 + 2.0 * std::pow (e, 4.0) + 15.0 * std::pow (e, 8.0)); constexpr int order = 2 * M + 1;
        for (int i = 0; i < M; ++i)
        {
            double num = 0.0, den = 0.5; for (int m = 0; m < 12; ++m) { const double s = m & 1 ? -1.0 : 1.0; num += s * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * (i + 1) * kPi / order); if (m > 0) den += s * std::pow (q, m * m) * std::cos (2 * m * (i + 1) * kPi / order); }
            const double w = num * std::pow (q, 0.25) / den, ww = w * w, x = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww); c_[i] = (1.0 - x) / (1.0 + x);
        }
        clear();
    }
    void clear() noexcept { for (auto& s : s_) s = {}; before_ = 0.0; }
    void run (float in, float& re, float& im) noexcept
    {
        double a = in, b = before_; before_ = in;
        for (int i = 0; i < M; ++i) { double& v = i & 1 ? b : a; auto& s = s_[i]; const double y = c_[i] * (v + s[3]) - s[1]; s[1] = s[0]; s[0] = v; s[3] = s[2]; s[2] = y + 1.0e-20; v = y; }
        re = (float) a; im = (float) b;
    }
private:
    static constexpr int M = 10;
    double c_[M] {}, before_ = 0.0; std::array<double, 4> s_[M] {};
};

// The sum of N numbers, N a power of two of 16 or more, by halves.
template <int N>
inline float all (float* p) noexcept { for (int h = N / 2; h >= 8; h /= 2) for (int n = 0; n < h; ++n) p[n] += p[n + h]; return ((p[0] + p[4]) + (p[1] + p[5])) + ((p[2] + p[6]) + (p[3] + p[7])); }

struct Way { double seconds = 2.0, low = 1.0, high = 0.5, angle = 1.5, rate = 0.5, depth = 0.3; };       // low, high: share of the decay

class Turning
{
public:
    static constexpr int N = 16, L = 2 * N;
    void prepare (double fs) { fs_ = fs; size_ = 1024; while ((double) size_ < 0.36 * fs + 64.0) size_ <<= 1; row_ = size_ + 5 * 16; past_.assign (row_ * L, 0.0f); dull_ = (float) (1.0 - std::exp (-2.0 * kPi * 3400.0 / fs)); deep_ = (float) (1.0 - std::exp (-2.0 * kPi * 210.0 / fs)); clear(); }
    // Nothing is wiped: what is older than the last clear() is not read.
    void clear() noexcept { age_ = 0; at_ = 0; for (int l = 0; l < L; ++l) hi_[l] = lo_[l] = 0.0f; for (int n = 0; n < N; ++n) { turn_[n] = 0.137 * n; c_[n] = 1.0f; s_[n] = 0.0f; } }
    void lay (const double* ms, double size, bool now) noexcept { for (int n = 0; n < N; ++n) { goal_[n] = prime (std::clamp (0.001 * ms[n] * size * fs_, 40.0, (double) size_ - 40.0)); if (now) len_[n] = goal_[n]; } }
    double mean() const noexcept { double m = 0.0; for (const double g : goal_) m += g; return m / N / fs_; }
    void aim (const Way& w, bool hold, bool now) noexcept
    {
        way_ = w;
        for (int n = 0; n < N; ++n)
        {
            const double t = goal_[n] / fs_; goal3_[0][n] = goal3_[0][n + N] = hold ? 1.0f : (float) toGain (t, w.seconds * w.high); goal3_[1][n] = goal3_[1][n + N] = hold ? 1.0f : (float) toGain (t, w.seconds); goal3_[2][n] = goal3_[2][n + N] = hold ? 1.0f : (float) toGain (t, w.seconds * w.low);
        }
        cGoal_ = (float) std::cos (w.angle); sGoal_ = (float) std::sin (w.angle);
        if (now) { for (int k = 0; k < 3; ++k) for (int l = 0; l < L; ++l) g_[k][l] = goal3_[k][l]; cA_ = cGoal_; sA_ = sGoal_; }
    }
    // Sixteen samples: two quarter-turn pairs in, two sides out.
    void run (const float in[4][kGrid], float* outL, float* outR) noexcept
    {
        alignas (32) float v[kGrid][L]; const auto mask = (uint32_t) size_ - 1;
        for (int n = 0; n < N; ++n)
        {
            const double from = len_[n], d = goal_[n] - from, most = 0.10 * kGrid, to = std::abs (d) <= most ? goal_[n] : from + (d > 0.0 ? most : -most); len_[n] = to;
            for (int c = 0; c < 2; ++c)
            {
                const int l = n + c * N; const float* const m = past_.data() + (size_t) l * row_;
                if (from == to) { const auto back = (uint32_t) from; for (int i = 0; i < kGrid; ++i) v[i][l] = back > age_ + (uint32_t) i ? 0.0f : m[(at_ + (uint32_t) i - back) & mask]; }
                else for (int i = 0; i < kGrid; ++i)
                {
                    const double back = from + (to - from) * i / kGrid; const auto k = (uint32_t) back; const auto f = (float) (back - k); const uint32_t p = at_ + (uint32_t) i - k;
                    v[i][l] = k + 2 > age_ + (uint32_t) i ? 0.0f : m[p & mask] + f * (m[(p - 1) & mask] - m[p & mask]);
                }
            }
        }
        alignas (32) float cs[N], ss[N], dc[N], ds[N], dg[3][L];
        for (int n = 0; n < N; ++n)
        {
            turn_[n] += way_.rate * kPace[n] * kGrid / fs_; turn_[n] -= std::floor (turn_[n]); const double a = (n & 1 ? -way_.depth : way_.depth) * std::sin (2.0 * kPi * turn_[n]);
            cs[n] = c_[n]; ss[n] = s_[n]; c_[n] = (float) std::cos (a); s_[n] = (float) std::sin (a); dc[n] = (c_[n] - cs[n]) / kGrid; ds[n] = (s_[n] - ss[n]) / kGrid;
        }
        for (int k = 0; k < 3; ++k) for (int l = 0; l < L; ++l) dg[k][l] = (0.012f * (goal3_[k][l] - g_[k][l])) / kGrid * ease_;
        const float dcA = 0.03f * ease_ * (cGoal_ - cA_) / kGrid, dsA = 0.03f * ease_ * (sGoal_ - sA_) / kGrid;
        for (int i = 0; i < kGrid; ++i)
        {
            float* const __restrict x = v[i]; alignas (32) float l[N], r[N];
            for (int n = 0; n < N; ++n) { l[n] = kEar[0][n] * x[n] + kEar[1][n] * x[n + N]; r[n] = kEar[2][n] * x[n] + kEar[3][n] * x[n + N]; }
            outL[i] = all<N> (l); outR[i] = all<N> (r);
            for (int n = 0; n < L; ++n) { hi_[n] = settled (hi_[n] + dull_ * (x[n] - hi_[n])); lo_[n] = settled (lo_[n] + deep_ * (x[n] - lo_[n])); x[n] = g_[0][n] * x[n] + (g_[1][n] - g_[0][n]) * hi_[n] + (g_[2][n] - g_[1][n]) * lo_[n]; }
            for (int k = 0; k < 3; ++k) for (int n = 0; n < L; ++n) g_[k][n] += dg[k][n];
            alignas (32) float a[N], b[N], ha[N], hb[N];
            for (int n = 0; n < N; ++n) { a[n] = ha[n] = cs[n] * x[n] - ss[n] * x[n + N]; b[n] = hb[n] = ss[n] * x[n] + cs[n] * x[n + N]; cs[n] += dc[n]; ss[n] += ds[n]; }
            signs (ha); signs (hb); const float near = cA_, far = 0.25f * sA_, lr = in[0][i], li = in[1][i], rr = in[2][i], ri = in[3][i]; cA_ += dcA; sA_ += dsA;
            for (int n = 0; n < N; ++n) { const float p = kDoor[0][n] * lr - kDoor[1][n] * li + kDoor[2][n] * rr - kDoor[3][n] * ri, q = kDoor[0][n] * li + kDoor[1][n] * lr + kDoor[2][n] * ri + kDoor[3][n] * rr; x[n] = settled (near * a[n] - far * hb[n] + p); x[n + N] = settled (near * b[n] + far * ha[n] + q); }
        }
        for (int n = 0; n < L; ++n) { float* const m = past_.data() + (size_t) n * row_; for (int i = 0; i < kGrid; ++i) m[(at_ + (uint32_t) i) & mask] = v[i][n]; }
        at_ += kGrid; age_ = std::min (age_ + kGrid, (uint32_t) size_);
    }
    void quick (bool on) noexcept { ease_ = on ? 4.0f : 1.0f; }

private:
    // The sixteen signed sums. Four times the same step: both halves added and taken from one another, and the answers laid side by side.
    static void signs (float* x) noexcept
    {
#if defined (__AVX2__)
        __m256 a = _mm256_load_ps (x), b = _mm256_load_ps (x + 8);
        for (int k = 0; k < 4; ++k) { const __m256 s = _mm256_add_ps (a, b), d = _mm256_sub_ps (a, b), lo = _mm256_unpacklo_ps (s, d), hi = _mm256_unpackhi_ps (s, d); a = _mm256_permute2f128_ps (lo, hi, 0x20); b = _mm256_permute2f128_ps (lo, hi, 0x31); }
        _mm256_store_ps (x, a); _mm256_store_ps (x + 8, b);
#else
        float y[N]; for (int k = 0; k < 4; ++k) { for (int j = 0; j < 8; ++j) { y[2 * j] = x[j] + x[j + 8]; y[2 * j + 1] = x[j] - x[j + 8]; } for (int j = 0; j < N; ++j) x[j] = y[j]; }
#endif
    }
    static constexpr double kPace[N] { 1.0, 0.83, 1.19, 0.71, 1.31, 0.93, 0.64, 1.09, 0.77, 1.43, 0.88, 1.23, 0.59, 1.03, 1.37, 0.68 };
    static const std::array<std::array<float, N>, 4> kEar, kDoor;
    double fs_ = 48000.0, len_[N] {}, goal_[N] {}, turn_[N] {}; size_t size_ = 1024, row_ = 1104; std::vector<float> past_; uint32_t at_ = 0, age_ = 0; Way way_;
    alignas (32) float hi_[L] {}, lo_[L] {}, g_[3][L] {}, goal3_[3][L] {}; float c_[N] {}, s_[N] {}, dull_ = 0.3f, deep_ = 0.02f, cA_ = 0.0f, sA_ = 1.0f, cGoal_ = 0.0f, sGoal_ = 1.0f, ease_ = 1.0f;
};
// Every line is heard at an angle of its own; the right ear hears it a quarter turn before or behind.
const std::array<std::array<float, Turning::N>, 4> Turning::kEar = [] { std::array<std::array<float, N>, 4> e {}; for (int n = 0; n < N; ++n) { const double a = 2.399963 * n, b = a + (n % 3 == 1 ? -0.5 : 0.5) * kPi; e[0][(size_t) n] = (float) (0.42 * std::cos (a)); e[1][(size_t) n] = (float) (0.42 * std::sin (a)); e[2][(size_t) n] = (float) (0.42 * std::cos (b)); e[3][(size_t) n] = (float) (0.42 * std::sin (b)); } return e; }();

// Even lines hear left, odd ones right, the four pairs of each half a quarter turn after each other.
const std::array<std::array<float, Turning::N>, 4> Turning::kDoor = [] { std::array<std::array<float, N>, 4> d {}; for (int n = 0; n < N; ++n) { const size_t side = n & 1 ? 2 : 0; const int k = (n >> 1) & 3; const float s = n & 8 ? -0.35f : 0.35f; d[side][(size_t) n] = k == 0 ? s : k == 2 ? -s : 0.0f; d[side + 1][(size_t) n] = k == 1 ? s : k == 3 ? -s : 0.0f; } return d; }();

// Three coils of one pan. `rate` is low: above some 5 kHz the wire does not carry this wave.
class Coils
{
public:
    void prepare (double rate)
    {
        rate_ = rate; constexpr double top[3] { 4600.0, 4050.0, 4950.0 };
        for (int c = 0; c < 3; ++c)
        {
            const double t0 = kPass[c], fc = std::min (top[c], 0.46 * rate); const auto h = drawn (rate, 4096, [=] (double f) { const double u = std::min (0.96, 0.96 * f / fc); return t0 / std::sqrt (1.0 - u * u); },
                [=] (double f) { const double u = f / fc, v = f / 85.0, low = v >= 1.0 ? 1.0 : 0.5 - 0.5 * std::cos (kPi * v); return low * (u < 0.86 ? 1.0 : u < 1.0 ? 0.5 + 0.5 * std::cos (kPi * (u - 0.86) / 0.14) : 0.0); });
            there_[c].prepare (h, kGrid); back_[c].prepare (h, kGrid);
        }
        size_ = 64; while ((double) size_ < 0.004 * rate + 40.0) size_ <<= 1; for (auto& e : end_) e.assign (size_, 0.0f); clear();
    }
    void clear() noexcept { for (int c = 0; c < 3; ++c) { there_[c].clear(); back_[c].clear(); soft_[c] = 0.0f; std::fill (end_[c].begin(), end_[c].end(), 0.0f); turn_[c] = 0.31 * c; sway_[c] = 0.0; } at_ = 0; }
    void aim (const Way& w, bool hold, bool now) noexcept { way_ = w; for (int c = 0; c < 3; ++c) goal_[c] = hold ? 0.9995f : (float) toGain (2.0 * kPass[c], w.seconds); dull_ = hold ? 1.0f : (float) (1.0 - std::exp (-2.0 * kPi * (1500.0 + 9000.0 * w.high) / rate_)); if (now) for (int c = 0; c < 3; ++c) keep_[c] = goal_[c]; }
    void run (const float* in, float* outL, float* outR) noexcept
    {
        constexpr float left[3] { 0.62f, -0.48f, 0.40f }, right[3] { 0.40f, 0.52f, -0.60f };
        for (int i = 0; i < kGrid; ++i) outL[i] = outR[i] = 0.0f;
        for (int c = 0; c < 3; ++c)
        {
            // What came back and is thrown in again, together with what is played; then once over the coil.
            float near[kGrid] {}, far[kGrid] {}; keep_[c] += 0.15f * (goal_[c] - keep_[c]); back_[c].add (near, -keep_[c], kGrid); for (int i = 0; i < kGrid; ++i) near[i] += in[i];
            there_[c].hear (near); there_[c].add (far, 1.0f, 0);
            float turned[kGrid]; for (int i = 0; i < kGrid; ++i) { soft_[c] = settled (soft_[c] + dull_ * (far[i] - soft_[c])); turned[i] = soft_[c]; } back_[c].hear (turned);
            turn_[c] += way_.rate * (1.0 + 0.17 * c) * kGrid / rate_; turn_[c] -= std::floor (turn_[c]); const double from = sway_[c], to = 0.0011 * rate_ * way_.depth * (0.5 + 0.5 * std::sin (2.0 * kPi * turn_[c])); sway_[c] = to;
            for (int i = 0; i < kGrid; ++i)
            {
                end_[c][(at_ + (size_t) i) & (size_ - 1)] = far[i]; const double back = from + (to - from) * i / kGrid; const auto k = (size_t) back; const auto f = (float) (back - (double) k);
                const float a = end_[c][(at_ + (size_t) i + size_ - k) & (size_ - 1)], b = end_[c][(at_ + (size_t) i + size_ - k - 1) & (size_ - 1)], y = a + f * (b - a); outL[i] += left[c] * y; outR[i] += right[c] * y;
            }
        }
        at_ = (at_ + kGrid) & (size_ - 1);
    }
    static constexpr double kPass[3] { 0.0291, 0.0353, 0.0407 };
private:
    double rate_ = 12000.0, turn_[3] {}, sway_[3] {}; Way way_; Pulse there_[3], back_[3]; std::vector<float> end_[3]; size_t size_ = 64, at_ = 0; float soft_[3] {}, keep_[3] {}, goal_[3] {}, dull_ = 0.5f;
};

// A small amplifier that gives way: softer on the lower side, so there is a second harmonic beside the third.
class Grit
{
public:
    void prepare (double fs) noexcept { over_.setFactor (fs > 80000.0 ? 2 : 4); warm_.set (fs, 5200.0); push_.prepare (fs, 25.0); rest_.set (fs, 12.0); clear(); }
    void clear() noexcept { over_.reset(); warm_.reset(); rest_.reset(); }
    void aim (double x, bool now) noexcept { push_.set (x); if (now) push_.snap(); }
    void tick() noexcept { push_.tick(); }
    float run (float x) noexcept
    {
        const float p = push_.next(); if (p < 1.0e-4f) return x; const double g = 1.0 + 15.0 * p * p, share = std::min (1.0, 6.0 * (double) p);
        double y = over_.process (x, [g] (double v) noexcept { const double u = g * v, room = u > 0.0 ? 0.52 : 0.70; return u / std::pow (1.0 + std::pow (std::abs (u) / room, 2.2), 1.0 / 2.2); });
        y = warm_.low (rest_.high (y)) / (1.0 + 4.2 * p); return (float) (x + share * (y - x));
    }
private:
    dsp::Oversampler over_; dsp::OnePole warm_, rest_; Glide push_;
};

// The hand on the volume pedal: a new note shuts it, and it opens again in the time that Swell gives.
class Hand
{
public:
    void prepare (double fs) noexcept { fs_ = fs; soft_ = 1.0 - std::exp (-1.0 / (0.002 * fs)); jump_ = 1.0 - std::exp (-1.0 / (0.0008 * fs)); clear(); }
    void clear() noexcept { quick_ = slow_ = 0.0; open_ = 1.0; wait_ = 0; shut_ = false; gain_ = 1.0; }
    void aim (double seconds) noexcept { on_ = seconds > 0.0; up_ = on_ ? 1.0 / (seconds * fs_) : 1.0; }
    float run (float l, float r) noexcept
    {
        const double a = std::max (std::abs (l), std::abs (r)); quick_ += (a > quick_ ? jump_ : 1.0 / (0.045 * fs_)) * (a - quick_); slow_ += (1.0 / ((a > slow_ ? 0.060 : 0.110) * fs_)) * (a - slow_);
        if (wait_ > 0) --wait_; else if (quick_ > 0.0012 && quick_ > 1.9 * slow_) { if (on_) shut_ = true; wait_ = (int) (0.07 * fs_); }
        if (! on_) shut_ = false;
        if (shut_) { open_ -= 1.0 / (0.011 * fs_); if (open_ <= 0.0) { open_ = 0.0; shut_ = false; } } else open_ = std::min (1.0, open_ + (on_ ? up_ : 1.0 / (0.02 * fs_)));
        const double want = open_ * open_ * (3.0 - 2.0 * open_); gain_ += soft_ * (want - gain_); return (float) gain_;
    }
private:
    double fs_ = 48000.0, quick_ = 0.0, slow_ = 0.0, open_ = 1.0, up_ = 1.0, gain_ = 1.0, soft_ = 0.02, jump_ = 0.02; int wait_ = 0; bool on_ = false, shut_ = false;
};

// The last second and a half, and up to three pieces of it that play once more: doubled, halved, backwards, over and over.
class Shards
{
public:
    void prepare (double fs) { fs_ = fs; size_ = 1024; while ((double) size_ < 1.6 * fs) size_ <<= 1; past_.assign (size_, 0.0f); clear(); }
    void clear() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; heard_ = 0; next_ = 2000.0; luck_ = dsp::Noise (0x5AD1u); for (auto& p : piece_) p = {}; low_[0] = low_[1] = high_[0] = high_[1] = 0.0f; clock_ = 1.0; held_[0] = held_[1] = 0.0f; }
    void aim (double rate, double x) noexcept { often_ = std::exp (std::log (2.4) + rate * std::log (0.10 / 2.4)); clockHz_ = 2600.0 * std::pow (18.0, x); steps_ = std::exp2 (5.0 + 10.0 * x); dull_ = 1.0 - std::exp (-2.0 * kPi * 1100.0 * std::pow (11.0, x) / fs_); thin_ = 1.0 - std::exp (-2.0 * kPi * (90.0 + 520.0 * x * x) / fs_); }
    void run (float in, float& l, float& r) noexcept
    {
        past_[at_] = in; at_ = (at_ + 1) & (size_ - 1); if (heard_ < (int) size_) ++heard_;
        if ((next_ -= 1.0) <= 0.0) { next_ = often_ * fs_ * (0.45 + 0.55 * (1.0 + luck_.next())); begin(); }
        float a = 0.0f, b = 0.0f;
        for (auto& p : piece_)
        {
            if (p.turns <= 0) continue;
            const double u = p.at / p.length, edge = std::min (0.35, 0.004 * fs_ / p.length), g = u < edge ? u / edge : u > 1.0 - edge ? (1.0 - u) / edge : 1.0, place = p.from + p.speed * p.at; const auto k = (int64_t) std::floor (place); const auto f = (float) (place - (double) k);
            const float y = past_[(size_t) k & (size_ - 1)], z = past_[(size_t) (k + 1) & (size_ - 1)], v = (float) (g * g * (3.0 - 2.0 * g)) * p.gain * (y + f * (z - y)); a += p.left * v; b += p.right * v;
            if ((p.at += 1.0) >= p.length) { p.at = 0.0; --p.turns; p.gain *= p.fade; }
        }
        // Taken at the ticks of a clock, in steps; then a corner on either side.
        clock_ += clockHz_ / fs_; if (clock_ >= 1.0) { clock_ -= std::floor (clock_); held_[0] = (float) (std::round (a * steps_) / steps_); held_[1] = (float) (std::round (b * steps_) / steps_); }
        float* const out[2] { &l, &r }; for (int c = 0; c < 2; ++c) { low_[c] = settled (low_[c] + (float) dull_ * (held_[c] - low_[c])); high_[c] = settled (high_[c] + (float) thin_ * (low_[c] - high_[c])); *out[c] = low_[c] - high_[c]; }
    }
private:
    struct Piece { int64_t from = 0; double at = 0.0, length = 1.0, speed = 1.0; int turns = 0; float left = 0.7f, right = 0.7f, gain = 1.0f, fade = 1.0f; };
    double any() noexcept { return 0.5 + 0.5 * luck_.next(); }
    void begin() noexcept
    {
        const double kind = any(), size = any(), side = any(), ago = any(), much = any(); if (heard_ < (int) (0.5 * fs_)) return;
        for (auto& p : piece_)
        {
            if (p.turns > 0) continue;
            p = {}; p.length = std::round (fs_ * 0.034 * std::pow (7.0, size)); p.speed = kind < 0.42 ? 1.0 : kind < 0.66 ? 2.0 : kind < 0.78 ? 0.5 : -1.0; p.turns = p.length < 0.08 * fs_ ? 2 + (int) (5.0 * much) : 1 + (int) (2.0 * much);
            const double reach = std::abs (p.speed) * p.length, oldest = 1.45 * fs_ - p.turns * p.length - reach; const auto now = (int64_t) at_ + (int64_t) size_; p.from = now - (int64_t) (reach + 40.0 + ago * std::max (0.0, std::min (oldest - reach, 0.6 * fs_))); if (p.speed < 0.0) p.from += (int64_t) p.length - 2;
            p.left = (float) std::cos (0.5 * kPi * side); p.right = (float) std::sin (0.5 * kPi * side); p.fade = kind < 0.42 ? 0.86f : 0.94f; return;
        }
    }
    double fs_ = 48000.0, next_ = 0.0, often_ = 1.0, clock_ = 1.0, clockHz_ = 48000.0, steps_ = 32768.0, dull_ = 1.0, thin_ = 0.0; std::vector<float> past_; size_t size_ = 1024, at_ = 0; int heard_ = 0; Piece piece_[3]; dsp::Noise luck_ { 0x5AD1u }; float held_[2] {}, low_[2] {}, high_[2] {};
};

// The octave above, from two places that run through the last moment twice as fast and take turns; and wind.
class Sky
{
public:
    void prepare (double fs) { fs_ = fs; size_ = 256; while ((double) size_ < 0.09 * fs + 8.0) size_ <<= 1; past_.assign (size_, 0.0f); span_ = std::round (0.071 * fs); clear(); }
    void clear() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; head_ = 0.0; soft_.reset(); soft_.set (fs_, 5200.0, 0.707); thin_.reset(); thin_.set (fs_, 240.0); gust_[0].reset(); gust_[1].reset(); air_ = dsp::Noise (0x3C6Eu); luck_ = dsp::Noise (0x77A1u); loud_ = 0.0; from_ = to_ = 0.3; way_ = 1.0; tick(); }
    void tick() noexcept
    {
        way_ += kGrid / (0.9 * fs_); if (way_ >= 1.0) { way_ -= std::floor (way_); from_ = to_; to_ = 0.5 + 0.5 * luck_.next(); } const double u = from_ + (to_ - from_) * way_ * way_ * (3.0 - 2.0 * way_);
        gust_[0].set (fs_, 620.0 * std::pow (4.6, u), 1.9); gust_[1].set (fs_, 760.0 * std::pow (4.6, 1.0 - u), 1.6);
    }
    float octave (float x) noexcept
    {
        past_[at_] = (float) thin_.high (soft_.process (x).low); at_ = (at_ + 1) & (size_ - 1); double y = 0.0;
        for (int h = 0; h < 2; ++h) { double p = head_ + 0.5 * h; p -= std::floor (p); const double back = 2.0 + (1.0 - p) * span_, w = std::sin (kPi * p); const auto k = (size_t) back; const double f = back - (double) k, a = past_[(at_ + 2 * size_ - 1 - k) & (size_ - 1)], b = past_[(at_ + 2 * size_ - 2 - k) & (size_ - 1)]; y += w * w * (a + f * (b - a)); }
        head_ += 1.0 / span_; if (head_ >= 1.0) head_ -= 1.0; return (float) (1.35 * y);
    }
    void wind (double tail, float& l, float& r) noexcept
    {
        loud_ += (1.0 / ((tail > loud_ ? 0.12 : 0.45) * fs_)) * (tail - loud_); const double n = air_.next(), m = air_.next(), g = loud_ < 1.0e-6 ? 0.0 : loud_; l = (float) (g * gust_[0].process (0.8 * n + 0.2 * m).band); r = (float) (g * gust_[1].process (0.2 * n + 0.8 * m).band);
    }
private:
    double fs_ = 48000.0, span_ = 3000.0, head_ = 0.0, loud_ = 0.0, from_ = 0.3, to_ = 0.3, way_ = 1.0; std::vector<float> past_; size_t size_ = 256, at_ = 0; dsp::Svf soft_, gust_[2]; dsp::OnePole thin_; dsp::Noise air_ { 0x3C6Eu }, luck_ { 0x77A1u };
};

constexpr double kHall[16] { 23.3, 27.9, 31.1, 35.7, 38.3, 42.1, 46.9, 50.3, 54.7, 58.1, 61.3, 65.9, 69.1, 73.7, 78.1, 83.9 }, kPlate[16] { 5.3, 6.1, 7.3, 8.3, 9.1, 10.3, 11.3, 12.1, 13.3, 14.3, 15.1, 16.3, 17.3, 18.7, 20.3, 22.1 },
    kVast[16] { 71.0, 86.0, 97.0, 109.0, 121.0, 134.0, 146.0, 158.0, 171.0, 184.0, 199.0, 213.0, 229.0, 247.0, 263.0, 281.0 }, kSoft[16] { 29.0, 37.0, 43.0, 51.0, 59.0, 67.0, 73.0, 83.0, 91.0, 101.0, 109.0, 117.0, 127.0, 137.0, 149.0, 163.0 };

class TidalRooms : public ReverbBlock
{
public:
    enum { decayP, swellP, mixP, programP, rateP, depthP, delayP, lowP, highP, xP, sustainP, widthP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        size_t n = 1024; while ((double) n < 0.62 * fs_) n <<= 1; for (auto& b : before_) b.assign (n, 0.0f); before_mask_ = n - 1;
        for (auto& g : grit_) g.prepare (fs_); hand_.prepare (fs_); shards_.prepare (fs_); sky_.prepare (fs_); down_.prepare (fs_, 11000.0); sheetRate_.prepare (fs_, 22000.0);
        for (auto& t : tank_) { t.web.prepare (fs_); t.coils.prepare (down_.rate()); t.feed.prepare (fs_, 14.0); }
        const double rate = sheetRate_.rate(); sheet_.prepare (drawn (rate, rate > 40000.0 ? 8192 : 4096, [] (double f) { return 1.15 / (43.0 * std::sqrt (std::max (f, 38.0) / 100.0)); }, [rate] (double f) { const double top = std::min (12500.0, 0.47 * rate), u = f / top, v = f / 40.0; return (v < 1.0 ? v * v * (3.0 - 2.0 * v) : 1.0) * (u < 0.75 ? 1.0 : u < 1.0 ? 0.5 + 0.5 * std::cos (kPi * (u - 0.75) / 0.25) : 0.0); }), 0);
        for (auto* g : { &dry_, &width_, &x_, &shard_, &pass_ }) g->prepare (fs_, 20.0); late_.prepare (fs_, 120.0); far_.prepare (fs_, 260.0); lowShelf_.prepare (fs_, 30.0); highCut_.prepare (fs_, 30.0); besides_ = true; bass_ = (float) (1.0 - std::exp (-2.0 * kPi * 230.0 / fs_));
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 9; ++k) wall_[c][k] = 0.001 * kWallMs[c][k] * fs_;
    }
    void clear() noexcept override
    {
        for (auto& b : before_) std::fill (b.begin(), b.end(), 0.0f); before_at_ = 0; hand_.clear(); wipe(); pass_.snap (1.0); live_ = 0; held_ = -1; pass_goal_ = 1.0;
    }
    void wipe() noexcept
    {
        for (auto& g : grit_) g.clear(); shards_.clear(); sky_.clear(); down_.clear(); sheetRate_.clear(); sheet_.clear(); for (auto& q : quarter_) q.clear(); slow_at_ = 0; sheet_at_ = 0; at_ = 0; for (auto& p : lows_) p = 0.0f; for (auto& p : tops_) p = 0.0f;
        for (auto& t : tank_) { t.web.clear(); t.coils.clear(); t.quiet = 1 << 28; } for (auto& row : in_) for (float& v : row) v = 0.0f; for (auto& row : out_) for (float& v : row) v = 0.0f; for (auto& row : slow_out_) for (float& v : row) v = 0.0f; for (float& v : slow_in_) v = 0.0f; for (float& v : sheet_in_) v = 0.0f; for (float& v : sheet_out_) v = 0.0f; back_ = 0.0f; for (int k = 0; k < 2; ++k) slow_feed_[k] = tank_[k].feed.end();
    }
    void settings (bool now) noexcept override
    {
        if (now) { program_ = choice (programP); pass_goal_ = 1.0; }
        const bool sustain = isOn (sustainP);
        if (sustain != (held_ >= 0)) { if (sustain) { held_ = live_; live_ = 1 - live_; } else held_ = -1; }
        // Equal parts at three o'clock, no dry sound at the end.
        const double q = 0.01 * value (mixP), m = q / (q + 5.0 * (1.0 - q)); dry_.set (std::cos (0.5 * kPi * m)); if (now) dry_.snap(); levels (0.0, std::sin (0.5 * kPi * m));
        hand_.aim (atMin (swellP) ? 0.0 : 0.05 * std::pow (60.0, 0.1 * value (swellP))); late_.set (0.001 * value (delayP) * fs_); width_.set (0.02 * value (widthP)); if (now) { late_.snap(); width_.snap(); }
        voice (now);
    }
    // How long it sounds: every program has its own range on the same dial.
    double seconds() const noexcept { constexpr double from[6] { 0.5, 0.45, 0.35, 1.6, 1.0, 1.0 }, to[6] { 9.0, 22.0, 9.0, 80.0, 40.0, 40.0 }; return from[program_] * std::pow (to[program_] / from[program_], 0.1 * value (decayP)); }
    void voice (bool now) noexcept
    {
        const double x = 0.1 * value (xP), lo = 0.1 * value (lowP), hi = 0.1 * value (highP), t = seconds(), depth = 0.1 * value (depthP), rate = 0.06 * std::pow (90.0, 0.1 * value (rateP)); const int p = program_;
        Way w; w.seconds = t; w.low = std::min (1.8, 0.42 * std::pow (6.4, lo)); constexpr double most[6] { 0.8, 0.62, 0.95, 0.5, 0.45, 0.7 }; w.high = 0.10 + most[p] * hi; w.rate = rate; w.depth = p == spring ? depth : (p == plate ? 1.6 : p == refract ? 0.0 : 2.6) * depth * depth; w.angle = 0.5 * kPi * 0.94;
        if (p == refract) { w.rate = 0.35; w.depth = 0.45; }
        double size = 1.0; const double* set = kSoft; if (p == hall) { set = kHall; size = 0.36 * std::pow (4.2, x); } else if (p == plate) set = kPlate; else if (p == bfr) { set = kVast; w.angle = 0.5 * kPi * (0.09 + 0.88 * x); }
        for (int k = 0; k < 2; ++k) { auto& tank = tank_[k]; if (p != spring) { tank.web.lay (set, size, now); tank.web.quick (held_ >= 0); tank.web.aim (w, k == held_, now); } else tank.coils.aim (w, k == held_, now); tank.feed.set (k == live_ ? 1.0 : 0.0); if (now) tank.feed.snap(); }
        far_.set (size); if (now) far_.snap(); for (auto& g : grit_) g.aim (p == spring || p == plate ? x : 0.0, now); shards_.aim (0.1 * value (rateP), x); shard_.set (p == refract ? 1.5 * depth : 0.0); x_.set (p == air ? x : 0.0); if (now) { shard_.snap(); x_.snap(); }
        lowShelf_.set (dsp::dbToGain (14.0 * (lo - 0.5) - (lo < 0.5 ? 14.0 * (0.5 - lo) : 0.0)) - 1.0); const double cut = std::min (0.45 * fs_, 1300.0 * std::pow (15.0, hi)); highCut_.set (1.0 - std::exp (-2.0 * kPi * cut / fs_)); if (now) { lowShelf_.snap(); highCut_.snap(); }
        const double pass = p == spring ? 0.070 : tank_[0].web.mean(); constexpr double level[6] { 0.80, 0.97, 1.22, 1.72, 1.50, 1.45 }; trim (level[p] * evened (pass, t)); trails (isOn (trailsP), held_ >= 0 ? kNever : 1.2 * t * std::max (1.0, w.low) + 1.0);
        for (int b = 0; b < kBands; ++b) { const double f = kBandHz[b], a = 1.0 / (1.0 + std::pow (f / 3400.0, 2.0)), c = 1.0 / (1.0 + std::pow (f / 210.0, 2.0)), inv = (1.0 - a) / w.high + (a - c) + c / w.low; show (b, held_ >= 0 ? kNever : t / inv); }
    }
    void tick() noexcept override
    {
        if (choice (programP) != program_ && pass_goal_ > 0.0) pass_goal_ = 0.0;
        if (pass_goal_ == 0.0 && pass_.end() < 0.002f) { program_ = choice (programP); wipe(); voice (true); pass_goal_ = 1.0; pass_.snap (0.0); }
        pass_.set (pass_goal_);
        for (auto* g : { &dry_, &width_, &x_, &shard_, &pass_, &late_, &far_, &lowShelf_, &highCut_ }) g->tick(); for (auto& g : grit_) g.tick(); for (auto& t : tank_) t.feed.tick(); if (program_ == air) sky_.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float hand = hand_.run (l[i], r[i]), d = hand * dry_.next(); beside_[0][i] = d * l[i]; beside_[1][i] = d * r[i];
            before_[0][before_at_] = settled (hand * l[i]); before_[1][before_at_] = settled (hand * r[i]); const float late = late_.next(); float x[2] { old (0, late), old (1, late) }, early[2] {};
            if (program_ == hall) { const float far = far_.next(); constexpr float g[9] { 0.44f, -0.37f, 0.33f, 0.29f, -0.26f, 0.22f, -0.20f, 0.17f, 0.15f }; for (int c = 0; c < 2; ++c) for (int k = 0; k < 9; ++k) early[c] += g[k] * old (k % 3 == 2 ? 1 - c : c, late + (float) wall_[c][k] * far); }
            before_at_ = (before_at_ + 1) & before_mask_;
            for (int c = 0; c < 2; ++c) x[c] = grit_[c].run (x[c]);
            const float amount = x_.next(), much = shard_.next(); float wet[2] {};
            if (program_ == spring)
            {
                for (int c = 0; c < 2; ++c) wet[c] = down_.next (c); float slow = 0.0f;
                if (down_.feed (0.5f * (x[0] + x[1]), slow)) { down_.give (0, slow_out_[0][slow_at_]); down_.give (1, slow_out_[1][slow_at_]); slow_in_[slow_at_] = slow; if (++slow_at_ == kGrid) { slow_at_ = 0; springs(); } }
                tank_[0].feed.next(); tank_[1].feed.next();
            }
            else
            {
                if (program_ == plate) { const float y = sheetRate_.next (0); float slow = 0.0f; if (sheetRate_.feed (0.5f * (x[0] + x[1]), slow)) { sheetRate_.give (0, sheet_out_[sheet_at_]); sheet_in_[sheet_at_] = slow; if (++sheet_at_ == kGrid) { sheet_at_ = 0; for (float& v : sheet_out_) v = 0.0f; sheet_.hear (sheet_in_); sheet_.add (sheet_out_, 1.0f, 0); } } const float side = 0.2f * (x[0] - x[1]); x[0] = y + side; x[1] = y - side; }
                if (program_ == air) { const float up = amount * sky_.octave (0.5f * (x[0] + x[1]) + 0.30f * back_); x[0] = x[0] + 0.62f * up; x[1] = x[1] + 0.62f * up; }
                quarter_[0].run (x[0], in_[0][at_], in_[1][at_]); quarter_[1].run (x[1], in_[2][at_], in_[3][at_]); feed_[0][at_] = tank_[0].feed.next(); feed_[1][at_] = tank_[1].feed.next();
                wet[0] = out_[0][at_]; wet[1] = out_[1][at_]; if (++at_ == kGrid) { at_ = 0; web(); }
                if (program_ == refract) { float a = 0.0f, b = 0.0f; shards_.run (0.5f * (x[0] + x[1]) + 0.35f * (wet[0] + wet[1]), a, b); wet[0] += much * a; wet[1] += much * b; }
                if (program_ == air) { back_ = 0.5f * (wet[0] + wet[1]); float a = 0.0f, b = 0.0f; sky_.wind (std::abs (back_), a, b); wet[0] += 0.55f * amount * a; wet[1] += 0.55f * amount * b; }
                for (int c = 0; c < 2; ++c) wet[c] += early[c];
            }
            const float wide = width_.next(), mid = 0.5f * (wet[0] + wet[1]), side = 0.5f * wide * (wet[0] - wet[1]), shelf = lowShelf_.next(), k = highCut_.next(), pass = pass_.next(); float y[2] { mid + side, mid - side };
            for (int c = 0; c < 2; ++c) { lows_[c] = settled (lows_[c] + bass_ * (y[c] - lows_[c])); y[c] += shelf * lows_[c]; tops_[c] = settled (tops_[c] + k * (y[c] - tops_[c])); }
            outL[i] = pass * tops_[0]; outR[i] = pass * tops_[1];
        }
    }

private:
    struct Tank { Turning web; Coils coils; Glide feed; int quiet = 1 << 28; };
    float at (int c, int back) const noexcept { return before_[c][(before_at_ - (size_t) back) & before_mask_]; }
    float old (int c, float back) const noexcept { const int k = (int) back; const float f = back - (float) k, a = at (c, k); return f == 0.0f ? a : a + f * (at (c, k + 1) - a); }
    // A tank that hears nothing and has faded away rests.
    void rests (int k, const float* l, const float* r, int step) noexcept { auto& t = tank_[k]; float p = 0.0f; for (int i = 0; i < kGrid; ++i) p = std::max (p, std::max (std::abs (l[i]), std::abs (r[i]))); t.quiet = p > 1.0e-6f ? 0 : std::min (t.quiet + step, 1 << 28); }
    bool wakes (int k) const noexcept { return k == live_ || k == held_ || tank_[k].quiet < (int) (0.7 * fs_) || tank_[k].feed.end() > 0.0f || tank_[k].feed.goal() > 0.0f; }
    void web() noexcept
    {
        for (auto& row : out_) for (float& v : row) v = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            if (! wakes (k)) { tank_[k].web.clear(); continue; }
            float in[4][kGrid], l[kGrid], r[kGrid]; for (int c = 0; c < 4; ++c) for (int i = 0; i < kGrid; ++i) in[c][i] = feed_[k][i] * in_[c][i];
            tank_[k].web.run (in, l, r); rests (k, l, r, kGrid); for (int i = 0; i < kGrid; ++i) { out_[0][i] += l[i]; out_[1][i] += r[i]; }
        }
    }
    void springs() noexcept
    {
        for (auto& row : slow_out_) for (float& v : row) v = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            if (! wakes (k)) continue;
            float in[kGrid], l[kGrid], r[kGrid]; const float from = slow_feed_[k], to = tank_[k].feed.end(); slow_feed_[k] = to; for (int i = 0; i < kGrid; ++i) in[i] = (from + (to - from) * (float) i / kGrid) * slow_in_[i];
            tank_[k].coils.run (in, l, r); rests (k, l, r, (int) (kGrid * fs_ / down_.rate())); for (int i = 0; i < kGrid; ++i) { slow_out_[0][i] += l[i]; slow_out_[1][i] += r[i]; }
        }
    }
    static constexpr double kWallMs[2][9] { { 17.3, 26.9, 33.7, 41.9, 52.1, 60.7, 71.3, 84.1, 97.9 }, { 19.1, 24.7, 36.1, 44.3, 49.9, 63.1, 74.9, 81.7, 101.3 } };
    std::vector<float> before_[2]; size_t before_mask_ = 1023, before_at_ = 0; double wall_[2][9] {}, pass_goal_ = 1.0;
    Grit grit_[2]; Hand hand_; Shards shards_; Sky sky_; wire::LowRate<2> down_; wire::LowRate<1> sheetRate_; Pulse sheet_; Quarter quarter_[2]; Tank tank_[2];
    Glide dry_, width_, x_, shard_, pass_, late_, far_, lowShelf_, highCut_; int program_ = hall, live_ = 0, held_ = -1, at_ = 0, slow_at_ = 0, sheet_at_ = 0;
    float in_[4][kGrid] {}, feed_[2][kGrid] {}, out_[2][kGrid] {}, slow_in_[kGrid] {}, slow_out_[2][kGrid] {}, slow_feed_[2] {}, sheet_in_[kGrid] {}, sheet_out_[kGrid] {}, lows_[2] {}, tops_[2] {}, back_ = 0.0f, bass_ = 0.03f;
};
} // namespace

void addTidalRooms (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.tidal-rooms"; i.name = "Tidal Rooms"; i.reference = "Walrus Audio Mako R1 High-Fidelity Reverb";
    i.note = "After the maker's manual: the six programs, what X does in each of them, Swell on the dry and the wet sound, an even mixture at three o'clock, Rate and Depth that become how often and how loud on RFRCT, the width behind the second function of X, "
             "and Sustain, which holds the reverb that sounds while a second one of the same kind takes what is played. How the maker builds the reverbs is not published: the networks, the seconds behind Decay, the range of Pre-Delay and the corners of Lo and High are ours. "
             "Presets, banks and the three ways to bypass are the app's own; Trails is the second of them.";
    i.params = { icon::knob ("decay", "Decay", 4.5f), icon::knob ("swell", "Swell", 0.0f), icon::percent ("mix", "Mix", 72.0f), choices ("program", "Prog", { "Spring", "Hall", "Plate", "BFR", "RFRCT", "Air" }, hall),
                 icon::knob ("rate", "Rate", 4.0f), icon::knob ("depth", "Depth", 3.0f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 250.0f, 0.0f), icon::knob ("lo", "Lo", 5.0f), icon::knob ("high", "High", 6.0f), icon::knob ("x", "X", 5.0f),
                 icon::toggle ("sustain", "Sustain", false), icon::percent ("width", "Width", 50.0f), icon::tailSwitch() };
    addBlock<TidalRooms> (r, i);
}
} // namespace mr::reverb
