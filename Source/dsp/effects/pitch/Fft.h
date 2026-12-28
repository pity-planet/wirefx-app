#pragma once
// Fourier transform of real signals, power-of-two lengths.
//
// Radix-4 passes that sort themselves (Stockham), on separate arrays for real and
// imaginary parts. A real signal of N samples is packed into N / 2 complex values.
// Those are taken as eight interleaved sequences, so that every pass works on whole
// vectors; one transform of eight points across the sequences finishes the job.

#include "../../core/Dsp.h"
#include "Simd.h"

#include <utility>
#include <vector>

namespace mr::pitch
{
class RealFft
{
public:
    // Allocates. `size` is a power of two, 64 or more.
    void prepare (int size)
    {
        n_ = size; half_ = size / 2;
        for (auto* v : { &ar_, &ai_, &br_, &bi_ }) v->assign ((size_t) half_ + kLanes, 0.0f);
        twiddles_.clear();
        for (int n = half_ / kLanes; n >= 4; n /= 4)
            for (int p = 0; p < n / 4; ++p)
                for (int k = 1; k <= 3; ++k)
                {
                    const double a = -2.0 * dsp::kPi * p * k / n;
                    twiddles_.push_back ((float) std::cos (a)); twiddles_.push_back ((float) std::sin (a));
                }
        // Turns between the sequences: sequence q at place k by q k / half_ of a circle.
        crossC_.resize ((size_t) half_); crossS_.resize ((size_t) half_);
        for (int k = 0; k < half_ / kLanes; ++k)
            for (int q = 0; q < kLanes; ++q)
            {
                const double a = -2.0 * dsp::kPi * q * k / half_;
                crossC_[(size_t) (k * kLanes + q)] = (float) std::cos (a); crossS_[(size_t) (k * kLanes + q)] = (float) std::sin (a);
            }
        splitC_.resize ((size_t) half_ / 2 + 1); splitS_.resize ((size_t) half_ / 2 + 1);
        for (int k = 0; k <= half_ / 2; ++k)
        {
            const double a = -2.0 * dsp::kPi * k / n_;
            splitC_[(size_t) k] = (float) std::cos (a); splitS_[(size_t) k] = (float) std::sin (a);
        }
    }

    int size() const noexcept { return n_; }
    int bins() const noexcept { return half_ + 1; }

    // re and im receive size() / 2 + 1 values each.
    void forward (const float* x, float* re, float* im) noexcept
    {
        for (int i = 0; i < half_; ++i) { ar_[(size_t) i] = x[2 * i]; ai_[(size_t) i] = x[2 * i + 1]; }
        const auto [zr, zi] = transform();
        re[0] = zr[0] + zi[0];      im[0] = 0.0f;
        re[half_] = zr[0] - zi[0];  im[half_] = 0.0f;
        // Pairs of bins from both ends towards the middle.
        int k = 1;
        const Vec h (0.5f);
        for (; k + kLanes <= half_ / 2; k += kLanes)
        {
            const int m = half_ - k - kLanes + 1;
            const Vec a = Vec::load (zr + k), b = Vec::load (zi + k), p = reversed (Vec::load (zr + m)), q = reversed (Vec::load (zi + m));
            const Vec er = h * (a + p), ei = h * (b - q), dr = h * (b + q), di = h * (p - a);
            const Vec c = Vec::load (&splitC_[(size_t) k]), s = Vec::load (&splitS_[(size_t) k]);
            const Vec tr = mulSub (dr, c, di * s), ti = mulAdd (dr, s, di * c);
            (er + tr).store (re + k); (ei + ti).store (im + k);
            reversed (er - tr).store (re + m); reversed (ti - ei).store (im + m);
        }
        for (; k <= half_ / 2; ++k)
        {
            const int m = half_ - k;
            const float er = 0.5f * (zr[k] + zr[m]), ei = 0.5f * (zi[k] - zi[m]);
            const float dr = 0.5f * (zi[k] + zi[m]), di = 0.5f * (zr[m] - zr[k]);
            const float c = splitC_[(size_t) k], s = splitS_[(size_t) k];
            const float tr = dr * c - di * s, ti = dr * s + di * c;
            re[k] = er + tr; im[k] = ei + ti;
            re[m] = er - tr; im[m] = ti - ei;
        }
    }

    // The exact inverse of forward(), scaling included.
    void inverse (const float* re, const float* im, float* x) noexcept
    {
        const float g = 1.0f / (float) half_;
        // Real and imaginary part exchanged: the forward transform then runs backwards.
        ai_[0] = 0.5f * g * (re[0] + re[half_]);
        ar_[0] = 0.5f * g * (re[0] - re[half_]);
        int k = 1;
        const Vec hg (0.5f * g);
        for (; k + kLanes <= half_ / 2; k += kLanes)
        {
            const int m = half_ - k - kLanes + 1;
            const Vec a = Vec::load (re + k), b = Vec::load (im + k), p = reversed (Vec::load (re + m)), q = reversed (Vec::load (im + m));
            const Vec er = hg * (a + p), ei = hg * (b - q), tr = hg * (a - p), ti = hg * (b + q);
            const Vec c = Vec::load (&splitC_[(size_t) k]), s = Vec (0.0f) - Vec::load (&splitS_[(size_t) k]);
            const Vec dr = mulSub (tr, c, ti * s), di = mulAdd (tr, s, ti * c);
            (er - di).store (&ai_[(size_t) k]); (ei + dr).store (&ar_[(size_t) k]);
            reversed (er + di).store (&ai_[(size_t) m]); reversed (dr - ei).store (&ar_[(size_t) m]);
        }
        for (; k <= half_ / 2; ++k)
        {
            const int m = half_ - k;
            const float er = 0.5f * (re[k] + re[m]), ei = 0.5f * (im[k] - im[m]);
            const float tr = 0.5f * (re[k] - re[m]), ti = 0.5f * (im[k] + im[m]);
            const float c = splitC_[(size_t) k], s = -splitS_[(size_t) k];
            const float dr = tr * c - ti * s, di = tr * s + ti * c;
            ai_[(size_t) k] = g * (er - di); ar_[(size_t) k] = g * (ei + dr);
            ai_[(size_t) m] = g * (er + di); ar_[(size_t) m] = g * (dr - ei);
        }
        const auto [zr, zi] = transform();
        for (int i = 0; i < half_; ++i) { x[2 * i] = zi[i]; x[2 * i + 1] = zr[i]; }
    }

private:
    std::pair<const float*, const float*> transform() noexcept
    {
        const float* w = twiddles_.data();
        float *xr = ar_.data(), *xi = ai_.data(), *yr = br_.data(), *yi = bi_.data();
        int n = half_ / kLanes, stride = kLanes;
        for (; n >= 4; n /= 4, stride *= 4)
        {
            pass (n, stride, w, xr, xi, yr, yi);
            w += 6 * (n / 4);
            std::swap (xr, yr); std::swap (xi, yi);
        }
        if (n == 2)
        {
            for (int q = 0; q < stride; q += kLanes)
            {
                const Vec ar = Vec::load (xr + q), ai = Vec::load (xi + q), cr = Vec::load (xr + q + stride), ci = Vec::load (xi + q + stride);
                (ar + cr).store (yr + q); (ai + ci).store (yi + q); (ar - cr).store (yr + q + stride); (ai - ci).store (yi + q + stride);
            }
            std::swap (xr, yr); std::swap (xi, yi);
        }
        across (xr, xi, yr, yi);
        return { yr, yi };
    }

    // Eight-point transforms across the sequences, eight places at a time.
    void across (const float* xr, const float* xi, float* yr, float* yi) const noexcept
    {
        const int places = half_ / kLanes;
        const Vec h (0.70710678f);
        for (int k = 0; k < places; k += kLanes)
        {
            Vec r[8], i[8];
            const int here = std::min (kLanes, places - k);     // four places only for the shortest transform
            for (int p = 0; p < here; ++p)
            {
                const size_t at = (size_t) ((k + p) * kLanes);
                const Vec c = Vec::load (&crossC_[at]), s = Vec::load (&crossS_[at]), a = Vec::load (xr + at), b = Vec::load (xi + at);
                r[p] = a * c - b * s; i[p] = a * s + b * c;
            }
            transpose (r); transpose (i);
            // Even and odd halves of four points each.
            const Vec a0 = r[0] + r[4], b0 = i[0] + i[4], a1 = r[0] - r[4], b1 = i[0] - i[4];
            const Vec a2 = r[2] + r[6], b2 = i[2] + i[6], a3 = r[2] - r[6], b3 = i[2] - i[6];
            const Vec c0 = r[1] + r[5], d0 = i[1] + i[5], c1 = r[1] - r[5], d1 = i[1] - i[5];
            const Vec c2 = r[3] + r[7], d2 = i[3] + i[7], c3 = r[3] - r[7], d3 = i[3] - i[7];
            const Vec e0 = a0 + a2, f0 = b0 + b2, e2 = a0 - a2, f2 = b0 - b2, e1 = a1 + b3, f1 = b1 - a3, e3 = a1 - b3, f3 = b1 + a3;
            const Vec g0 = c0 + c2, h0 = d0 + d2, g2 = c0 - c2, h2 = d0 - d2, g1 = c1 + d3, h1 = d1 - c3, g3 = c1 - d3, h3 = d1 + c3;
            // The odd half turned by an eighth, a quarter and three eighths.
            const Vec u1 = h * (g1 + h1), v1 = h * (h1 - g1), u2 = h2, v2 = Vec (0.0f) - g2, u3 = h * (h3 - g3), v3 = Vec (0.0f) - h * (g3 + h3);
            const Vec outR[8] { e0 + g0, e1 + u1, e2 + u2, e3 + u3, e0 - g0, e1 - u1, e2 - u2, e3 - u3 };
            const Vec outI[8] { f0 + h0, f1 + v1, f2 + v2, f3 + v3, f0 - h0, f1 - v1, f2 - v2, f3 - v3 };
            for (int p = 0; p < 8; ++p)
            {
                if (here == kLanes) { outR[p].store (yr + k + p * places); outI[p].store (yi + k + p * places); continue; }
                float br[8], bi[8];
                outR[p].store (br); outI[p].store (bi);
                for (int m = 0; m < here; ++m) { yr[k + m + p * places] = br[m]; yi[k + m + p * places] = bi[m]; }
            }
        }
    }

    static void pass (int n, int s, const float* w, const float* xr, const float* xi, float* yr, float* yi) noexcept
    {
        const int quarter = n / 4;
        for (int p = 0; p < quarter; ++p, w += 6)
        {
            const float *ar = xr + s * p, *ai = xi + s * p, *br = ar + s * quarter, *bi = ai + s * quarter;
            const float *cr = br + s * quarter, *ci = bi + s * quarter, *dr = cr + s * quarter, *di = ci + s * quarter;
            float *o0r = yr + 4 * s * p, *o0i = yi + 4 * s * p, *o1r = o0r + s, *o1i = o0i + s, *o2r = o1r + s, *o2i = o1i + s, *o3r = o2r + s, *o3i = o2i + s;
            const Vec w1r (w[0]), w1i (w[1]), w2r (w[2]), w2i (w[3]), w3r (w[4]), w3i (w[5]);
            for (int q = 0; q < s; q += kLanes)
            {
                const Vec a0 = Vec::load (ar + q), a1 = Vec::load (ai + q), b0 = Vec::load (br + q), b1 = Vec::load (bi + q);
                const Vec c0 = Vec::load (cr + q), c1 = Vec::load (ci + q), d0 = Vec::load (dr + q), d1 = Vec::load (di + q);
                const Vec pr = a0 + c0, pi = a1 + c1, mr = a0 - c0, mi = a1 - c1;
                const Vec qr = b0 + d0, qi = b1 + d1, nr = b0 - d0, ni = b1 - d1;
                (pr + qr).store (o0r + q); (pi + qi).store (o0i + q);
                const Vec t1r = mr + ni, t1i = mi - nr, t2r = pr - qr, t2i = pi - qi, t3r = mr - ni, t3i = mi + nr;
                mulSub (t1r, w1r, t1i * w1i).store (o1r + q); mulAdd (t1r, w1i, t1i * w1r).store (o1i + q);
                mulSub (t2r, w2r, t2i * w2i).store (o2r + q); mulAdd (t2r, w2i, t2i * w2r).store (o2i + q);
                mulSub (t3r, w3r, t3i * w3i).store (o3r + q); mulAdd (t3r, w3i, t3i * w3r).store (o3i + q);
            }
        }
    }

    int n_ = 0, half_ = 0;
    std::vector<float> ar_, ai_, br_, bi_, twiddles_, crossC_, crossS_, splitC_, splitS_;
};
} // namespace mr::pitch
