#pragma once
// Four doubles at a time, on x86-64 with AVX2, on ARM with NEON, otherwise plain C++.

#include <cmath>
#include <cstddef>
#include <new>
#include <vector>

#if defined (__AVX2__) && (defined (__FMA__) || defined (_MSC_VER))
 #include <immintrin.h>
 #define MR_AMP_AVX 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define MR_AMP_NEON 1
#endif

#if defined (_MSC_VER) && ! defined (__clang__)
 #define MR_AMP_INLINE __forceinline
 #define MR_AMP_OUTSIDE __declspec (noinline)
 #define MR_AMP_KERNEL __declspec (noinline) __declspec (safebuffers) // no guard value for the arrays on the stack
#else
 #define MR_AMP_INLINE inline __attribute__ ((always_inline))
 #define MR_AMP_OUTSIDE __attribute__ ((noinline))
 #define MR_AMP_KERNEL __attribute__ ((noinline))
#endif

namespace mr::amp::simd
{
constexpr int kWidth = 4;
constexpr int padded (int n) noexcept { return (n + kWidth - 1) & ~(kWidth - 1); }

#if defined (MR_AMP_AVX)
struct Four
{
    __m256d v;
    static MR_AMP_INLINE Four load (const double* p) noexcept { return { _mm256_loadu_pd (p) }; }
    static MR_AMP_INLINE Four all (double x) noexcept         { return { _mm256_set1_pd (x) }; }
    static MR_AMP_INLINE Four each (const double* p) noexcept { return { _mm256_broadcast_sd (p) }; }
    static MR_AMP_INLINE Four of (double a, double b, double c, double d) noexcept { return { _mm256_insertf128_pd (_mm256_castpd128_pd256 (_mm_unpacklo_pd (_mm_set_sd (a), _mm_set_sd (b))), _mm_unpacklo_pd (_mm_set_sd (c), _mm_set_sd (d)), 1) }; }
    MR_AMP_INLINE void store (double* p) const noexcept       { _mm256_storeu_pd (p, v); }
};
MR_AMP_INLINE Four plusProduct (Four a, Four x, Four y) noexcept  { return { _mm256_fmadd_pd (x.v, y.v, a.v) }; }   // a + x y
MR_AMP_INLINE Four minusProduct (Four a, Four x, Four y) noexcept { return { _mm256_fnmadd_pd (x.v, y.v, a.v) }; }  // a - x y
MR_AMP_INLINE Four plus (Four a, Four b) noexcept                 { return { _mm256_add_pd (a.v, b.v) }; }
MR_AMP_INLINE Four minus (Four a, Four b) noexcept                { return { _mm256_sub_pd (a.v, b.v) }; }
MR_AMP_INLINE Four times (Four a, Four b) noexcept                { return { _mm256_mul_pd (a.v, b.v) }; }
MR_AMP_INLINE Four magnitude (Four a) noexcept                    { return { _mm256_andnot_pd (_mm256_set1_pd (-0.0), a.v) }; }
MR_AMP_INLINE Four greater (Four a, Four b) noexcept              { return { _mm256_max_pd (a.v, b.v) }; }
MR_AMP_INLINE bool allBelow (Four a, Four b) noexcept             { return _mm256_movemask_pd (_mm256_cmp_pd (a.v, b.v, _CMP_LT_OQ)) == 15; } // false for what is not a number
MR_AMP_INLINE Four lesser (Four a, Four b) noexcept               { return { _mm256_min_pd (a.v, b.v) }; }                       // b where a is not a number, as in greater()
MR_AMP_INLINE Four ratio (Four a, Four b) noexcept                { return { _mm256_div_pd (a.v, b.v) }; }
MR_AMP_INLINE Four squareRoot (Four a) noexcept                   { return { _mm256_sqrt_pd (a.v) }; }
// A yes or no for each of the four.
struct Mask { __m256d v; };
MR_AMP_INLINE Mask below (Four a, Four b) noexcept                { return { _mm256_cmp_pd (a.v, b.v, _CMP_LT_OQ) }; }
MR_AMP_INLINE Mask both (Mask a, Mask b) noexcept                 { return { _mm256_and_pd (a.v, b.v) }; }
MR_AMP_INLINE Four choose (Mask m, Four yes, Four no) noexcept    { return { _mm256_blendv_pd (no.v, yes.v, m.v) }; }
MR_AMP_INLINE Four only (Mask m, Four a) noexcept                 { return { _mm256_and_pd (m.v, a.v) }; }
MR_AMP_INLINE int bits (Mask m) noexcept                          { return _mm256_movemask_pd (m.v); }
MR_AMP_INLINE Four pick (const double* p, const int* at) noexcept
{
    const __m128d a = _mm_loadh_pd (_mm_load_sd (p + at[0]), p + at[1]), b = _mm_loadh_pd (_mm_load_sd (p + at[2]), p + at[3]);
    return { _mm256_insertf128_pd (_mm256_castpd128_pd256 (a), b, 1) };
}
MR_AMP_INLINE Four pairs (const double* a, const double* b) noexcept { return { _mm256_insertf128_pd (_mm256_castpd128_pd256 (_mm_loadu_pd (a)), _mm_loadu_pd (b), 1) }; }
MR_AMP_INLINE Four firsts (Four a, Four b) noexcept               { return { _mm256_unpacklo_pd (a.v, b.v) }; }                  // a0 b0 a2 b2
MR_AMP_INLINE Four seconds (Four a, Four b) noexcept              { return { _mm256_unpackhi_pd (a.v, b.v) }; }                  // a1 b1 a3 b3
MR_AMP_INLINE Four lowHalves (Four a, Four b) noexcept            { return { _mm256_permute2f128_pd (a.v, b.v, 0x20) }; }        // a0 a1 b0 b1
MR_AMP_INLINE Four highHalves (Four a, Four b) noexcept           { return { _mm256_permute2f128_pd (a.v, b.v, 0x31) }; }        // a2 a3 b2 b3
// Whole parts of numbers that are not negative and fit an int; the result is what remains.
MR_AMP_INLINE Four wholeParts (Four x, int* whole) noexcept
{
    _mm_storeu_si128 ((__m128i*) whole, _mm256_cvttpd_epi32 (x.v));
    return { _mm256_sub_pd (x.v, _mm256_round_pd (x.v, _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC)) };
}
#elif defined (MR_AMP_NEON)
struct Four
{
    float64x2_t a, b;
    static MR_AMP_INLINE Four load (const double* p) noexcept { return { vld1q_f64 (p), vld1q_f64 (p + 2) }; }
    static MR_AMP_INLINE Four all (double x) noexcept         { return { vdupq_n_f64 (x), vdupq_n_f64 (x) }; }
    static MR_AMP_INLINE Four each (const double* p) noexcept { return all (*p); }
    static MR_AMP_INLINE Four of (double a, double b, double c, double d) noexcept { const double x[4] { a, b, c, d }; return load (x); }
    MR_AMP_INLINE void store (double* p) const noexcept       { vst1q_f64 (p, a); vst1q_f64 (p + 2, b); }
};
MR_AMP_INLINE Four plusProduct (Four a, Four x, Four y) noexcept  { return { vfmaq_f64 (a.a, x.a, y.a), vfmaq_f64 (a.b, x.b, y.b) }; }
MR_AMP_INLINE Four minusProduct (Four a, Four x, Four y) noexcept { return { vfmsq_f64 (a.a, x.a, y.a), vfmsq_f64 (a.b, x.b, y.b) }; }
MR_AMP_INLINE Four plus (Four a, Four b) noexcept                 { return { vaddq_f64 (a.a, b.a), vaddq_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four minus (Four a, Four b) noexcept                { return { vsubq_f64 (a.a, b.a), vsubq_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four times (Four a, Four b) noexcept                { return { vmulq_f64 (a.a, b.a), vmulq_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four magnitude (Four a) noexcept                    { return { vabsq_f64 (a.a), vabsq_f64 (a.b) }; }
MR_AMP_INLINE Four greater (Four a, Four b) noexcept              { return { vmaxq_f64 (a.a, b.a), vmaxq_f64 (a.b, b.b) }; }
MR_AMP_INLINE bool allBelow (Four a, Four b) noexcept
{
    const uint64x2_t x = vandq_u64 (vcltq_f64 (a.a, b.a), vcltq_f64 (a.b, b.b));
    return (vgetq_lane_u64 (x, 0) & vgetq_lane_u64 (x, 1)) != 0;
}
MR_AMP_INLINE Four ratio (Four a, Four b) noexcept                { return { vdivq_f64 (a.a, b.a), vdivq_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four squareRoot (Four a) noexcept                   { return { vsqrtq_f64 (a.a), vsqrtq_f64 (a.b) }; }
struct Mask { uint64x2_t a, b; };
MR_AMP_INLINE Mask below (Four a, Four b) noexcept                { return { vcltq_f64 (a.a, b.a), vcltq_f64 (a.b, b.b) }; }
MR_AMP_INLINE Mask both (Mask a, Mask b) noexcept                 { return { vandq_u64 (a.a, b.a), vandq_u64 (a.b, b.b) }; }
MR_AMP_INLINE Four choose (Mask m, Four yes, Four no) noexcept    { return { vbslq_f64 (m.a, yes.a, no.a), vbslq_f64 (m.b, yes.b, no.b) }; }
MR_AMP_INLINE Four only (Mask m, Four a) noexcept                 { return choose (m, a, Four::all (0.0)); }
MR_AMP_INLINE Four lesser (Four a, Four b) noexcept               { return choose (below (a, b), a, b); }
MR_AMP_INLINE int bits (Mask m) noexcept                          { return (int) (vgetq_lane_u64 (m.a, 0) & 1u) | (int) (vgetq_lane_u64 (m.a, 1) & 2u) | (int) (vgetq_lane_u64 (m.b, 0) & 4u) | (int) (vgetq_lane_u64 (m.b, 1) & 8u); }
MR_AMP_INLINE Four pick (const double* p, const int* at) noexcept { return { vld1q_lane_f64 (p + at[1], vld1q_dup_f64 (p + at[0]), 1), vld1q_lane_f64 (p + at[3], vld1q_dup_f64 (p + at[2]), 1) }; }
MR_AMP_INLINE Four pairs (const double* a, const double* b) noexcept { return { vld1q_f64 (a), vld1q_f64 (b) }; }
MR_AMP_INLINE Four firsts (Four a, Four b) noexcept               { return { vtrn1q_f64 (a.a, b.a), vtrn1q_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four seconds (Four a, Four b) noexcept              { return { vtrn2q_f64 (a.a, b.a), vtrn2q_f64 (a.b, b.b) }; }
MR_AMP_INLINE Four lowHalves (Four a, Four b) noexcept            { return { a.a, b.a }; }
MR_AMP_INLINE Four highHalves (Four a, Four b) noexcept           { return { a.b, b.b }; }
MR_AMP_INLINE Four wholeParts (Four x, int* whole) noexcept
{
    const int64x2_t i = vcvtq_s64_f64 (x.a), k = vcvtq_s64_f64 (x.b);
    vst1q_s32 (whole, vcombine_s32 (vmovn_s64 (i), vmovn_s64 (k)));
    return { vsubq_f64 (x.a, vcvtq_f64_s64 (i)), vsubq_f64 (x.b, vcvtq_f64_s64 (k)) };
}
#else
struct Four
{
    double v[4];
    static MR_AMP_INLINE Four load (const double* p) noexcept { return { { p[0], p[1], p[2], p[3] } }; }
    static MR_AMP_INLINE Four all (double x) noexcept         { return { { x, x, x, x } }; }
    static MR_AMP_INLINE Four each (const double* p) noexcept { return all (*p); }
    static MR_AMP_INLINE Four of (double a, double b, double c, double d) noexcept { const double x[4] { a, b, c, d }; return load (x); }
    MR_AMP_INLINE void store (double* p) const noexcept       { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
};
MR_AMP_INLINE Four plusProduct (Four a, Four x, Four y) noexcept  { for (int i = 0; i < 4; ++i) a.v[i] += x.v[i] * y.v[i]; return a; }
MR_AMP_INLINE Four minusProduct (Four a, Four x, Four y) noexcept { for (int i = 0; i < 4; ++i) a.v[i] -= x.v[i] * y.v[i]; return a; }
MR_AMP_INLINE Four plus (Four a, Four b) noexcept                 { for (int i = 0; i < 4; ++i) a.v[i] += b.v[i]; return a; }
MR_AMP_INLINE Four minus (Four a, Four b) noexcept                { for (int i = 0; i < 4; ++i) a.v[i] -= b.v[i]; return a; }
MR_AMP_INLINE Four times (Four a, Four b) noexcept                { for (int i = 0; i < 4; ++i) a.v[i] *= b.v[i]; return a; }
MR_AMP_INLINE Four magnitude (Four a) noexcept                    { for (int i = 0; i < 4; ++i) a.v[i] = std::abs (a.v[i]); return a; }
MR_AMP_INLINE Four greater (Four a, Four b) noexcept              { for (int i = 0; i < 4; ++i) a.v[i] = a.v[i] > b.v[i] ? a.v[i] : b.v[i]; return a; }
MR_AMP_INLINE bool allBelow (Four a, Four b) noexcept             { bool y = true; for (int i = 0; i < 4; ++i) y = y && a.v[i] < b.v[i]; return y; }
MR_AMP_INLINE Four lesser (Four a, Four b) noexcept               { for (int i = 0; i < 4; ++i) a.v[i] = a.v[i] < b.v[i] ? a.v[i] : b.v[i]; return a; }
MR_AMP_INLINE Four ratio (Four a, Four b) noexcept                { for (int i = 0; i < 4; ++i) a.v[i] /= b.v[i]; return a; }
MR_AMP_INLINE Four squareRoot (Four a) noexcept                   { for (int i = 0; i < 4; ++i) a.v[i] = std::sqrt (a.v[i]); return a; }
struct Mask { bool v[4]; };
MR_AMP_INLINE Mask below (Four a, Four b) noexcept                { return { { a.v[0] < b.v[0], a.v[1] < b.v[1], a.v[2] < b.v[2], a.v[3] < b.v[3] } }; }
MR_AMP_INLINE Mask both (Mask a, Mask b) noexcept                 { for (int i = 0; i < 4; ++i) a.v[i] = a.v[i] && b.v[i]; return a; }
MR_AMP_INLINE Four choose (Mask m, Four yes, Four no) noexcept    { for (int i = 0; i < 4; ++i) if (m.v[i]) no.v[i] = yes.v[i]; return no; }
MR_AMP_INLINE Four only (Mask m, Four a) noexcept                 { for (int i = 0; i < 4; ++i) if (! m.v[i]) a.v[i] = 0.0; return a; }
MR_AMP_INLINE int bits (Mask m) noexcept                          { int y = 0; for (int i = 0; i < 4; ++i) y |= m.v[i] ? 1 << i : 0; return y; }
MR_AMP_INLINE Four pick (const double* p, const int* at) noexcept { return { { p[at[0]], p[at[1]], p[at[2]], p[at[3]] } }; }
MR_AMP_INLINE Four pairs (const double* a, const double* b) noexcept { return { { a[0], a[1], b[0], b[1] } }; }
MR_AMP_INLINE Four firsts (Four a, Four b) noexcept               { return { { a.v[0], b.v[0], a.v[2], b.v[2] } }; }
MR_AMP_INLINE Four seconds (Four a, Four b) noexcept              { return { { a.v[1], b.v[1], a.v[3], b.v[3] } }; }
MR_AMP_INLINE Four lowHalves (Four a, Four b) noexcept            { return { { a.v[0], a.v[1], b.v[0], b.v[1] } }; }
MR_AMP_INLINE Four highHalves (Four a, Four b) noexcept           { return { { a.v[2], a.v[3], b.v[2], b.v[3] } }; }
MR_AMP_INLINE Four wholeParts (Four x, int* whole) noexcept       { for (int i = 0; i < 4; ++i) { whole[i] = (int) x.v[i]; x.v[i] -= whole[i]; } return x; }
#endif

// Eight floats, for changes and what is worked out from them.
#if defined (MR_AMP_AVX)
struct Eight
{
    __m256 v;
    static MR_AMP_INLINE Eight load (const float* p) noexcept { return { _mm256_loadu_ps (p) }; }
    static MR_AMP_INLINE Eight all (float x) noexcept         { return { _mm256_set1_ps (x) }; }
    static MR_AMP_INLINE Eight each (const float* p) noexcept { return { _mm256_broadcast_ss (p) }; }
    MR_AMP_INLINE void store (float* p) const noexcept        { _mm256_storeu_ps (p, v); }
};
MR_AMP_INLINE Eight plusProduct (Eight a, Eight x, Eight y) noexcept { return { _mm256_fmadd_ps (x.v, y.v, a.v) }; }   // a + x y
MR_AMP_INLINE Eight plus (Eight a, Eight b) noexcept                 { return { _mm256_add_ps (a.v, b.v) }; }
MR_AMP_INLINE Eight times (Eight a, Eight b) noexcept                { return { _mm256_mul_ps (a.v, b.v) }; }
MR_AMP_INLINE bool allWithin (Eight a, Eight limit) noexcept // no also for what is not a number
{
    return _mm256_movemask_ps (_mm256_cmp_ps (_mm256_andnot_ps (_mm256_set1_ps (-0.0f), a.v), limit.v, _CMP_LT_OQ)) == 255;
}
MR_AMP_INLINE Four first (Eight a) noexcept                          { return { _mm256_cvtps_pd (_mm256_castps256_ps128 (a.v)) }; }
MR_AMP_INLINE Four second (Eight a) noexcept                         { return { _mm256_cvtps_pd (_mm256_extractf128_ps (a.v, 1)) }; }
MR_AMP_INLINE void storeFloats (Four a, float* p) noexcept           { _mm_storeu_ps (p, _mm256_cvtpd_ps (a.v)); }
#elif defined (MR_AMP_NEON)
struct Eight
{
    float32x4_t a, b;
    static MR_AMP_INLINE Eight load (const float* p) noexcept { return { vld1q_f32 (p), vld1q_f32 (p + 4) }; }
    static MR_AMP_INLINE Eight all (float x) noexcept         { return { vdupq_n_f32 (x), vdupq_n_f32 (x) }; }
    static MR_AMP_INLINE Eight each (const float* p) noexcept { return all (*p); }
    MR_AMP_INLINE void store (float* p) const noexcept        { vst1q_f32 (p, a); vst1q_f32 (p + 4, b); }
};
MR_AMP_INLINE Eight plusProduct (Eight a, Eight x, Eight y) noexcept { return { vfmaq_f32 (a.a, x.a, y.a), vfmaq_f32 (a.b, x.b, y.b) }; }
MR_AMP_INLINE Eight plus (Eight a, Eight b) noexcept                 { return { vaddq_f32 (a.a, b.a), vaddq_f32 (a.b, b.b) }; }
MR_AMP_INLINE Eight times (Eight a, Eight b) noexcept                { return { vmulq_f32 (a.a, b.a), vmulq_f32 (a.b, b.b) }; }
MR_AMP_INLINE bool allWithin (Eight a, Eight limit) noexcept
{
    return vminvq_u32 (vandq_u32 (vcltq_f32 (vabsq_f32 (a.a), limit.a), vcltq_f32 (vabsq_f32 (a.b), limit.b))) != 0;
}
MR_AMP_INLINE Four first (Eight a) noexcept                          { return { vcvt_f64_f32 (vget_low_f32 (a.a)), vcvt_high_f64_f32 (a.a) }; }
MR_AMP_INLINE Four second (Eight a) noexcept                         { return { vcvt_f64_f32 (vget_low_f32 (a.b)), vcvt_high_f64_f32 (a.b) }; }
MR_AMP_INLINE void storeFloats (Four a, float* p) noexcept           { vst1q_f32 (p, vcvt_high_f32_f64 (vcvt_f32_f64 (a.a), a.b)); }
#else
struct Eight
{
    float v[8];
    static MR_AMP_INLINE Eight load (const float* p) noexcept { Eight y; for (int i = 0; i < 8; ++i) y.v[i] = p[i]; return y; }
    static MR_AMP_INLINE Eight all (float x) noexcept         { Eight y; for (float& e : y.v) e = x; return y; }
    static MR_AMP_INLINE Eight each (const float* p) noexcept { return all (*p); }
    MR_AMP_INLINE void store (float* p) const noexcept        { for (int i = 0; i < 8; ++i) p[i] = v[i]; }
};
MR_AMP_INLINE Eight plusProduct (Eight a, Eight x, Eight y) noexcept { for (int i = 0; i < 8; ++i) a.v[i] += x.v[i] * y.v[i]; return a; }
MR_AMP_INLINE Eight plus (Eight a, Eight b) noexcept                 { for (int i = 0; i < 8; ++i) a.v[i] += b.v[i]; return a; }
MR_AMP_INLINE Eight times (Eight a, Eight b) noexcept                { for (int i = 0; i < 8; ++i) a.v[i] *= b.v[i]; return a; }
MR_AMP_INLINE bool allWithin (Eight a, Eight limit) noexcept         { bool y = true; for (int i = 0; i < 8; ++i) y = y && std::abs (a.v[i]) < limit.v[i]; return y; }
MR_AMP_INLINE Four first (Eight a) noexcept                          { return { { a.v[0], a.v[1], a.v[2], a.v[3] } }; }
MR_AMP_INLINE Four second (Eight a) noexcept                         { return { { a.v[4], a.v[5], a.v[6], a.v[7] } }; }
MR_AMP_INLINE void storeFloats (Four a, float* p) noexcept           { for (int i = 0; i < 4; ++i) p[i] = (float) a.v[i]; }
#endif

// Two doubles, and the halves of four.
#if defined (MR_AMP_AVX)
struct Two
{
    __m128d v;
    static MR_AMP_INLINE Two load (const double* p) noexcept { return { _mm_loadu_pd (p) }; }
    static MR_AMP_INLINE Two all (double x) noexcept         { return { _mm_set1_pd (x) }; }
    MR_AMP_INLINE double first() const noexcept              { return _mm_cvtsd_f64 (v); }
    MR_AMP_INLINE double second() const noexcept             { return _mm_cvtsd_f64 (_mm_unpackhi_pd (v, v)); }
};
MR_AMP_INLINE Two plusProduct (Two a, Two x, Two y) noexcept { return { _mm_fmadd_pd (x.v, y.v, a.v) }; }
MR_AMP_INLINE Two times (Two a, Two b) noexcept              { return { _mm_mul_pd (a.v, b.v) }; }
MR_AMP_INLINE Two lowHalf (Four a) noexcept                  { return { _mm256_castpd256_pd128 (a.v) }; }
MR_AMP_INLINE Two highHalf (Four a) noexcept                 { return { _mm256_extractf128_pd (a.v, 1) }; }
#elif defined (MR_AMP_NEON)
struct Two
{
    float64x2_t v;
    static MR_AMP_INLINE Two load (const double* p) noexcept { return { vld1q_f64 (p) }; }
    static MR_AMP_INLINE Two all (double x) noexcept         { return { vdupq_n_f64 (x) }; }
    MR_AMP_INLINE double first() const noexcept              { return vgetq_lane_f64 (v, 0); }
    MR_AMP_INLINE double second() const noexcept             { return vgetq_lane_f64 (v, 1); }
};
MR_AMP_INLINE Two plusProduct (Two a, Two x, Two y) noexcept { return { vfmaq_f64 (a.v, x.v, y.v) }; }
MR_AMP_INLINE Two times (Two a, Two b) noexcept              { return { vmulq_f64 (a.v, b.v) }; }
MR_AMP_INLINE Two lowHalf (Four a) noexcept                  { return { a.a }; }
MR_AMP_INLINE Two highHalf (Four a) noexcept                 { return { a.b }; }
#else
struct Two
{
    double v[2];
    static MR_AMP_INLINE Two load (const double* p) noexcept { return { { p[0], p[1] } }; }
    static MR_AMP_INLINE Two all (double x) noexcept         { return { { x, x } }; }
    MR_AMP_INLINE double first() const noexcept              { return v[0]; }
    MR_AMP_INLINE double second() const noexcept             { return v[1]; }
};
MR_AMP_INLINE Two plusProduct (Two a, Two x, Two y) noexcept { return { { a.v[0] + x.v[0] * y.v[0], a.v[1] + x.v[1] * y.v[1] } }; }
MR_AMP_INLINE Two times (Two a, Two b) noexcept              { return { { a.v[0] * b.v[0], a.v[1] * b.v[1] } }; }
MR_AMP_INLINE Two lowHalf (Four a) noexcept                  { return { { a.v[0], a.v[1] } }; }
MR_AMP_INLINE Two highHalf (Four a) noexcept                 { return { { a.v[2], a.v[3] } }; }
#endif

// Whole part of a number that is not negative and fits an int; `rest` is what remains.
MR_AMP_INLINE int wholePart (double x, double& rest) noexcept
{
#if defined (MR_AMP_AVX)
    const __m128d y = _mm_set_sd (x);
    rest = _mm_cvtsd_f64 (_mm_sub_sd (y, _mm_round_sd (y, y, _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC)));
    return _mm_cvttsd_si32 (y);
#else
    const int i = (int) x;
    rest = x - i;
    return i;
#endif
}
MR_AMP_INLINE double squareRoot (double x) noexcept
{
#if defined (MR_AMP_AVX)
    return _mm_cvtsd_f64 (_mm_sqrt_pd (_mm_set1_pd (x)));  // std::sqrt would test for errno
#else
    return std::sqrt (x);
#endif
}

// a + x y of single numbers, in one instruction where there is one.
#if defined (MR_AMP_AVX)
MR_AMP_INLINE double joined (double a, double x, double y) noexcept { return _mm_cvtsd_f64 (_mm_fmadd_sd (_mm_set_sd (x), _mm_set_sd (y), _mm_set_sd (a))); }
#elif defined (MR_AMP_NEON)
MR_AMP_INLINE double joined (double a, double x, double y) noexcept { return std::fma (x, y, a); }
#else
MR_AMP_INLINE double joined (double a, double x, double y) noexcept { return a + x * y; }
#endif

// y[from..rows) += f * x and -= f * x, whole vectors.
MR_AMP_INLINE void add (double* y, const double* x, double f, int from, int rows) noexcept
{
    const Four g = Four::all (f);
    for (int r = from; r < rows; r += kWidth) plusProduct (Four::load (y + r), Four::load (x + r), g).store (y + r);
}
MR_AMP_INLINE void subtract (double* y, const double* x, double f, int from, int rows) noexcept
{
    const Four g = Four::all (f);
    for (int r = from; r < rows; r += kWidth) minusProduct (Four::load (y + r), Four::load (x + r), g).store (y + r);
}

// Products of a matrix, stored by columns, with a vector. A run is some of the columns that
// lie together with the numbers they stand for. The columns go in turn to one, two or four
// sets of sums, so that enough products are under way to keep the multipliers busy; a set
// has `Vectors` times four rows. y = start + the products, or without `Onto` the products.
// The sums are arrays of one dimension because compilers keep only those in registers.
struct Run { const double* matrix; const double* x; int columns; };

template <int Vectors, int Sets, bool Onto, int Runs>
MR_AMP_INLINE void product (double* y, [[maybe_unused]] const double* start, const Run (&runs)[Runs], int stride) noexcept
{
    Four s[Vectors], t[Vectors], u[Vectors], w[Vectors];
    for (int k = 0; k < Vectors; ++k)
    {
        if constexpr (Onto) s[k] = Four::load (start + k * kWidth); else s[k] = Four::all (0.0);
        if constexpr (Sets > 1) t[k] = Four::all (0.0);
        if constexpr (Sets > 2) u[k] = w[k] = Four::all (0.0);
    }
    for (int run = 0; run < Runs; ++run)
    {
        const double* m = runs[run].matrix; const double* x = runs[run].x;
        int left = runs[run].columns;
        if constexpr (Sets > 2)
            for (; left >= 4; left -= 4, m += 4 * stride, x += 4)
            {
                const Four e = Four::each (x), f = Four::each (x + 1), g = Four::each (x + 2), h = Four::each (x + 3);
                for (int k = 0; k < Vectors; ++k)
                {
                    s[k] = plusProduct (s[k], Four::load (m + k * kWidth), e); t[k] = plusProduct (t[k], Four::load (m + stride + k * kWidth), f);
                    u[k] = plusProduct (u[k], Four::load (m + 2 * stride + k * kWidth), g); w[k] = plusProduct (w[k], Four::load (m + 3 * stride + k * kWidth), h);
                }
            }
        if constexpr (Sets > 1)
            for (; left >= 2; left -= 2, m += 2 * stride, x += 2)
            {
                const Four e = Four::each (x), f = Four::each (x + 1);
                for (int k = 0; k < Vectors; ++k) { s[k] = plusProduct (s[k], Four::load (m + k * kWidth), e); t[k] = plusProduct (t[k], Four::load (m + stride + k * kWidth), f); }
            }
        for (; left > 0; --left, m += stride, ++x)
        {
            const Four e = Four::each (x);
            for (int k = 0; k < Vectors; ++k) s[k] = plusProduct (s[k], Four::load (m + k * kWidth), e);
        }
    }
    for (int k = 0; k < Vectors; ++k)
    {
        if constexpr (Sets > 2) s[k] = plus (plus (s[k], t[k]), plus (u[k], w[k]));
        else if constexpr (Sets > 1) s[k] = plus (s[k], t[k]);
        s[k].store (y + k * kWidth);
    }
}
constexpr int setsFor (int vectors) noexcept { return vectors <= 2 ? 4 : (vectors <= 6 ? 2 : 1); }

// The same for any number of rows. y must not be part of x.
template <bool Onto>
inline void productAny (double* y, const double* start, const Run& run, int stride, int rows) noexcept
{
    int r = 0, left = rows / kWidth;
    for (; left >= 4; left -= 4, r += 4 * kWidth) { const Run now[] { { run.matrix + r, run.x, run.columns } }; product<4, 2, Onto> (y + r, start + r, now, stride); }
    const Run now[] { { run.matrix + r, run.x, run.columns } };
    switch (left)
    {
        case 3: product<3, 2, Onto> (y + r, start + r, now, stride); break;
        case 2: product<2, 4, Onto> (y + r, start + r, now, stride); break;
        case 1: product<1, 4, Onto> (y + r, start + r, now, stride); break;
        default: break;
    }
}

// Storage that starts on a cache line.
template <typename T>
struct Aligned
{
    using value_type = T;
    static constexpr std::align_val_t alignment { 64 };
    Aligned() = default;
    template <typename U> Aligned (const Aligned<U>&) noexcept {}
    T* allocate (std::size_t n) { return static_cast<T*> (::operator new (n * sizeof (T), alignment)); }
    void deallocate (T* p, std::size_t) noexcept { ::operator delete (p, alignment); }
    template <typename U> bool operator== (const Aligned<U>&) const noexcept { return true; }
};
using Buffer = std::vector<double, Aligned<double>>;
using Floats = std::vector<float, Aligned<float>>;
} // namespace mr::amp::simd
