#pragma once
// What the files that hold the running network share. Nobody else needs this.

#include "Network.h"

#include "Constants.h"

#include <algorithm>
#include <cmath>

namespace mr::amp
{
constexpr int kMaxRows = 72, kMaxSlopes = 160;               // of a cluster
constexpr int kMaxAllRows = 512, kMaxNodes = 64, kMaxCurrents = 256; // of all
constexpr int kMaxLost = 36;                                 // currents of a stage, for refine()
constexpr int kMaxSlots = 2 * kMaxNodes + kMaxCurrents;
constexpr int kFull = 64, kSoon = 8, kRestate = 4096;        // steps after which memory, also after a hard one, and voltages are worked out in full
constexpr int kMaxRenewals = 1000;                           // rounding errors of a renewed matrix stay far below what matters
constexpr double kNarrow = 0.1;                              // of one over the tolerance of a cluster: a step may be ten times that, the next one would be far smaller
constexpr double kBand = 0.12;                               // of itself: so far a slope may move before it is worked in again

// How the current of a device hangs on its controls: which of its currents, the first
// control and slope, and how many. A slope of current 0 of a triode: against plate, then grid.
struct Slopes { int current, control, slope, count; };
struct SlopeList { const Slopes* first; int count; };
inline constexpr Slopes kTriode[] { { 0, 0, 0, 2 }, { 1, 1, 2, 1 } };
inline constexpr Slopes kPentode[] { { 0, 0, 0, 3 }, { 1, 0, 4, 3 }, { 2, 2, 3, 1 } };
inline constexpr Slopes kOne[] { { 0, 0, 0, 1 } }, kTwo[] { { 0, 0, 0, 2 } };
constexpr int slopesIn (int kind) noexcept { return kind == 0 ? 3 : (kind == 1 ? 7 : 2); } // of a triode, a pentode, others
constexpr SlopeList slopesOf (bool triode, bool pentode, int controls) noexcept
{
    return triode ? SlopeList { kTriode, 2 } : (pentode ? SlopeList { kPentode, 3 } : (controls == 2 ? SlopeList { kTwo, 1 } : SlopeList { kOne, 1 }));
}

// see below
template <typename Number> MR_AMP_INLINE void addShare (Number* y, const Number* x, double share, int rows) noexcept
{
    if constexpr (sizeof (Number) == sizeof (float))
    {
        const simd::Eight f = simd::Eight::all ((float) share);
        for (int k = 0; k < rows; k += 8) simd::plusProduct (simd::Eight::load (y + k), simd::Eight::load (x + k), f).store (y + k);
    }
    else simd::add (y, x, share, 0, rows);
}

// The same for the matrix of the whole amplifier, to the same bits. What every column gets is worked
// out first, four columns at a time, and the columns then change by four vectors at a time: with one
// a turn, the turns took as long as the numbers, and longer still where the linker put them badly.
// The last eight rows stay out: they are the place that is always zero, see Whole::triodeRows.
MR_AMP_KERNEL inline double renewWhole (float* matrix, int rows, int columns, int current, const int* row, const double* change, int count) noexcept
{
    using simd::Eight;
    alignas (32) float column[kMaxAllRows];
    alignas (32) double share[kMaxSlots + 4];
    const int most = rows - 8;
    const float* const own = matrix + current * rows;
    for (int r = 0; r < rows; r += 8) Eight::load (own + r).store (column + r);
    double d = 1.0; for (int k = 0; k < count; ++k) d -= change[k] * column[row[k]];
    if (! (std::abs (d) > 1.0e-9)) d = 1.0e-9;                // two states of the circuit meet here
    const double inverse = 1.0 / d;
    {
        const std::ptrdiff_t R = rows;
        int j = 0;
       #if defined (MR_AMP_AVX)
        const float* m = matrix;
        const __m256d over = _mm256_set1_pd (inverse);
        for (; j + 4 <= columns; j += 4, m += 4 * R)
        {
            const float* x = m + row[0];
            __m256d y = _mm256_mul_pd (_mm256_set1_pd (change[0]), _mm256_cvtps_pd (_mm_setr_ps (x[0], x[R], x[2 * R], x[3 * R])));
            for (int k = 1; k < count; ++k) { x = m + row[k]; y = _mm256_add_pd (y, _mm256_mul_pd (_mm256_set1_pd (change[k]), _mm256_cvtps_pd (_mm_setr_ps (x[0], x[R], x[2 * R], x[3 * R])))); }
            _mm256_store_pd (share + j, _mm256_mul_pd (y, over));
        }
       #endif
        for (; j < columns; ++j) { const float* const x = matrix + j * R; double y = change[0] * x[row[0]]; for (int k = 1; k < count; ++k) y += change[k] * x[row[k]]; share[j] = y * inverse; }
    }
    for (int j = 0; j < columns; ++j, matrix += rows)
    {
        if (share[j] == 0.0) continue;
        const Eight f = Eight::all ((float) share[j]);
        int r = 0;
        for (; r + 32 <= most; r += 32)
        {
            float* const y = matrix + r; const float* const x = column + r;
            const Eight a = plusProduct (Eight::load (y), Eight::load (x), f), b = plusProduct (Eight::load (y + 8), Eight::load (x + 8), f);
            const Eight c = plusProduct (Eight::load (y + 16), Eight::load (x + 16), f), e = plusProduct (Eight::load (y + 24), Eight::load (x + 24), f);
            a.store (y); b.store (y + 8); c.store (y + 16); e.store (y + 24);
        }
        for (; r < most; r += 8) plusProduct (Eight::load (matrix + r), Eight::load (column + r), f).store (matrix + r);
    }
    return std::abs (d);
}

// A current that so far answered to its controls (`row`, `count` of them) now does so by `change`
// more. Every column of a matrix that holds answers to surplus currents changes by a share of
// the column of this current. The result is the number everything was divided by: the smaller,
// the less is left of the digits.
template <typename Number>
inline double renew (Number* matrix, int rows, int columns, int current, const int* row, const double* change, int count) noexcept
{
    alignas (32) Number column[kMaxAllRows];
    const Number* const own = matrix + current * rows;
    std::copy_n (own, rows, column);
    double d = 1.0; for (int k = 0; k < count; ++k) d -= change[k] * own[row[k]];
    if (! (std::abs (d) > 1.0e-9)) d = 1.0e-9;                // two states of the circuit meet here
    const double inverse = 1.0 / d;
    for (int j = 0; j < columns; ++j, matrix += rows)
    {
        double y = change[0] * matrix[row[0]]; for (int k = 1; k < count; ++k) y += change[k] * matrix[row[k]];
        if (y != 0.0) addShare (matrix, column, y * inverse, rows);
    }
    return std::abs (d);
}
} // namespace mr::amp
