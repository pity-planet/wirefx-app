#pragma once
// Fourier transform for the blocks of this family; the core has none.
//
// Power-of-two lengths from 4 on, real and imaginary parts in arrays of their own so that a
// compiler can vectorise the loops. Two radix-2 stages are merged into one pass.
// For the inverse, call forward() with the two arrays exchanged and divide by N.

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace mr::utility
{
class Fft
{
public:
    // Allocates.
    void prepare (int size)
    {
        n_ = (size_t) size;
        bits_ = 0;
        while (((size_t) 1 << bits_) < n_) ++bits_;
        swap_.clear();
        for (size_t i = 0; i < n_; ++i)
        {
            size_t j = 0;
            for (int b = 0; b < bits_; ++b) if (i & ((size_t) 1 << b)) j |= (size_t) 1 << (bits_ - 1 - b);
            if (i < j) swap_.push_back ({ (unsigned) i, (unsigned) j });
        }
        // Every pass gets its factors in one piece, in the order it reads them.
        c1_.clear(); s1_.clear(); c2_.clear(); s2_.clear();
        size_t h = 4;
        for (; 4 * h <= n_; h *= 4)
            for (size_t k = 0; k < h; ++k)
            {
                const double a = -2.0 * 3.14159265358979323846 * (double) k / (double) (4 * h);
                c1_.push_back ((float) std::cos (a));       s1_.push_back ((float) std::sin (a));
                c2_.push_back ((float) std::cos (2.0 * a)); s2_.push_back ((float) std::sin (2.0 * a));
            }
        if (h < n_)
            for (size_t k = 0; k < h; ++k)
            {
                const double a = -3.14159265358979323846 * (double) k / (double) h;
                c1_.push_back ((float) std::cos (a)); s1_.push_back ((float) std::sin (a));
            }
    }

    int size() const noexcept { return (int) n_; }

    void forward (float* re, float* im) const noexcept
    {
        for (const auto& [i, j] : swap_) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        // The first two stages turn nothing: no factors needed.
        for (size_t i = 0; i < n_; i += 4)
        {
            float* const r = re + i; float* const m = im + i;
            const float ar = r[0] + r[1], ai = m[0] + m[1], er = r[0] - r[1], ei = m[0] - m[1];
            const float gr = r[2] + r[3], gi = m[2] + m[3], fr = r[2] - r[3], fi = m[2] - m[3];
            r[0] = ar + gr; m[0] = ai + gi;
            r[1] = er + fi; m[1] = ei - fr;
            r[2] = ar - gr; m[2] = ai - gi;
            r[3] = er - fi; m[3] = ei + fr;
        }
        size_t at = 0, h = 4;
        for (; 4 * h <= n_; at += h, h *= 4)
            for (size_t i = 0; i < n_; i += 4 * h) pass (h, re + i, im + i, &c1_[at], &s1_[at], &c2_[at], &s2_[at]);
        if (h < n_) last (h, re, im, &c1_[at], &s1_[at]); // an odd number of stages ends with a single one
    }

private:
    // Stages of length 2h and 4h on one group of 4h values.
    static void pass (size_t h, float* re, float* im, const float* __restrict c1, const float* __restrict s1, const float* __restrict c2, const float* __restrict s2) noexcept
    {
        float* __restrict r0 = re;         float* __restrict i0 = im;
        float* __restrict r1 = re + h;     float* __restrict i1 = im + h;
        float* __restrict r2 = re + 2 * h; float* __restrict i2 = im + 2 * h;
        float* __restrict r3 = re + 3 * h; float* __restrict i3 = im + 3 * h;
        for (size_t k = 0; k < h; ++k)
        {
            const float br = r1[k] * c2[k] - i1[k] * s2[k], bi = r1[k] * s2[k] + i1[k] * c2[k];
            const float dr = r3[k] * c2[k] - i3[k] * s2[k], di = r3[k] * s2[k] + i3[k] * c2[k];
            const float ar = r0[k] + br, ai = i0[k] + bi, er = r0[k] - br, ei = i0[k] - bi;
            const float gr = r2[k] + dr, gi = i2[k] + di, fr = r2[k] - dr, fi = i2[k] - di;
            const float cr = gr * c1[k] - gi * s1[k], ci = gr * s1[k] + gi * c1[k];
            const float ur = fr * s1[k] + fi * c1[k], ui = fi * s1[k] - fr * c1[k]; // times -j on top
            r0[k] = ar + cr; i0[k] = ai + ci;
            r1[k] = er + ur; i1[k] = ei + ui;
            r2[k] = ar - cr; i2[k] = ai - ci;
            r3[k] = er - ur; i3[k] = ei - ui;
        }
    }

    static void last (size_t h, float* re, float* im, const float* __restrict c, const float* __restrict s) noexcept
    {
        float* __restrict r0 = re;     float* __restrict i0 = im;
        float* __restrict r1 = re + h; float* __restrict i1 = im + h;
        for (size_t k = 0; k < h; ++k)
        {
            const float r = r1[k] * c[k] - i1[k] * s[k], i = r1[k] * s[k] + i1[k] * c[k];
            r1[k] = r0[k] - r; i1[k] = i0[k] - i;
            r0[k] += r;        i0[k] += i;
        }
    }

    size_t n_ = 0;
    int bits_ = 0;
    std::vector<std::pair<unsigned, unsigned>> swap_;
    std::vector<float> c1_, s1_, c2_, s2_;
};
} // namespace mr::utility
