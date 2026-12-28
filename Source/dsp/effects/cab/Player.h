#pragma once
// Convolution without added delay that can change its response while it plays.
//
// The first partition of a response is applied sample by sample, all others through
// transforms of two partitions. There is one history of the input for all responses,
// so a new response sounds from its first sample as if it had always been there, and
// the change is a cross-fade between two complete signals. There are three slots:
// one plays, one fades in, one is being filled by the Builder.
//
// The right channel is only calculated while left and right differ, or while the
// response itself has two sides.

#include "Fourier.h"

#include <algorithm>
#include <array>

namespace mr::cab
{
struct Kernel
{
    bool wide = false;                      // a response of its own for the right side
    std::vector<float> head[2];             // first partition
    std::vector<float> re[2], im[2];        // spectra of the others, one after another
    std::vector<float> tail[2];             // what they add to the partition being played

    static int stride (int block) noexcept { return (block + 8) & ~7; } // bins 0 .. block, rounded up for vectors
    void allocate (int block, int partitions)
    {
        wide = false;
        for (int s = 0; s < 2; ++s)
        {
            head[s].assign ((size_t) block, 0.0f); tail[s].assign ((size_t) block, 0.0f);
            re[s].assign ((size_t) (stride (block) * (partitions - 1)), 0.0f); im[s] = re[s];
        }
    }
};

// Turns samples into a Kernel, one partition at a time. It has buffers of its own, so
// it need not be on the thread that plays.
class KernelWriter
{
public:
    // Allocates.
    void prepare (int block)
    {
        block_ = block; fft_.prepare (2 * block);
        padded_.assign ((size_t) (2 * block), 0.0f);
        for (auto& w : work_) w.assign ((size_t) block, 0.0f);
    }
    // `samples`: the block() samples from partition * block() on.
    void write (Kernel& k, int side, int partition, const float* samples) noexcept
    {
        if (partition == 0) { std::copy_n (samples, block_, k.head[side].data()); return; }
        std::copy_n (samples, block_, padded_.data());
        const size_t at = (size_t) ((partition - 1) * Kernel::stride (block_));
        float* a[2] { work_[0].data(), work_[1].data() }; float* b[2] { work_[2].data(), work_[3].data() };
        fft_.forward (padded_.data(), k.re[side].data() + at, k.im[side].data() + at, a, b);
    }
private:
    int block_ = 64;
    RealFft<float> fft_;
    std::vector<float> padded_, work_[4];
};

class Player
{
public:
    // Allocates. `block`: samples in a partition, a power of two. `length`: a multiple of it.
    void prepare (int block, int length, int fadeSamples)
    {
        block_ = block; parts_ = length / block; stride_ = Kernel::stride (block);
        fft_.prepare (2 * block);
        const size_t b = (size_t) block, bank = (size_t) (stride_ * (parts_ - 1));
        for (auto& k : kernels_) k.allocate (block, parts_);
        for (int s = 0; s < 2; ++s)
        {
            input_[s].assign (2 * b, 0.0f);
            pastRe_[s].assign (bank, 0.0f); pastIm_[s].assign (bank, 0.0f);
            work_[s].assign (b, 0.0f); other_[s].assign (b, 0.0f);
        }
        slots_.assign ((size_t) (parts_ - 1), 0);
        sumRe_.assign ((size_t) stride_, 0.0f); sumIm_.assign ((size_t) stride_, 0.0f);
        samples_.assign (2 * b, 0.0f);
        fade_.resize ((size_t) ((fadeSamples + block - 1) / block * block)); // ends with a partition
        for (size_t i = 0; i < fade_.size(); ++i) fade_[i] = (float) (0.5 - 0.5 * std::cos (3.14159265358979323846 * ((double) i + 1.0) / (double) fade_.size()));
        current_ = 0; next_ = reserved_ = -1; fadeAt_ = 0;
        clear();
    }

    // Forgets the input. The responses stay.
    void clear() noexcept
    {
        for (int s = 0; s < 2; ++s) std::fill (input_[s].begin(), input_[s].end(), 0.0f);
        for (auto& k : kernels_) for (auto& t : k.tail) std::fill (t.begin(), t.end(), 0.0f);
        std::fill (slots_.begin(), slots_.end(), 0);
        newest_ = 0; at_ = 0; flags_ = before_ = 0; quiet_ = parts_ + 1; wideTail_ = false;
    }

    int block() const noexcept      { return block_; }
    int partitions() const noexcept { return parts_; }

    bool fading() const noexcept    { return next_ >= 0; }
    // The slot for the next response. It stays reserved until jump() or crossOver(), also
    // when a fade ends meanwhile and another slot becomes free.
    Kernel& reserve() noexcept
    {
        if (reserved_ < 0) { reserved_ = 0; while (reserved_ == current_ || reserved_ == next_) ++reserved_; }
        return kernels_[(size_t) reserved_];
    }
    // The reserved slot becomes the one that plays, at once or in a cross-fade. A
    // cross-fade starts between two partitions: call it before tails().
    void jump() noexcept            { current_ = reserved_; next_ = reserved_ = -1; }
    void crossOver() noexcept       { next_ = reserved_; reserved_ = -1; fadeAt_ = 0; }

    // At most this many samples in the next call of process().
    int room() const noexcept       { return block_ - at_; }

    // True when a partition is complete. Then call transform() and tails().
    bool process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        std::copy_n (inL, n, input_[0].data() + block_ + at_);
        std::copy_n (inR, n, input_[1].data() + block_ + at_);
        for (int i = 0; i < n; ++i) flags_ |= (inL[i] != 0.0f || inR[i] != 0.0f ? kSoundIn : 0) | (inL[i] != inR[i] ? kWideIn : 0);

        if (quiet_ > parts_ && (flags_ & kSoundIn) == 0) { std::fill_n (outL, n, 0.0f); std::fill_n (outR, n, 0.0f); }
        else
        {
            render (kernels_[(size_t) current_], outL, outR, n);
            if (next_ >= 0)
            {
                float* l = other_[0].data(); float* r = other_[1].data();
                render (kernels_[(size_t) next_], l, r, n);
                const float* g = fade_.data() + fadeAt_;
                for (int i = 0; i < n; ++i) { outL[i] += g[i] * (l[i] - outL[i]); outR[i] += g[i] * (r[i] - outR[i]); }
            }
        }
        if (next_ >= 0 && (fadeAt_ += n) >= (int) fade_.size()) { current_ = next_; next_ = -1; }
        at_ += n;
        return at_ == block_;
    }

    // Takes the finished partition into the history.
    void transform() noexcept
    {
        newest_ = newest_ == 0 ? parts_ - 2 : newest_ - 1;
        const int window = flags_ | before_;
        slots_[(size_t) newest_] = window;
        float* a[2] { work_[0].data(), work_[1].data() }; float* b[2] { other_[0].data(), other_[1].data() };
        if ((window & kSoundIn) != 0)
            for (int s = 0; s < ((window & kWideIn) != 0 ? 2 : 1); ++s)
                fft_.forward (input_[s].data(), pastRe_[s].data() + newest_ * stride_, pastIm_[s].data() + newest_ * stride_, a, b);
        for (auto& x : input_) std::copy_n (x.data() + block_, block_, x.data());
        quiet_ = (flags_ & kSoundIn) != 0 ? 0 : std::min (quiet_ + 1, parts_ + 1);
        before_ = flags_; flags_ = 0; at_ = 0;
    }

    // What the later partitions of the active responses add to the next partition.
    void tails() noexcept
    {
        tail (kernels_[(size_t) current_]);
        if (next_ >= 0) tail (kernels_[(size_t) next_]);
    }

private:
    enum : int { kSoundIn = 1, kWideIn = 2 }; // of a partition of input: not silent; left and right differ

    void render (const Kernel& k, float* outL, float* outR, int n) const noexcept
    {
        side (k.head[0].data(), input_[0].data() + block_ + at_, k.tail[0].data() + at_, outL, n);
        if (! k.wide && ((flags_ | before_) & kWideIn) == 0 && ! wideTail_) std::copy_n (outL, n, outR);
        else side (k.head[k.wide ? 1 : 0].data(), input_[1].data() + block_ + at_, k.tail[1].data() + at_, outR, n);
    }

    // y[i] = tail[i] + sum of h[t] x[i - t] over the first partition.
    void side (const float* h, const float* __restrict x, const float* __restrict tail, float* __restrict y, int n) const noexcept
    {
        std::copy_n (tail, n, y);
        for (int t = 0; t < block_; t += 4)
        {
            const float h0 = h[t], h1 = h[t + 1], h2 = h[t + 2], h3 = h[t + 3];
            const float* __restrict past = x - t - 3;
            for (int i = 0; i < n; ++i) y[i] += h0 * past[i + 3] + h1 * past[i + 2] + h2 * past[i + 1] + h3 * past[i];
        }
    }

    void tail (Kernel& k) noexcept
    {
        int all = 0;
        for (int f : slots_) all |= f;
        wideTail_ = (all & kWideIn) != 0;
        if ((all & kSoundIn) == 0) { for (auto& t : k.tail) std::fill (t.begin(), t.end(), 0.0f); return; }
        half (k, 0);
        if (k.wide || wideTail_) half (k, 1);
        else std::copy (k.tail[0].begin(), k.tail[0].end(), k.tail[1].begin());
    }

    void half (Kernel& k, int s) noexcept
    {
        std::fill (sumRe_.begin(), sumRe_.end(), 0.0f); std::fill (sumIm_.begin(), sumIm_.end(), 0.0f);
        const float* hr = k.re[k.wide ? s : 0].data(); const float* hi = k.im[k.wide ? s : 0].data();
        const int count = parts_ - 1;
        for (int p = 0; p < count; ++p)
        {
            const int slot = newest_ + p < count ? newest_ + p : newest_ + p - count, f = slots_[(size_t) slot];
            if ((f & kSoundIn) == 0) continue;
            const size_t from = (size_t) (s == 1 && (f & kWideIn) != 0 ? 1 : 0), at = (size_t) (slot * stride_), to = (size_t) (p * stride_);
            multiply (pastRe_[from].data() + at, pastIm_[from].data() + at, hr + to, hi + to, sumRe_.data(), sumIm_.data(), stride_);
        }
        float* a[2] { work_[0].data(), work_[1].data() }; float* b[2] { other_[0].data(), other_[1].data() };
        fft_.inverse (sumRe_.data(), sumIm_.data(), samples_.data(), a, b);
        std::copy_n (samples_.data() + block_, block_, k.tail[s].data()); // the first half has wrapped around
    }

    static void multiply (const float* __restrict xr, const float* __restrict xi, const float* __restrict hr, const float* __restrict hi,
                          float* __restrict yr, float* __restrict yi, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { yr[i] += xr[i] * hr[i] - xi[i] * hi[i]; yi[i] += xr[i] * hi[i] + xi[i] * hr[i]; }
    }

    int block_ = 64, parts_ = 2, stride_ = 72;
    RealFft<float> fft_;
    std::array<Kernel, 3> kernels_;
    std::vector<float> input_[2];              // the previous partition and the current one
    std::vector<float> pastRe_[2], pastIm_[2]; // spectra of the input, a ring of partitions
    std::vector<int> slots_;                   // kSoundIn, kWideIn of each
    std::vector<float> work_[2], other_[2], sumRe_, sumIm_, samples_, fade_;
    int current_ = 0, next_ = -1, reserved_ = -1, fadeAt_ = 0;
    int newest_ = 0, at_ = 0, flags_ = 0, before_ = 0, quiet_ = 0;
    bool wideTail_ = false;
};
} // namespace mr::cab
