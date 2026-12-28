#pragma once
// Fourier transform of real signals that can be done in portions.
//
// N real values are taken as N/2 complex ones, transformed, and separated into the
// bins 0 .. N/2 afterwards. Stockham's form: every pass moves the data from one
// buffer to another and the result needs no reordering. Forward transforms use
// exp (-j w t). For the inverse the roles of the real and imaginary buffers are
// exchanged around the same passes.

#include <cmath>
#include <vector>

namespace mr::cab
{
template <typename T>
class RealFft
{
public:
    // Allocates. `length` is a power of two, at least 8.
    void prepare (int length)
    {
        n_ = length; half_ = length / 2;
        passes_ = 0;
        for (int left = half_; left > 1; left /= left >= 4 ? 4 : 2) ++passes_;
        turnRe_.resize ((size_t) half_ + 1); turnIm_.resize ((size_t) half_ + 1);
        rootRe_.resize ((size_t) half_);     rootIm_.resize ((size_t) half_);
        constexpr double tau = 6.283185307179586476925;
        for (int k = 0; k <= half_; ++k) { turnRe_[(size_t) k] = (T) std::cos (tau * k / n_);    turnIm_[(size_t) k] = (T) -std::sin (tau * k / n_); }
        for (int k = 0; k < half_; ++k)  { rootRe_[(size_t) k] = (T) std::cos (tau * k / half_); rootIm_[(size_t) k] = (T) -std::sin (tau * k / half_); }
    }

    int length() const noexcept { return n_; }
    int half() const noexcept   { return half_; }        // complex values in a buffer; bins 0 .. half()
    int passes() const noexcept { return passes_; }
    int items (int pass) const noexcept { return last (pass) ? half_ / 2 : half_ / 4; }

    // Items `from` to `to` of one pass. Buffers must not overlap.
    void run (int pass, int from, int to, const T* inRe, const T* inIm, T* outRe, T* outIm) const noexcept
    {
        const int stride = 1 << (2 * pass);
        if (last (pass))
        {
            const T* __restrict ar = inRe;          const T* __restrict ai = inIm;
            const T* __restrict br = inRe + stride; const T* __restrict bi = inIm + stride;
            T* __restrict xr = outRe;               T* __restrict xi = outIm;
            T* __restrict yr = outRe + stride;      T* __restrict yi = outIm + stride;
            for (int q = from; q < to; ++q)
            {
                xr[q] = ar[q] + br[q]; xi[q] = ai[q] + bi[q];
                yr[q] = ar[q] - br[q]; yi[q] = ai[q] - bi[q];
            }
            return;
        }
        for (int u = from; u < to;)
        {
            const int p = u / stride, q = u - p * stride, count = stride - q < to - u ? stride - q : to - u;
            butterflies (p, u, q + 4 * p * stride, stride, count, inRe, inIm, outRe, outIm);
            u += count;
        }
    }

    // Transformed pairs -> bins `from` to `to` of 0 .. half() inclusive.
    void split (int from, int to, const T* zr, const T* zi, T* re, T* im) const noexcept
    {
        for (int k = from; k < to; ++k)
        {
            const size_t a = (size_t) (k & (half_ - 1)), b = (size_t) ((half_ - k) & (half_ - 1));
            const T er = T (0.5) * (zr[a] + zr[b]), ei = T (0.5) * (zi[a] - zi[b]);
            const T dr = T (0.5) * (zi[a] + zi[b]), di = T (0.5) * (zr[b] - zr[a]);
            const T c = turnRe_[(size_t) k], s = turnIm_[(size_t) k];
            re[k] = er + dr * c - di * s;
            im[k] = ei + dr * s + di * c;
        }
    }

    // Bins 0 .. half() -> values `from` to `to` of 0 .. half() - 1, ready for run().
    // After the passes, sample 2 m stands in the imaginary buffer and sample 2 m + 1 in
    // the real one, both too large by the factor half().
    void merge (int from, int to, const T* re, const T* im, T* zr, T* zi) const noexcept
    {
        for (int k = from; k < to; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) (half_ - k);
            const T er = T (0.5) * (re[a] + re[b]), ei = T (0.5) * (im[a] - im[b]);
            const T dr = T (0.5) * (re[a] - re[b]), di = T (0.5) * (im[a] + im[b]);
            const T c = turnRe_[a], s = -turnIm_[a];
            const T odr = dr * c - di * s, odi = dr * s + di * c;
            zi[k] = er - odi;
            zr[k] = ei + odr;
        }
    }

    // merge() for a spectrum without an imaginary part.
    void mergeEven (int from, int to, const T* re, T* zr, T* zi) const noexcept
    {
        for (int k = from; k < to; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) (half_ - k);
            const T e = T (0.5) * (re[a] + re[b]), d = T (0.5) * (re[a] - re[b]);
            zi[k] = e + d * turnIm_[a];
            zr[k] = d * turnRe_[a];
        }
    }

    // Everything at once. x[length()] -> re, im [half() + 1]. a, b: scratch of half() each, twice.
    void forward (const T* x, T* re, T* im, T* const a[2], T* const b[2]) const noexcept
    {
        for (int m = 0; m < half_; ++m) { a[0][m] = x[2 * m]; a[1][m] = x[2 * m + 1]; }
        T* const* z = all (a, b);
        split (0, half_ + 1, z[0], z[1], re, im);
    }

    void inverse (const T* re, const T* im, T* x, T* const a[2], T* const b[2]) const noexcept
    {
        merge (0, half_, re, im, a[0], a[1]);
        T* const* z = all (a, b);
        const T scale = T (1) / (T) half_;
        for (int m = 0; m < half_; ++m) { x[2 * m] = z[1][m] * scale; x[2 * m + 1] = z[0][m] * scale; }
    }

private:
    bool last (int pass) const noexcept { return (half_ >> (2 * pass)) == 2; }

    T* const* all (T* const a[2], T* const b[2]) const noexcept
    {
        T* const* from = a; T* const* to = b;
        for (int p = 0; p < passes_; ++p)
        {
            run (p, 0, items (p), from[0], from[1], to[0], to[1]);
            T* const* t = from; from = to; to = t;
        }
        return from;
    }

    // Radix 4 on `count` neighbours that share one set of factors.
    void butterflies (int p, int at, int target, int stride, int count, const T* inRe, const T* inIm, T* outRe, T* outIm) const noexcept
    {
        const size_t t = (size_t) (p * stride);
        const T w1r = rootRe_[t], w1i = rootIm_[t], w2r = rootRe_[2 * t], w2i = rootIm_[2 * t], w3r = rootRe_[3 * t], w3i = rootIm_[3 * t];
        const int quarter = half_ / 4;
        const T* __restrict ar = inRe + at;               const T* __restrict ai = inIm + at;
        const T* __restrict br = inRe + at + quarter;     const T* __restrict bi = inIm + at + quarter;
        const T* __restrict cr = inRe + at + 2 * quarter; const T* __restrict ci = inIm + at + 2 * quarter;
        const T* __restrict dr = inRe + at + 3 * quarter; const T* __restrict di = inIm + at + 3 * quarter;
        T* __restrict y0r = outRe + target;               T* __restrict y0i = outIm + target;
        T* __restrict y1r = outRe + target + stride;      T* __restrict y1i = outIm + target + stride;
        T* __restrict y2r = outRe + target + 2 * stride;  T* __restrict y2i = outIm + target + 2 * stride;
        T* __restrict y3r = outRe + target + 3 * stride;  T* __restrict y3i = outIm + target + 3 * stride;
        for (int i = 0; i < count; ++i)
        {
            const T sr = ar[i] + cr[i], si = ai[i] + ci[i], tr = ar[i] - cr[i], ti = ai[i] - ci[i];
            const T ur = br[i] + dr[i], ui = bi[i] + di[i], vr = bi[i] - di[i], vi = dr[i] - br[i];
            const T fr = tr + vr, fi = ti + vi, gr = sr - ur, gi = si - ui, hr = tr - vr, hi = ti - vi;
            y0r[i] = sr + ur;             y0i[i] = si + ui;
            y1r[i] = fr * w1r - fi * w1i; y1i[i] = fr * w1i + fi * w1r;
            y2r[i] = gr * w2r - gi * w2i; y2i[i] = gr * w2i + gi * w2r;
            y3r[i] = hr * w3r - hi * w3i; y3i[i] = hr * w3i + hi * w3r;
        }
    }

    int n_ = 0, half_ = 0, passes_ = 0;
    std::vector<T> turnRe_, turnIm_; // exp (-j 2 pi k / N), for taking pairs apart
    std::vector<T> rootRe_, rootIm_; // exp (-j 2 pi k / half), for the passes
};
} // namespace mr::cab
