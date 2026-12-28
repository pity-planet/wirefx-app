#pragma once
// exp() for junctions, good to eleven digits, without a call or a table.
//
// Newton's method waits for every exponential before it can go on, so what counts is how long
// one takes, not how many fit side by side: the powers are gathered in pairs instead of one
// after the other, which halves the time.

#include <bit>
#include <cmath>
#include <cstdint>

#if defined (__AVX2__) && (defined (__FMA__) || defined (_MSC_VER))
 #include <immintrin.h>
#endif

namespace mr::dsp
{
// a * b + c
inline double fusedSum (double a, double b, double c) noexcept
{
#if defined (__AVX2__) && (defined (__FMA__) || defined (_MSC_VER))
    return _mm_cvtsd_f64 (_mm_fmadd_sd (_mm_set_sd (a), _mm_set_sd (b), _mm_set_sd (c)));
#elif defined (__aarch64__) || defined (_M_ARM64)
    return std::fma (a, b, c);
#else
    return a * b + c;
#endif
}

#if defined (_MSC_VER)
__forceinline
#else
inline __attribute__ ((always_inline))
#endif
double quickExp (double x) noexcept // |x| up to 700
{
    constexpr double shift = 6755399441055744.0;  // 1.5 * 2^52: adding it rounds and leaves the whole number in the last bits
    const double t = fusedSum (x, 1.4426950408889634, shift), k = t - shift;
    const double r = fusedSum (k, -1.90821492927058770002e-10, fusedSum (k, -0.693147180369123816490, x)), r2 = r * r, r4 = r2 * r2;
    const double low = fusedSum (fusedSum (r, 1.0 / 6, 1.0 / 2), r2, 1.0 + r);
    const double middle = fusedSum (fusedSum (r, 1.0 / 5040, 1.0 / 720), r2, fusedSum (r, 1.0 / 120, 1.0 / 24));
    const double p = fusedSum (fusedSum (fusedSum (r, 1.0 / 362880, 1.0 / 40320), r4, middle), r4, low);
    return p * std::bit_cast<double> ((std::bit_cast<uint64_t> (t) + 1023u) << 52);
}
} // namespace mr::dsp
