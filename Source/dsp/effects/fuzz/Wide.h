#pragma once
// The few loops in which the circuit solver spends its time, four or two numbers at
// once. Plain C++ is the fallback everywhere. Lengths are multiples of four.

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

#if defined(__AVX2__) && (defined(__FMA__) || defined(_MSC_VER))
 #include <immintrin.h>
 #define MR_FUZZ_AVX 1
#elif defined(__aarch64__) || defined(_M_ARM64)
 #include <arm_neon.h>
 #define MR_FUZZ_NEON 1
#endif

#if defined (_MSC_VER)
 #define MR_FUZZ_INLINE __forceinline
#else
 #define MR_FUZZ_INLINE inline __attribute__ ((always_inline))
#endif

namespace mr::fuzz
{
// y += s * a
MR_FUZZ_INLINE void addScaled (double* y, const double* a, double s, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    const __m256d k = _mm256_set1_pd (s);
    for (int n = 0; n < length; n += 4) _mm256_storeu_pd (y + n, _mm256_fmadd_pd (k, _mm256_loadu_pd (a + n), _mm256_loadu_pd (y + n)));
#elif defined(MR_FUZZ_NEON)
    const float64x2_t k = vdupq_n_f64 (s);
    for (int n = 0; n < length; n += 2) vst1q_f64 (y + n, vfmaq_f64 (vld1q_f64 (y + n), k, vld1q_f64 (a + n)));
#else
    for (int n = 0; n < length; ++n) y[n] += s * a[n];
#endif
}

// y = c + s * a + t * b
MR_FUZZ_INLINE void addTwo (double* y, const double* c, const double* a, double s, const double* b, double t, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    const __m256d k = _mm256_set1_pd (s), l = _mm256_set1_pd (t);
    for (int n = 0; n < length; n += 4) _mm256_storeu_pd (y + n, _mm256_fmadd_pd (l, _mm256_loadu_pd (b + n), _mm256_fmadd_pd (k, _mm256_loadu_pd (a + n), _mm256_loadu_pd (c + n))));
#elif defined(MR_FUZZ_NEON)
    const float64x2_t k = vdupq_n_f64 (s), l = vdupq_n_f64 (t);
    for (int n = 0; n < length; n += 2) vst1q_f64 (y + n, vfmaq_f64 (vfmaq_f64 (vld1q_f64 (c + n), k, vld1q_f64 (a + n)), l, vld1q_f64 (b + n)));
#else
    for (int n = 0; n < length; ++n) y[n] = c[n] + s * a[n] + t * b[n];
#endif
}

// y = c + sum of s[j] * column j, with the columns `stride` apart.
#if defined(MR_FUZZ_AVX)
// `Vectors` times four rows, with the running sums in registers. The columns are added in their
// order: in two halves it would be a little quicker, but with other last bits, and a reverse
// reverb behind a fuzz may cut its pieces elsewhere for that (preset "Sugar Static").
template <int Vectors>
MR_FUZZ_INLINE void combineOf (double* y, const double* c, const double* a, int stride, const double* s, int count) noexcept
{
    __m256d p[Vectors];
    for (int k = 0; k < Vectors; ++k) p[k] = _mm256_loadu_pd (c + 4 * k);
    for (; count > 0; --count, a += stride, ++s)
    {
        const __m256d one = _mm256_broadcast_sd (s);
        for (int k = 0; k < Vectors; ++k) p[k] = _mm256_fmadd_pd (one, _mm256_loadu_pd (a + 4 * k), p[k]);
    }
    for (int k = 0; k < Vectors; ++k) _mm256_storeu_pd (y + 4 * k, p[k]);
}
#endif
MR_FUZZ_INLINE void combine (double* y, const double* c, const double* columns, int stride, const double* s, int count, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    int left = length / 4;
    for (; left > 5; left -= 4, y += 16, c += 16, columns += 16) combineOf<4> (y, c, columns, stride, s, count);
    switch (left)
    {
        case 5: combineOf<5> (y, c, columns, stride, s, count); break;
        case 4: combineOf<4> (y, c, columns, stride, s, count); break;
        case 3: combineOf<3> (y, c, columns, stride, s, count); break;
        case 2: combineOf<2> (y, c, columns, stride, s, count); break;
        case 1: combineOf<1> (y, c, columns, stride, s, count); break;
        default: break;
    }
#else
    if (y != c) std::copy (c, c + length, y);
    for (int j = 0; j < count; ++j) addScaled (y, columns + j * stride, s[j], length);
#endif
}

// Largest |a| * weight, and the sum of |a - b|.
MR_FUZZ_INLINE double largest (const double* a, const double* weight, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    const __m256d sign = _mm256_set1_pd (-0.0);
    __m256d m = _mm256_setzero_pd();
    for (int n = 0; n < length; n += 4) m = _mm256_max_pd (_mm256_mul_pd (_mm256_andnot_pd (sign, _mm256_loadu_pd (a + n)), _mm256_loadu_pd (weight + n)), m);
    const __m128d half = _mm_max_pd (_mm256_castpd256_pd128 (m), _mm256_extractf128_pd (m, 1));
    return _mm_cvtsd_f64 (_mm_max_sd (half, _mm_unpackhi_pd (half, half)));
#else
    double m = 0.0;
    for (int n = 0; n < length; ++n) m = std::max (m, std::abs (a[n]) * weight[n]);
    return m;
#endif
}
MR_FUZZ_INLINE double apart (const double* a, const double* b, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    const __m256d sign = _mm256_set1_pd (-0.0);
    __m256d m = _mm256_setzero_pd();
    for (int n = 0; n < length; n += 4) m = _mm256_add_pd (m, _mm256_andnot_pd (sign, _mm256_sub_pd (_mm256_loadu_pd (a + n), _mm256_loadu_pd (b + n))));
    const __m128d half = _mm_add_pd (_mm256_castpd256_pd128 (m), _mm256_extractf128_pd (m, 1));
    return _mm_cvtsd_f64 (_mm_add_sd (half, _mm_unpackhi_pd (half, half)));
#else
    double m = 0.0;
    for (int n = 0; n < length; ++n) m += std::abs (a[n] - b[n]);
    return m;
#endif
}

// x = sign * (g * b - x), the trapezoidal rule for all capacitors and coils. Returns the sum.
MR_FUZZ_INLINE double renew (double* x, const double* sign, const double* g, const double* b, int length) noexcept
{
#if defined(MR_FUZZ_AVX)
    __m256d m = _mm256_setzero_pd();
    for (int n = 0; n < length; n += 4)
    {
        const __m256d y = _mm256_mul_pd (_mm256_loadu_pd (sign + n), _mm256_fmsub_pd (_mm256_loadu_pd (g + n), _mm256_loadu_pd (b + n), _mm256_loadu_pd (x + n)));
        _mm256_storeu_pd (x + n, y);
        m = _mm256_add_pd (m, y);
    }
    const __m128d half = _mm_add_pd (_mm256_castpd256_pd128 (m), _mm256_extractf128_pd (m, 1));
    return _mm_cvtsd_f64 (_mm_add_sd (half, _mm_unpackhi_pd (half, half)));
#else
    double sum = 0.0;
    for (int n = 0; n < length; ++n) { x[n] = sign[n] * (g[n] * b[n] - x[n]); sum += x[n]; }
    return sum;
#endif
}

// exp (x) and its slope, relative error below 1e-9. Beyond 60 the value goes on as a
// straight line, so that a bad step of the solver cannot overflow.
// The numbers are (v[place] - from) * by.
MR_FUZZ_INLINE void exponentials (const double* v0, const int* place, const double* from, const double* by, double* value, double* slope, int length) noexcept
{
    constexpr double top = 60.0, bottom = -700.0, toBinary = 1.4426950408889634;
    constexpr double ln2High = 6.93147180369123816490e-01, ln2Low = 1.90821492927058770002e-10;
    constexpr double rounder = 6755399441055744.0; // 1.5 * 2^52: adding it leaves the integer in the low bits
    constexpr double c2 = 0.5, c3 = 1.0 / 6.0, c4 = 1.0 / 24.0, c5 = 1.0 / 120.0, c6 = 1.0 / 720.0, c7 = 1.0 / 5040.0, c8 = 1.0 / 40320.0;
#if defined(MR_FUZZ_AVX)
    const auto v = [] (double a) { return _mm256_set1_pd (a); };
    for (int n = 0; n < length; n += 4)
    {
        // Fetched one by one from where whole vectors were written, not the other way round, which would stall.
        const __m256d in = _mm256_mul_pd (_mm256_sub_pd (_mm256_setr_pd (v0[place[n]], v0[place[n + 1]], v0[place[n + 2]], v0[place[n + 3]]), _mm256_loadu_pd (from + n)), _mm256_loadu_pd (by + n)), a = _mm256_min_pd (_mm256_max_pd (in, v (bottom)), v (top));
        const __m256d shifted = _mm256_fmadd_pd (a, v (toBinary), v (rounder)), k = _mm256_sub_pd (shifted, v (rounder));
        const __m256d r = _mm256_fnmadd_pd (k, v (ln2Low), _mm256_fnmadd_pd (k, v (ln2High), a)), r2 = _mm256_mul_pd (r, r), r4 = _mm256_mul_pd (r2, r2);
        const __m256d low = _mm256_fmadd_pd (r2, _mm256_fmadd_pd (r, v (c3), v (c2)), _mm256_add_pd (r, v (1.0)));
        const __m256d mid = _mm256_fmadd_pd (r2, _mm256_fmadd_pd (r, v (c7), v (c6)), _mm256_fmadd_pd (r, v (c5), v (c4)));
        const __m256d poly = _mm256_fmadd_pd (r4, _mm256_fmadd_pd (r4, v (c8), mid), low);
        const __m256i power = _mm256_slli_epi64 (_mm256_add_epi64 (_mm256_castpd_si256 (shifted), _mm256_set1_epi64x (1023)), 52);
        const __m256d e = _mm256_mul_pd (poly, _mm256_castsi256_pd (power));
        _mm256_storeu_pd (slope + n, e);
        _mm256_storeu_pd (value + n, _mm256_fmadd_pd (e, _mm256_max_pd (_mm256_sub_pd (in, v (top)), _mm256_setzero_pd()), e));
    }
#elif defined(MR_FUZZ_NEON)
    const auto v = [] (double a) { return vdupq_n_f64 (a); };
    for (int n = 0; n < length; n += 2)
    {
        const float64x2_t in = vmulq_f64 (vsubq_f64 (vsetq_lane_f64 (v0[place[n + 1]], vdupq_n_f64 (v0[place[n]]), 1), vld1q_f64 (from + n)), vld1q_f64 (by + n)), a = vminq_f64 (vmaxq_f64 (in, v (bottom)), v (top));
        const float64x2_t shifted = vfmaq_f64 (v (rounder), a, v (toBinary)), k = vsubq_f64 (shifted, v (rounder));
        const float64x2_t r = vfmsq_f64 (vfmsq_f64 (a, k, v (ln2High)), k, v (ln2Low)), r2 = vmulq_f64 (r, r), r4 = vmulq_f64 (r2, r2);
        const float64x2_t low = vfmaq_f64 (vaddq_f64 (r, v (1.0)), r2, vfmaq_f64 (v (c2), r, v (c3)));
        const float64x2_t mid = vfmaq_f64 (vfmaq_f64 (v (c4), r, v (c5)), r2, vfmaq_f64 (v (c6), r, v (c7)));
        const float64x2_t poly = vfmaq_f64 (low, r4, vfmaq_f64 (mid, r4, v (c8)));
        const int64x2_t power = vshlq_n_s64 (vaddq_s64 (vreinterpretq_s64_f64 (shifted), vdupq_n_s64 (1023)), 52);
        const float64x2_t e = vmulq_f64 (poly, vreinterpretq_f64_s64 (power));
        vst1q_f64 (slope + n, e);
        vst1q_f64 (value + n, vfmaq_f64 (e, e, vmaxq_f64 (vsubq_f64 (in, v (top)), v (0.0))));
    }
#else
    for (int n = 0; n < length; ++n)
    {
        const double in = (v0[place[n]] - from[n]) * by[n], a = std::min (std::max (in, bottom), top), shifted = a * toBinary + rounder, k = shifted - rounder;
        const double r = (a - k * ln2High) - k * ln2Low, r2 = r * r, r4 = r2 * r2;
        const double poly = (1.0 + r + r2 * (c2 + r * c3)) + r4 * ((c4 + r * c5 + r2 * (c6 + r * c7)) + r4 * c8);
        const double e = poly * std::bit_cast<double> ((std::bit_cast<uint64_t> (shifted) + 1023u) << 52);
        slope[n] = e;
        value[n] = e + e * std::max (in - top, 0.0);
    }
#endif
}
// The same for numbers that lie one after the other.
inline void exponentials (const double* x, double* value, double* slope, int length) noexcept
{
    static constexpr int place[4] { 0, 1, 2, 3 };
    static constexpr double from[4] {}, by[4] { 1.0, 1.0, 1.0, 1.0 };
    for (int n = 0; n < length; n += 4) exponentials (x + n, place, from, by, value + n, slope + n, 4);
}
} // namespace mr::fuzz
