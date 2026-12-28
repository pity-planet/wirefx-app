#pragma once
// Elementary parts of the studio spaces: an eight-point read, a line, a loss filter, a vector
// of eight, a clean change of programme. No structure lives here; every block has a network of
// its own in its own file.

#include "Loops.h"
#include "Parts.h"

#if defined (__AVX2__) && (defined (__FMA__) || defined (_MSC_VER))
 #include <immintrin.h>
 #define MR_STUDIO_AVX 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define MR_STUDIO_NEON 1
#endif

namespace mr::reverb::studio
{
// --- eight-point reads ------------------------------------------------------------------
// Windowed sinc in 256 places between two samples, straight in between. Scaled so that no
// frequency gains anything: a loop without loss has to stay below one.
struct Kernel
{
    static constexpr int kPlaces = 256, kPoints = 8;
    alignas (32) float c[kPlaces + 1][kPoints];
    Kernel()
    {
        static constexpr double kBeta = 5.2;
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 24; ++k) { t *= 0.25 * x * x / (k * k); s += t; } return s; };
        double most = 1.0;
        double h[kPlaces + 1][kPoints];
        for (int p = 0; p <= kPlaces; ++p)
        {
            double sum = 0.0;
            for (int k = 0; k < kPoints; ++k)
            {
                const double x = k - 4 + (double) p / kPlaces, e = 1.0 - x * x / 16.0;
                h[p][k] = (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * (e > 0.0 ? bessel (kBeta * std::sqrt (e)) / bessel (kBeta) : 0.0);
                sum += h[p][k];
            }
            for (double& v : h[p]) v /= sum;
            if (p % 16 == 0) for (int f = 1; f < 40; ++f)
            {
                double re = 0.0, im = 0.0;
                for (int k = 0; k < kPoints; ++k) { re += h[p][k] * std::cos (kPi * f * k / 40.0); im += h[p][k] * std::sin (kPi * f * k / 40.0); }
                most = std::max (most, std::hypot (re, im));
            }
        }
        for (int p = 0; p <= kPlaces; ++p) for (int k = 0; k < kPoints; ++k) c[p][k] = (float) (h[p][k] / most);
    }
};
inline const Kernel kKernel;

// `f` in 0 .. 1 back in time from x[4].
inline float between (const float* x, float f) noexcept
{
    const float place = f * (float) Kernel::kPlaces;
    const int p = std::min ((int) place, Kernel::kPlaces - 1);
    const float q = place - (float) p;
    const float* const a = kKernel.c[p]; const float* const b = kKernel.c[p + 1];
#if defined (MR_STUDIO_AVX)
    const __m256 ca = _mm256_load_ps (a), cb = _mm256_load_ps (b);
    const __m256 m = _mm256_mul_ps (_mm256_fmadd_ps (_mm256_set1_ps (q), _mm256_sub_ps (cb, ca), ca), _mm256_loadu_ps (x));
    const __m128 s = _mm_add_ps (_mm256_castps256_ps128 (m), _mm256_extractf128_ps (m, 1));
    const __m128 t = _mm_add_ps (s, _mm_movehl_ps (s, s));
    return _mm_cvtss_f32 (_mm_add_ss (t, _mm_shuffle_ps (t, t, 1)));
#elif defined (MR_STUDIO_NEON)
    const float32x4_t a0 = vld1q_f32 (a), a1 = vld1q_f32 (a + 4);
    const float32x4_t c0 = vfmaq_n_f32 (a0, vsubq_f32 (vld1q_f32 (b), a0), q), c1 = vfmaq_n_f32 (a1, vsubq_f32 (vld1q_f32 (b + 4), a1), q);
    return vaddvq_f32 (vfmaq_f32 (vmulq_f32 (c0, vld1q_f32 (x)), c1, vld1q_f32 (x + 4)));
#else
    float s = 0.0f;
    for (int k = 0; k < 8; ++k) s += (a[k] + q * (b[k] - a[k])) * x[k];
    return s;
#endif
}

// --- one line ------------------------------------------------------------------------------
// Delay 1 is the sample written last. Read first, then write.
class Line
{
public:
    void prepare (double longest)
    {
        size_t n = 64;
        while ((double) n < longest + 24.0) n <<= 1;
        mask_ = n - 1; data_.assign (n + kGuard, 0.0f); at_ = 0;
    }
    void reset() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); at_ = 0; }
    double longest() const noexcept { return (double) mask_ - 16.0; }
    void write (float x) noexcept
    {
        const size_t w = at_ & mask_;
        data_[w] = settled (x);
        if (w < kGuard) data_[w + mask_ + 1] = data_[w];
        ++at_;
    }
    float tap (int delay) const noexcept { return data_[(at_ - (size_t) delay) & mask_]; }
    // Eight points: next to nothing lost below 15 kHz. Delay of 5 or more.
    float read (double delay) const noexcept
    {
        const double d = std::clamp (delay, 5.0, longest());
        const auto i = (size_t) d;
        return between (data_.data() + ((at_ - i - 4) & mask_), (float) (d - (double) i));
    }
    // Four points, cheaper and a little darker. Delay of 3 or more.
    float soft (double delay) const noexcept
    {
        const double d = std::clamp (delay, 3.0, longest());
        const auto i = (size_t) d; const float f = (float) (d - (double) i);
        const float* const x = data_.data() + ((at_ - i - 2) & mask_);
        const float a = x[3], b = x[2], c = x[1], e = x[0];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    static constexpr size_t kGuard = 8;
    std::vector<float> data_ = std::vector<float> (64 + kGuard, 0.0f);
    size_t mask_ = 63, at_ = 0;
};

// A delay time that glides, and is moved, in straight pieces of one grid step.
struct Place        // never moves faster than a tape could be wound: a thrown dial bends the pitch and does not chirp
{
    double base = 0.0, goal = 0.0, now = 0.0, step = 0.0;
    void set (double samples, bool jump) noexcept { goal = samples; if (jump) { base = now = goal; step = 0.0; } }
    void tick (double k, double sway = 0.0) noexcept { base += std::clamp (k * (goal - base), -2.0 * kGrid, 0.85 * kGrid); step = (std::max (base + sway, 5.0) - now) / kGrid; }
    double next() noexcept { const double v = now; now += step; return v; }
};

// All-pass around a line that may move.
struct Pass
{
    Line line; Place at;
    float process (float x, float g) noexcept { const float d = line.read (at.next()), v = x - g * d; line.write (v); return g * v + d; }
};

// The same with a length that stays.
struct Still
{
    // Another length comes up beside the old one.
    Line line; int delay = 32, now = 0, was = 0; float mix = 1.0f;
    void reset() noexcept { line.reset(); now = 0; mix = 1.0f; }
    float process (float x, float g) noexcept
    {
        if (now != delay && mix >= 1.0f) { was = now; mix = now == 0 ? 1.0f : 0.0f; now = delay; }
        float d = line.tap (now); if (mix < 1.0f) { const float o = line.tap (was); d = o + mix * (d - o); mix = std::min (1.0f, mix + 1.0f / 960.0f); }
        const float v = x - g * d; line.write (v); return g * v + d;
    }
};

// Loss of one delay at low, middle and high frequencies (see Decay in Loops.h).
struct Loss
{
    LossGains k, goal; float z1 = 0.0f, z2 = 0.0f;
    void reset() noexcept { z1 = z2 = 0.0f; }
    void set (const LossGains& g, bool now) noexcept { goal = g; if (now) k = g; }
    void tick() noexcept
    {
        const auto go = [] (float& a, float b) { a += 0.06f * (b - a); };
        go (k.b0, goal.b0); go (k.b1, goal.b1); go (k.a1, goal.a1); go (k.c0, goal.c0); go (k.c1, goal.c1); go (k.d1, goal.d1);
    }
    float process (float x) noexcept
    {
        const float y = k.b0 * x + z1; z1 = settled (k.b1 * x - k.a1 * y);
        const float w = k.c0 * y + z2; z2 = settled (k.c1 * y - k.d1 * w);
        return w;
    }
};

// Fades out, lets the owner rearrange itself in the silence, fades in.
class Scene
{
public:
    void prepare (double fs) noexcept { step_ = (float) (1.0 / (0.012 * fs)); rest(); }
    void rest() noexcept              { at_ = in_ = 1.0f; asked_ = false; }
    void ask() noexcept               { asked_ = true; }
    bool due() noexcept               { if (asked_ && at_ <= 0.0f) { asked_ = false; in_ = 0.0f; return true; } return false; }   // on the grid
    float next() noexcept             { at_ = asked_ ? std::max (0.0f, at_ - step_) : std::min (1.0f, at_ + step_); return at_; }
    // For what goes into lines that the owner has emptied: its first sample would come back as a click. Once per sample.
    float enter() noexcept            { if (asked_) return at_; if (in_ >= 1.0f) return 1.0f; in_ = std::min (1.0f, in_ + step_); return in_ * in_ * (3.0f - 2.0f * in_); }
private:
    float at_ = 1.0f, in_ = 1.0f, step_ = 0.001f;
    bool asked_ = false;
};

// Bounded at 1, nearly straight up to a third.
inline float soften (float x) noexcept { const float y = std::clamp (x, -1.5f, 1.5f); return y - y * y * y * (4.0f / 27.0f); }

// --- controls that several blocks have ------------------------------------------------------------
inline ParamSpec percent (std::string id, std::string name, float def, float min = 0.0f, float max = 100.0f) { return linear (std::move (id), std::move (name), Unit::percent, min, max, def); }
inline ParamSpec lowCutParam (float def)  { return logParam ("lowcut", "Low Cut", Unit::hertz, 10.0f, 2000.0f, def); }
inline ParamSpec highCutParam (float def) { return logParam ("highcut", "High Cut", Unit::hertz, 500.0f, 20000.0f, def); }
template <typename T>
void addTo (Registry& r, const char* category, EffectInfo info)
{
    info.category = category;
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added);
}
} // namespace mr::reverb::studio
