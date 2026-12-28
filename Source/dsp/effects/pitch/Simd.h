#pragma once
// Eight floats at a time, for the few loops of this family that carry the load:
// correlation sums, interpolation kernels, the filter bank.
//
// With AVX2 the type is one register. Everywhere else it is a plain array that a
// compiler turns into whatever the processor has, NEON on Apple silicon.
// Define MR_PITCH_PLAIN to test the array version on a PC.

#include <algorithm>
#include <cmath>
#include <utility>

#if defined (__AVX2__) && ! defined (MR_PITCH_PLAIN)
 #define MR_PITCH_AVX2 1
 #include <immintrin.h>
#endif

namespace mr::pitch
{
constexpr int kLanes = 8;
constexpr int roundUp (int n) noexcept { return (n + kLanes - 1) / kLanes * kLanes; }

#if MR_PITCH_AVX2

struct Mask { __m256 m; };
struct Vec
{
    __m256 v;
    Vec() noexcept : v (_mm256_setzero_ps()) {}
    Vec (__m256 x) noexcept : v (x) {}
    Vec (float x) noexcept : v (_mm256_set1_ps (x)) {}
    static Vec load (const float* p) noexcept { return _mm256_loadu_ps (p); }
    void store (float* p) const noexcept      { _mm256_storeu_ps (p, v); }
};
inline Vec operator+ (Vec a, Vec b) noexcept { return _mm256_add_ps (a.v, b.v); }
inline Vec operator- (Vec a, Vec b) noexcept { return _mm256_sub_ps (a.v, b.v); }
inline Vec operator* (Vec a, Vec b) noexcept { return _mm256_mul_ps (a.v, b.v); }
inline Vec operator/ (Vec a, Vec b) noexcept { return _mm256_div_ps (a.v, b.v); }
#if defined (__FMA__) || defined (_MSC_VER)
inline Vec mulAdd (Vec a, Vec b, Vec c) noexcept { return _mm256_fmadd_ps (a.v, b.v, c.v); }   // a b + c
inline Vec mulSub (Vec a, Vec b, Vec c) noexcept { return _mm256_fmsub_ps (a.v, b.v, c.v); }   // a b - c
#else
inline Vec mulAdd (Vec a, Vec b, Vec c) noexcept { return a * b + c; }
inline Vec mulSub (Vec a, Vec b, Vec c) noexcept { return a * b - c; }
#endif
inline Vec root (Vec a) noexcept             { return _mm256_sqrt_ps (a.v); }
inline Vec smaller (Vec a, Vec b) noexcept   { return _mm256_min_ps (a.v, b.v); }
inline Vec larger (Vec a, Vec b) noexcept    { return _mm256_max_ps (a.v, b.v); }
inline Mask operator< (Vec a, Vec b) noexcept { return { _mm256_cmp_ps (a.v, b.v, _CMP_LT_OQ) }; }
inline Vec choose (Mask m, Vec yes, Vec no) noexcept { return _mm256_blendv_ps (no.v, yes.v, m.m); }
inline float sum (Vec a) noexcept
{
    const __m128 h = _mm_add_ps (_mm256_castps256_ps128 (a.v), _mm256_extractf128_ps (a.v, 1));
    const __m128 q = _mm_add_ps (h, _mm_movehl_ps (h, h));
    return _mm_cvtss_f32 (_mm_add_ss (q, _mm_shuffle_ps (q, q, 1)));
}

inline Vec reversed (Vec a) noexcept { return _mm256_permutevar8x32_ps (a.v, _mm256_setr_epi32 (7, 6, 5, 4, 3, 2, 1, 0)); }
// Rows become columns.
inline void transpose (Vec (&r)[8]) noexcept
{
    __m256 a[8], b[8];
    for (int i = 0; i < 8; i += 2) { a[i] = _mm256_unpacklo_ps (r[i].v, r[i + 1].v); a[i + 1] = _mm256_unpackhi_ps (r[i].v, r[i + 1].v); }
    for (int i = 0; i < 8; i += 4)
    {
        b[i]     = _mm256_shuffle_ps (a[i],     a[i + 2], _MM_SHUFFLE (1, 0, 1, 0)); b[i + 1] = _mm256_shuffle_ps (a[i],     a[i + 2], _MM_SHUFFLE (3, 2, 3, 2));
        b[i + 2] = _mm256_shuffle_ps (a[i + 1], a[i + 3], _MM_SHUFFLE (1, 0, 1, 0)); b[i + 3] = _mm256_shuffle_ps (a[i + 1], a[i + 3], _MM_SHUFFLE (3, 2, 3, 2));
    }
    for (int i = 0; i < 4; ++i) { r[i].v = _mm256_permute2f128_ps (b[i], b[i + 4], 0x20); r[i + 4].v = _mm256_permute2f128_ps (b[i], b[i + 4], 0x31); }
}

#else

struct Mask { bool m[kLanes]; };
struct Vec
{
    float v[kLanes];
    Vec() noexcept : Vec (0.0f) {}
    Vec (float x) noexcept { for (float& a : v) a = x; }
    static Vec load (const float* p) noexcept { Vec r; for (int i = 0; i < kLanes; ++i) r.v[i] = p[i]; return r; }
    void store (float* p) const noexcept      { for (int i = 0; i < kLanes; ++i) p[i] = v[i]; }
};
template <typename Fn> inline Vec each (Fn&& fn) noexcept { Vec r; for (int i = 0; i < kLanes; ++i) r.v[i] = fn (i); return r; }
inline Vec operator+ (Vec a, Vec b) noexcept { return each ([&] (int i) { return a.v[i] + b.v[i]; }); }
inline Vec operator- (Vec a, Vec b) noexcept { return each ([&] (int i) { return a.v[i] - b.v[i]; }); }
inline Vec operator* (Vec a, Vec b) noexcept { return each ([&] (int i) { return a.v[i] * b.v[i]; }); }
inline Vec operator/ (Vec a, Vec b) noexcept { return each ([&] (int i) { return a.v[i] / b.v[i]; }); }
inline Vec mulAdd (Vec a, Vec b, Vec c) noexcept { return each ([&] (int i) { return a.v[i] * b.v[i] + c.v[i]; }); }
inline Vec mulSub (Vec a, Vec b, Vec c) noexcept { return each ([&] (int i) { return a.v[i] * b.v[i] - c.v[i]; }); }
inline Vec root (Vec a) noexcept             { return each ([&] (int i) { return std::sqrt (a.v[i]); }); }
inline Vec smaller (Vec a, Vec b) noexcept   { return each ([&] (int i) { return a.v[i] < b.v[i] ? a.v[i] : b.v[i]; }); }
inline Vec larger (Vec a, Vec b) noexcept    { return each ([&] (int i) { return a.v[i] > b.v[i] ? a.v[i] : b.v[i]; }); }
inline Mask operator< (Vec a, Vec b) noexcept { Mask r; for (int i = 0; i < kLanes; ++i) r.m[i] = a.v[i] < b.v[i]; return r; }
inline Vec choose (Mask m, Vec yes, Vec no) noexcept { return each ([&] (int i) { return m.m[i] ? yes.v[i] : no.v[i]; }); }
inline Vec reversed (Vec a) noexcept { return each ([&] (int i) { return a.v[kLanes - 1 - i]; }); }
inline void transpose (Vec (&r)[8]) noexcept { for (int i = 0; i < 8; ++i) for (int j = i + 1; j < 8; ++j) std::swap (r[i].v[j], r[j].v[i]); }
inline float sum (Vec a) noexcept { return ((a.v[0] + a.v[1]) + (a.v[2] + a.v[3])) + ((a.v[4] + a.v[5]) + (a.v[6] + a.v[7])); }

#endif

inline float dot (const float* a, const float* b, int n) noexcept
{
    Vec s0, s1;
    int i = 0;
    for (; i + 2 * kLanes <= n; i += 2 * kLanes)
    {
        s0 = mulAdd (Vec::load (a + i), Vec::load (b + i), s0);
        s1 = mulAdd (Vec::load (a + i + kLanes), Vec::load (b + i + kLanes), s1);
    }
    for (; i + kLanes <= n; i += kLanes) s0 = mulAdd (Vec::load (a + i), Vec::load (b + i), s0);
    float s = sum (s0 + s1);
    for (; i < n; ++i) s += a[i] * b[i];
    return s;
}
} // namespace mr::pitch
