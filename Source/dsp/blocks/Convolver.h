#pragma once
// Convolution with long impulse responses, without added delay and without bursts.
//
//   taps 0 .. 63       directly, sample by sample
//   taps 64 .. 511     partitions of 64, transformed as soon as 64 samples are in
//   taps 512 ..        partitions of 256, 2048 and 16384. Each of these stages starts
//                      at twice its own block length: one block to collect the input,
//                      one more in which the work is done in small equal portions.
//
// Everything runs on the caller's thread. Left and right share one complex transform.

#include "../core/Dsp.h"

#include <cstring>
#include <memory>
#include <vector>

namespace mr::file
{
#if defined (_MSC_VER) && ! defined (__clang__)
 #define MR_FILE_RESTRICT __restrict
#else
 #define MR_FILE_RESTRICT __restrict__
#endif

// Complex transform of a power of two, real and imaginary parts in separate arrays.
// Stockham's form: never in place, results in natural order. A stage can be done in
// several steps, which is how the convolver spreads the long ones over time.
class SplitFft
{
public:
    explicit SplitFft (int size) : n_ (size), quarter_ (size / 4)
    {
        for (int len = size; len > 1; len = len >= 4 ? len / 4 : 1) ++stages_;
        for (int k = 0; k < 3; ++k)
        {
            re_[k].resize ((size_t) quarter_); im_[k].resize ((size_t) quarter_);
            for (int p = 0; p < quarter_; ++p)
            {
                const double a = -2.0 * dsp::kPi * (k + 1) * p / size;
                re_[k][(size_t) p] = (float) std::cos (a); im_[k][(size_t) p] = (float) std::sin (a);
            }
        }
    }

    int size() const noexcept   { return n_; }
    int stages() const noexcept { return stages_; }
    int items() const noexcept  { return quarter_; } // work per stage

    // Input as four quarters, so that the first stage can read from a ring buffer.
    struct In { const float* re[4]; const float* im[4]; };
    In quarters (const float* re, const float* im) const noexcept
    {
        In in {};
        for (int k = 0; k < 4; ++k) { in.re[k] = re + k * quarter_; in.im[k] = im + k * quarter_; }
        return in;
    }

    void run (int stage, int from, int to, const In& in, float* outRe, float* outIm) const noexcept
    {
        const int stride = 1 << (2 * stage); // finished length so far
        if (n_ / stride == 2)      halves (from, to, in, outRe, outIm);
        else if (stage == 0)       first (from, to, in, outRe, outIm);
        else for (int u = from; u < to;)
        {
            const int p = u / stride, q = u - p * stride, count = std::min (stride - q, to - u);
            if (count == 4) block<4> (u, p, q, stride, 4, in, outRe, outIm);
            else            block<0> (u, p, q, stride, count, in, outRe, outIm);
            u += count;
        }
    }

    // All at once. `re` and `im` hold the input and get the result.
    void forward (std::vector<float>& re, std::vector<float>& im) const
    {
        std::vector<float> re2 (re.size()), im2 (im.size());
        for (int s = 0; s < stages_; ++s) { run (s, 0, quarter_, quarters (re.data(), im.data()), re2.data(), im2.data()); re.swap (re2); im.swap (im2); }
    }

private:
    // Radix 4 on `count` neighbouring items that share one set of twiddle factors.
    template <int Fixed>
    void block (int u, int p, int q, int stride, int count, const In& in, float* outRe, float* outIm) const noexcept
    {
        const int n = Fixed > 0 ? Fixed : count, base = q + 4 * p * stride;
        const size_t t = (size_t) (p * stride);
        const float w1r = re_[0][t], w1i = im_[0][t], w2r = re_[1][t], w2i = im_[1][t], w3r = re_[2][t], w3i = im_[2][t];
        const float* MR_FILE_RESTRICT ar = in.re[0] + u; const float* MR_FILE_RESTRICT ai = in.im[0] + u;
        const float* MR_FILE_RESTRICT br = in.re[1] + u; const float* MR_FILE_RESTRICT bi = in.im[1] + u;
        const float* MR_FILE_RESTRICT cr = in.re[2] + u; const float* MR_FILE_RESTRICT ci = in.im[2] + u;
        const float* MR_FILE_RESTRICT dr = in.re[3] + u; const float* MR_FILE_RESTRICT di = in.im[3] + u;
        float* MR_FILE_RESTRICT y0r = outRe + base;              float* MR_FILE_RESTRICT y0i = outIm + base;
        float* MR_FILE_RESTRICT y1r = outRe + base + stride;     float* MR_FILE_RESTRICT y1i = outIm + base + stride;
        float* MR_FILE_RESTRICT y2r = outRe + base + 2 * stride; float* MR_FILE_RESTRICT y2i = outIm + base + 2 * stride;
        float* MR_FILE_RESTRICT y3r = outRe + base + 3 * stride; float* MR_FILE_RESTRICT y3i = outIm + base + 3 * stride;
        for (int i = 0; i < n; ++i)
        {
            const float sr = ar[i] + cr[i], si = ai[i] + ci[i], tr = ar[i] - cr[i], ti = ai[i] - ci[i];
            const float ur = br[i] + dr[i], ui = bi[i] + di[i], vr = bi[i] - di[i], vi = dr[i] - br[i];
            const float x1r = tr + vr, x1i = ti + vi, x2r = sr - ur, x2i = si - ui, x3r = tr - vr, x3i = ti - vi;
            y0r[i] = sr + ur;                y0i[i] = si + ui;
            y1r[i] = x1r * w1r - x1i * w1i;  y1i[i] = x1r * w1i + x1i * w1r;
            y2r[i] = x2r * w2r - x2i * w2i;  y2i[i] = x2r * w2i + x2i * w2r;
            y3r[i] = x3r * w3r - x3i * w3i;  y3i[i] = x3r * w3i + x3i * w3r;
        }
    }

    // The first stage has different factors for each item and interleaves its results.
    void first (int from, int to, const In& in, float* outRe, float* outIm) const noexcept
    {
        constexpr int kRun = 64;
        float r[4][kRun], m[4][kRun];
        for (int u = from; u < to; u += kRun)
        {
            const int n = std::min (kRun, to - u);
            const float* MR_FILE_RESTRICT ar = in.re[0] + u; const float* MR_FILE_RESTRICT ai = in.im[0] + u;
            const float* MR_FILE_RESTRICT br = in.re[1] + u; const float* MR_FILE_RESTRICT bi = in.im[1] + u;
            const float* MR_FILE_RESTRICT cr = in.re[2] + u; const float* MR_FILE_RESTRICT ci = in.im[2] + u;
            const float* MR_FILE_RESTRICT dr = in.re[3] + u; const float* MR_FILE_RESTRICT di = in.im[3] + u;
            const float* MR_FILE_RESTRICT w1r = re_[0].data() + u; const float* MR_FILE_RESTRICT w1i = im_[0].data() + u;
            const float* MR_FILE_RESTRICT w2r = re_[1].data() + u; const float* MR_FILE_RESTRICT w2i = im_[1].data() + u;
            const float* MR_FILE_RESTRICT w3r = re_[2].data() + u; const float* MR_FILE_RESTRICT w3i = im_[2].data() + u;
            for (int i = 0; i < n; ++i)
            {
                const float sr = ar[i] + cr[i], si = ai[i] + ci[i], tr = ar[i] - cr[i], ti = ai[i] - ci[i];
                const float ur = br[i] + dr[i], ui = bi[i] + di[i], vr = bi[i] - di[i], vi = dr[i] - br[i];
                const float x1r = tr + vr, x1i = ti + vi, x2r = sr - ur, x2i = si - ui, x3r = tr - vr, x3i = ti - vi;
                r[0][i] = sr + ur;                      m[0][i] = si + ui;
                r[1][i] = x1r * w1r[i] - x1i * w1i[i];  m[1][i] = x1r * w1i[i] + x1i * w1r[i];
                r[2][i] = x2r * w2r[i] - x2i * w2i[i];  m[2][i] = x2r * w2i[i] + x2i * w2r[i];
                r[3][i] = x3r * w3r[i] - x3i * w3i[i];  m[3][i] = x3r * w3i[i] + x3i * w3r[i];
            }
            float* yr = outRe + 4 * u; float* yi = outIm + 4 * u;
            for (int i = 0; i < n; ++i)
                for (int k = 0; k < 4; ++k) { yr[4 * i + k] = r[k][i]; yi[4 * i + k] = m[k][i]; }
        }
    }

    // Last stage when the size is not a power of four.
    void halves (int from, int to, const In& in, float* outRe, float* outIm) const noexcept
    {
        for (int part = 0; part < 2; ++part) // real, then imaginary
        {
            const float* const* x = part == 0 ? in.re : in.im; float* out = part == 0 ? outRe : outIm;
            const float* MR_FILE_RESTRICT a = x[0]; const float* MR_FILE_RESTRICT b = x[1];
            const float* MR_FILE_RESTRICT c = x[2]; const float* MR_FILE_RESTRICT d = x[3];
            float* MR_FILE_RESTRICT y0 = out;                float* MR_FILE_RESTRICT y1 = out + quarter_;
            float* MR_FILE_RESTRICT y2 = out + 2 * quarter_; float* MR_FILE_RESTRICT y3 = out + 3 * quarter_;
            for (int i = from; i < to; ++i) { y0[i] = a[i] + c[i]; y1[i] = b[i] + d[i]; y2[i] = a[i] - c[i]; y3[i] = b[i] - d[i]; }
        }
    }

    int n_, quarter_, stages_ = 0;
    std::vector<float> re_[3], im_[3];
};

struct Response
{
    std::vector<float> left, right;   // right is empty for a mono response
    bool stereo() const noexcept { return ! right.empty(); }
    const std::vector<float>& side (int s) const noexcept { return s == 1 && stereo() ? right : left; }
};

// Stereo in; one stereo output for each response.
class Convolver
{
public:
    static constexpr int kQuantum = 64;

    // Allocates. Off the audio thread.
    void prepare (const std::vector<Response>& responses)
    {
        voices_.clear(); stages_.clear();
        size_t longest = 0;
        for (const auto& r : responses)
        {
            auto& v = voices_.emplace_back();
            v.stereo = r.stereo();
            for (int s = 0; s < 2; ++s)
            {
                const auto& h = r.side (s);
                longest = std::max (longest, h.size());
                std::copy_n (h.begin(), std::min (h.size(), (size_t) kQuantum), v.head[s]);
            }
        }

        static constexpr struct { int block, from, to; } kPlan[] = { { 64, 64, 512 }, { 256, 512, 4096 }, { 2048, 4096, 32768 }, { 16384, 32768, 1 << 30 } };
        for (const auto& p : kPlan)
            if (longest > (size_t) p.from)
                stages_.push_back (std::make_unique<Stage> (p.block, p.from, std::min (longest, (size_t) p.to), responses));

        const size_t ring = stages_.empty() ? (size_t) kQuantum * 4 : (size_t) stages_.back()->block * 4;
        for (auto& r : ring_) r.assign (ring, 0.0f);
        reset();
    }

    // Cheap even for long responses: old spectra are only marked as silent.
    void reset() noexcept
    {
        for (auto& r : ring_) std::fill (r.begin(), r.end(), 0.0f);
        for (auto& v : voices_) for (auto& t : v.tail) std::fill (std::begin (t), std::end (t), 0.0f);
        for (auto& r : recent_) std::fill (std::begin (r), std::end (r), 0.0f);
        for (auto& s : stages_) s->reset();
        pos_ = 0; now_ = 0; ticks_ = 0; flags_ = lastFlags_ = 0;
    }

    int numResponses() const noexcept { return (int) voices_.size(); }

    // outL[k], outR[k]: what response k makes of the input. No overlap with the input.
    void process (const float* inL, const float* inR, float* const* outL, float* const* outR, int n) noexcept
    {
        for (int done = 0; done < n;)
        {
            const int m = std::min (n - done, kQuantum - pos_);
            const float* l = inL + done; const float* r = inR + done;
            std::copy_n (l, m, recent_[0] + kQuantum + pos_); std::copy_n (r, m, recent_[1] + kQuantum + pos_);
            const size_t at = (size_t) (now_ + pos_) & (ring_[0].size() - 1);
            std::copy_n (l, m, ring_[0].data() + at); std::copy_n (r, m, ring_[1].data() + at);
            for (int i = 0; i < m; ++i) flags_ |= (l[i] != 0.0f || r[i] != 0.0f ? kSound : 0) | (l[i] != r[i] ? kWide : 0);

            const bool same = ((flags_ | lastFlags_) & kWide) == 0;
            for (size_t k = 0; k < voices_.size(); ++k)
            {
                const auto& v = voices_[k];
                float* out[2] { outL[k] + done, outR[k] + done };
                for (int s = 0; s < 2; ++s)
                {
                    if (s == 1 && same && ! v.stereo) std::copy_n (direct_, m, out[1]);
                    else { head (v.head[s], recent_[s] + kQuantum + pos_, direct_, m); std::copy_n (direct_, m, out[s]); }
                    for (int i = 0; i < m; ++i) out[s][i] += v.tail[s][pos_ + i];
                }
            }

            pos_ += m; done += m;
            if (pos_ == kQuantum) tick();
        }
    }

private:
    enum : int { kSound = 1, kWide = 2 }; // of a stretch of input: not silent; left and right differ

    struct Voice { bool stereo = false; float head[2][kQuantum] {}; float tail[2][kQuantum] {}; };

    // One partition size.
    struct Stage
    {
        enum class Kind { transform, split, multiply, merge, copy };
        struct Step { Kind kind; int voice, index, items; float cost; };

        Stage (int blockSize, size_t from, size_t to, const std::vector<Response>& responses)
            : block (blockSize), ticks (blockSize / kQuantum), size (2 * blockSize), bins (blockSize + 1),
              stride ((blockSize + 16) & ~15), parts ((int) ((to - from + (size_t) blockSize - 1) / (size_t) blockSize)), fft (2 * blockSize)
        {
            std::vector<float> re, im;
            for (const auto& r : responses)
            {
                wide.push_back (r.stereo());
                for (int s = 0; s < (r.stereo() ? 2 : 1); ++s)
                {
                    auto& k = kernels.emplace_back ((size_t) (parts * 2 * stride), 0.0f);
                    const auto& h = r.side (s);
                    for (int p = 0; p < parts; ++p)
                    {
                        re.assign ((size_t) size, 0.0f); im.assign ((size_t) size, 0.0f);
                        const size_t start = from + (size_t) p * (size_t) block, end = std::min (h.size(), start + (size_t) block);
                        for (size_t i = start; i < end; ++i) re[i - start] = h[i] / (float) size; // the inverse transform does not scale
                        fft.forward (re, im);
                        std::copy_n (re.data(), bins, k.data() + (2 * p) * stride);
                        std::copy_n (im.data(), bins, k.data() + (2 * p + 1) * stride);
                    }
                }
                if (! r.stereo()) kernels.emplace_back(); // stands for the left one
            }

            spectra.assign ((size_t) (parts * 4 * stride), 0.0f);
            flags.assign ((size_t) parts, 0);
            for (auto& w : work) w.assign ((size_t) (2 * size), 0.0f);
            sum.assign ((size_t) (4 * stride), 0.0f);
            for (auto& o : out) o.assign (responses.size() * 2 * (size_t) block, 0.0f);

            for (int s = 0; s < fft.stages(); ++s) steps.push_back ({ Kind::transform, -1, s, fft.items(), 9.0f });
            steps.push_back ({ Kind::split, -1, 0, bins, 6.0f });
            const int runs = (bins + kRun - 1) / kRun;
            for (int v = 0; v < (int) responses.size(); ++v)
            {
                for (int s = 0; s < 2; ++s) steps.push_back ({ Kind::multiply, v, s, runs * parts, 1.6f * kRun });
                steps.push_back ({ Kind::merge, v, 0, bins, 6.0f });
                for (int s = 0; s < fft.stages(); ++s) steps.push_back ({ Kind::transform, v, s, fft.items(), 9.0f });
                steps.push_back ({ Kind::copy, v, 0, block, 1.0f });
            }
            reset();
        }

        void reset() noexcept
        {
            std::fill (flags.begin(), flags.end(), 0);
            step = steps.size(); item = 0; left = 0.0f; newest = 0;
            blockFlags = lastBlockFlags = 0; valid[0] = valid[1] = false; jobFlags = 0;
        }

        // Skips what the current input makes unnecessary.
        bool needed (const Step& s) const noexcept
        {
            if (s.voice < 0) return (flags[(size_t) newest] & kSound) != 0;
            if ((jobFlags & kSound) == 0) return false;
            return s.kind != Kind::multiply || s.index == 0 || wide[(size_t) s.voice] || (jobFlags & kWide) != 0;
        }

        void begin (const std::vector<float>* ring, int64_t now) noexcept
        {
            std::swap (playing, filling);
            newest = newest == 0 ? parts - 1 : newest - 1; // partition p meets slot newest + p
            flags[(size_t) newest] = blockFlags | lastBlockFlags;
            lastBlockFlags = blockFlags; blockFlags = 0;
            jobFlags = 0;
            for (int f : flags) jobFlags |= f;
            valid[filling] = (jobFlags & kSound) != 0;
            const size_t mask = ring[0].size() - 1;
            for (int k = 0; k < 4; ++k)
            {
                const size_t at = (size_t) (now - size + k * (size / 4)) & mask;
                source.re[k] = ring[0].data() + at; source.im[k] = ring[1].data() + at;
            }
            step = 0; item = 0; left = 0.0f;
            for (const auto& s : steps) if (needed (s)) left += s.cost * (float) s.items;
        }

        void advance (int portions) noexcept // does 1 / portions of what is left
        {
            float budget = portions <= 1 ? 1.0e30f : left / (float) portions;
            while (step < steps.size() && budget > 0.0f)
            {
                const Step& s = steps[step];
                if (! needed (s)) { ++step; continue; }
                const int rest = s.items - item;
                int count = rest;
                if ((float) rest * s.cost > budget) count = std::min (rest, ((int) (budget / s.cost) + 16) & ~15);
                if (s.kind == Kind::multiply && count < rest) count = std::min (rest, (int) (budget / s.cost) + 1);
                perform (s, item, item + count);
                budget -= (float) count * s.cost; left -= (float) count * s.cost;
                item += count;
                if (item == s.items) { item = 0; ++step; }
            }
        }

        void perform (const Step& s, int from, int to) noexcept
        {
            float* buffer[2][2] { { work[0].data(), work[0].data() + size }, { work[1].data(), work[1].data() + size } };
            switch (s.kind)
            {
                case Kind::transform:
                {
                    // Forward: ring -> 0 -> 1 -> 0 ... Inverse: merge writes 0, then 0 -> 1 -> 0 ...
                    const int target = s.voice < 0 ? (s.index & 1) : ((s.index + 1) & 1);
                    const auto in = s.voice < 0 && s.index == 0 ? source : fft.quarters (buffer[1 - target][0], buffer[1 - target][1]);
                    fft.run (s.index, from, to, in, buffer[target][0], buffer[target][1]);
                    break;
                }
                case Kind::split:
                {
                    // z = left + i right. Each one's spectrum follows from the symmetry of real signals.
                    const float* zr = buffer[(fft.stages() - 1) & 1][0]; const float* zi = buffer[(fft.stages() - 1) & 1][1];
                    float* x = spectra.data() + newest * 4 * stride;
                    for (int k = from; k < to; ++k)
                    {
                        const int j = (size - k) & (size - 1);
                        x[k]              = 0.5f * (zr[k] + zr[j]); x[stride + k]     = 0.5f * (zi[k] - zi[j]);
                        x[2 * stride + k] = 0.5f * (zi[k] + zi[j]); x[3 * stride + k] = 0.5f * (zr[j] - zr[k]);
                    }
                    break;
                }
                case Kind::multiply:
                {
                    const auto& own = kernels[(size_t) (2 * s.voice + s.index)];
                    const float* h = own.empty() ? kernels[(size_t) (2 * s.voice)].data() : own.data();
                    float* y = sum.data() + 2 * s.index * stride;
                    for (int i = from; i < to; ++i)
                    {
                        const int bin = i / parts * kRun, p = i % parts, n = std::min (kRun, bins - bin);
                        if (p == 0) { std::fill_n (y + bin, n, 0.0f); std::fill_n (y + stride + bin, n, 0.0f); }
                        const int slot = newest + p < parts ? newest + p : newest + p - parts, f = flags[(size_t) slot];
                        if ((f & kSound) == 0) continue;
                        const float* x = spectra.data() + (slot * 4 + (s.index == 1 && (f & kWide) != 0 ? 2 : 0)) * stride;
                        accumulate (x + bin, x + stride + bin, h + 2 * p * stride + bin, h + (2 * p + 1) * stride + bin, y + bin, y + stride + bin, n);
                    }
                    break;
                }
                case Kind::merge:
                {
                    // Swapping real and imaginary parts before and after turns the forward transform into the inverse.
                    const float* a = sum.data(); const float* b = a + stride; const float* c = a + 2 * stride; const float* d = a + 3 * stride;
                    const bool one = mono (s.voice);
                    float* re = buffer[0][1]; float* im = buffer[0][0];
                    for (int k = from; k < to; ++k)
                    {
                        const int j = (size - k) & (size - 1);
                        const float cr = one ? 0.0f : c[k], ci = one ? 0.0f : d[k];
                        re[j] = a[k] + ci; im[j] = cr - b[k];
                        re[k] = a[k] - ci; im[k] = cr + b[k];
                    }
                    break;
                }
                case Kind::copy:
                {
                    // The first half of the result is wrapped around and thrown away.
                    const float* const* z = buffer[fft.stages() & 1];
                    float* o = out[filling].data() + s.voice * 2 * block;
                    std::copy (z[1] + block + from, z[1] + block + to, o + from);
                    std::copy ((mono (s.voice) ? z[1] : z[0]) + block + from, (mono (s.voice) ? z[1] : z[0]) + block + to, o + block + from);
                    break;
                }
            }
        }

        bool mono (int voice) const noexcept { return ! wide[(size_t) voice] && (jobFlags & kWide) == 0; }

        static void accumulate (const float* MR_FILE_RESTRICT xr, const float* MR_FILE_RESTRICT xi, const float* MR_FILE_RESTRICT hr, const float* MR_FILE_RESTRICT hi,
                                float* MR_FILE_RESTRICT yr, float* MR_FILE_RESTRICT yi, int n) noexcept
        {
            for (int i = 0; i < n; ++i) { yr[i] += xr[i] * hr[i] - xi[i] * hi[i]; yi[i] += xr[i] * hi[i] + xi[i] * hr[i]; }
        }

        static constexpr int kRun = 256; // bins handled together, so that they stay in the first cache

        const int block, ticks, size, bins, stride, parts;
        SplitFft fft;
        std::vector<bool> wide;                 // per response
        std::vector<std::vector<float>> kernels; // left, right of each response; re and im per partition
        std::vector<float> spectra;             // per slot: left re, im, right re, im
        std::vector<int> flags;                 // per slot
        std::vector<float> work[2], sum;
        std::vector<float> out[2];
        bool valid[2] { false, false };
        int playing = 0, filling = 1, newest = 0;
        int blockFlags = 0, lastBlockFlags = 0, jobFlags = 0;
        std::vector<Step> steps;
        size_t step = 0;
        int item = 0;
        float left = 0.0f;
        SplitFft::In source {};
    };

    // y[i] = sum of h[t] x[i - t] over the first 64 taps; x has that much history.
    static void head (const float* MR_FILE_RESTRICT h, const float* MR_FILE_RESTRICT x, float* MR_FILE_RESTRICT y, int n) noexcept
    {
        std::fill_n (y, n, 0.0f);
        for (int t = 0; t < kQuantum; t += 4)
        {
            const float h0 = h[t], h1 = h[t + 1], h2 = h[t + 2], h3 = h[t + 3];
            const float* MR_FILE_RESTRICT d = x - t - 3;
            for (int i = 0; i < n; ++i) y[i] += h0 * d[i + 3] + h1 * d[i + 2] + h2 * d[i + 1] + h3 * d[i];
        }
    }

    // 64 samples are complete.
    void tick() noexcept
    {
        pos_ = 0; now_ += kQuantum; ++ticks_;
        for (auto& r : recent_) std::copy_n (r + kQuantum, kQuantum, r);
        for (auto& v : voices_) for (auto& t : v.tail) std::fill (std::begin (t), std::end (t), 0.0f);

        for (auto& p : stages_)
        {
            Stage& s = *p;
            s.blockFlags |= flags_;
            const int phase = (int) (ticks_ % s.ticks);
            if (phase == 0) s.begin (ring_, now_);
            s.advance (s.ticks - phase);
            // The smallest stage is done at once and heard at once, the others one block later.
            const int ready = s.ticks == 1 ? s.filling : s.playing;
            if (s.valid[ready])
                for (size_t k = 0; k < voices_.size(); ++k)
                    for (int side = 0; side < 2; ++side)
                    {
                        const float* from = s.out[ready].data() + (k * 2 + (size_t) side) * (size_t) s.block + phase * kQuantum;
                        float* to = voices_[k].tail[side];
                        for (int i = 0; i < kQuantum; ++i) to[i] += from[i];
                    }
        }
        lastFlags_ = flags_; flags_ = 0;
    }

    std::vector<Voice> voices_;
    std::vector<std::unique_ptr<Stage>> stages_;
    std::vector<float> ring_[2];
    float recent_[2][2 * kQuantum] {}, direct_[kQuantum] {};
    int pos_ = 0, flags_ = 0, lastFlags_ = 0;
    int64_t now_ = 0, ticks_ = 0;
};
} // namespace mr::file
