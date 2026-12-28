#pragma once
// Four doubles handled at once, on whatever the processor offers.

#include <cmath>

#if defined (__AVX2__)
 #include <immintrin.h>
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
#endif

namespace mr::drive
{
#if defined (__AVX2__)

// a * b + c
inline double fused (double a, double b, double c) noexcept { return _mm_cvtsd_f64 (_mm_fmadd_sd (_mm_set_sd (a), _mm_set_sd (b), _mm_set_sd (c))); }

struct Four
{
    __m256d v;
    static Four load (const double* p) noexcept { return { _mm256_loadu_pd (p) }; }
    static Four all (double x) noexcept         { return { _mm256_set1_pd (x) }; }
    static Four of (double a, double b, double c, double d) noexcept { return { _mm256_setr_pd (a, b, c, d) }; }
    void store (double* p) const noexcept       { _mm256_storeu_pd (p, v); }
    // this + a * b
    Four plus (Four a, Four b) const noexcept   { return { _mm256_fmadd_pd (a.v, b.v, v) }; }
    Four minus (Four a, Four b) const noexcept  { return { _mm256_fnmadd_pd (a.v, b.v, v) }; }
    Four times (Four a) const noexcept          { return { _mm256_mul_pd (v, a.v) }; }
    Four less (Four a) const noexcept           { return { _mm256_sub_pd (v, a.v) }; }
    Four sum (Four a) const noexcept            { return { _mm256_add_pd (v, a.v) }; }
    // Is some |this - a| more than `most`, or not a number?
    bool anyFurther (Four a, Four most) const noexcept
    {
        return _mm256_movemask_pd (_mm256_cmp_pd (_mm256_andnot_pd (_mm256_set1_pd (-0.0), _mm256_sub_pd (v, a.v)), most.v, _CMP_NLE_UQ)) != 0;
    }
    bool anyOutside (Four lo, Four hi) const noexcept
    {
        return _mm256_movemask_pd (_mm256_or_pd (_mm256_cmp_pd (v, hi.v, _CMP_GT_OQ), _mm256_cmp_pd (v, lo.v, _CMP_LT_OQ))) != 0;
    }
};

#elif defined (__aarch64__) || defined (_M_ARM64)

inline double fused (double a, double b, double c) noexcept { return std::fma (a, b, c); }

struct Four
{
    float64x2_t a, b;
    static Four load (const double* p) noexcept { return { vld1q_f64 (p), vld1q_f64 (p + 2) }; }
    static Four all (double x) noexcept         { return { vdupq_n_f64 (x), vdupq_n_f64 (x) }; }
    static Four of (double a, double b, double c, double d) noexcept { return { vsetq_lane_f64 (b, vdupq_n_f64 (a), 1), vsetq_lane_f64 (d, vdupq_n_f64 (c), 1) }; }
    void store (double* p) const noexcept       { vst1q_f64 (p, a); vst1q_f64 (p + 2, b); }
    Four plus (Four x, Four y) const noexcept   { return { vfmaq_f64 (a, x.a, y.a), vfmaq_f64 (b, x.b, y.b) }; }
    Four minus (Four x, Four y) const noexcept  { return { vfmsq_f64 (a, x.a, y.a), vfmsq_f64 (b, x.b, y.b) }; }
    Four times (Four x) const noexcept          { return { vmulq_f64 (a, x.a), vmulq_f64 (b, x.b) }; }
    Four less (Four x) const noexcept           { return { vsubq_f64 (a, x.a), vsubq_f64 (b, x.b) }; }
    Four sum (Four x) const noexcept            { return { vaddq_f64 (a, x.a), vaddq_f64 (b, x.b) }; }
    bool anyFurther (Four x, Four most) const noexcept
    {
        const uint64x2_t near = vandq_u64 (vcleq_f64 (vabdq_f64 (a, x.a), most.a), vcleq_f64 (vabdq_f64 (b, x.b), most.b));
        return (vgetq_lane_u64 (near, 0) & vgetq_lane_u64 (near, 1)) == 0;
    }
    bool anyOutside (Four lo, Four hi) const noexcept
    {
        const uint64x2_t one = vorrq_u64 (vcgtq_f64 (a, hi.a), vcltq_f64 (a, lo.a)), two = vorrq_u64 (vcgtq_f64 (b, hi.b), vcltq_f64 (b, lo.b));
        const uint64x2_t both = vorrq_u64 (one, two);
        return (vgetq_lane_u64 (both, 0) | vgetq_lane_u64 (both, 1)) != 0;
    }
};

#else

inline double fused (double a, double b, double c) noexcept { return a * b + c; }

struct Four
{
    double v[4];
    static Four load (const double* p) noexcept { return { { p[0], p[1], p[2], p[3] } }; }
    static Four all (double x) noexcept         { return { { x, x, x, x } }; }
    static Four of (double a, double b, double c, double d) noexcept { return { { a, b, c, d } }; }
    void store (double* p) const noexcept       { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    Four plus (Four a, Four b) const noexcept   { Four r = *this; for (int i = 0; i < 4; ++i) r.v[i] += a.v[i] * b.v[i]; return r; }
    Four minus (Four a, Four b) const noexcept  { Four r = *this; for (int i = 0; i < 4; ++i) r.v[i] -= a.v[i] * b.v[i]; return r; }
    Four times (Four a) const noexcept          { Four r = *this; for (int i = 0; i < 4; ++i) r.v[i] *= a.v[i]; return r; }
    Four less (Four a) const noexcept           { Four r = *this; for (int i = 0; i < 4; ++i) r.v[i] -= a.v[i]; return r; }
    Four sum (Four a) const noexcept            { Four r = *this; for (int i = 0; i < 4; ++i) r.v[i] += a.v[i]; return r; }
    bool anyFurther (Four a, Four most) const noexcept
    {
        bool any = false;
        for (int i = 0; i < 4; ++i) any = any || ! (std::abs (v[i] - a.v[i]) <= most.v[i]);
        return any;
    }
    bool anyOutside (Four lo, Four hi) const noexcept
    {
        bool any = false;
        for (int i = 0; i < 4; ++i) any = any || v[i] > hi.v[i] || v[i] < lo.v[i];
        return any;
    }
};

#endif
} // namespace mr::drive
