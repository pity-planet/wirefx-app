#pragma once
// Small parts that more than one of the special reverbs needs: a tape of samples that is
// read in runs, a hand on a volume pedal, and two shelves for two channels.

#include "Block.h"

namespace mr::reverb
{
// A ring of floats that hands out unbroken runs of up to kGrid samples.
class Tape
{
public:
    void prepare (int longest)
    {
        size_ = 64; while (size_ < longest + 4 * kGrid) size_ <<= 1;
        data_.assign ((size_t) (size_ + kGrid), 0.0f); w_ = 0;
    }
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
    void write (const float* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const int p = (w_ + i) & (size_ - 1);
            data_[(size_t) p] = x[i];
            if (p < kGrid) data_[(size_t) (size_ + p)] = x[i];
        }
    }
    void move (int n) noexcept { w_ = (w_ + n) & (size_ - 1); }
    // The run that was written `delay` samples before the one that is due now.
    const float* run (int delay) const noexcept { return data_.data() + ((w_ - delay) & (size_ - 1)); }
private:
    std::vector<float> data_;
    int size_ = 64, w_ = 0;
};

// Every new note starts from silence and comes up within the set time.
class Swell
{
public:
    void prepare (double fs) noexcept
    {
        const auto k = [fs] (double ms, int n) { return (float) std::exp (-1000.0 * n / (ms * fs)); };
        fall_ = k (25.0, 1); rise_ = 1.0f - k (90.0, kGrid); drop_ = 1.0f - k (160.0, kGrid);
        grid_ = kGrid / fs; gain_.prepare (fs, 4.0); clear();
    }
    void clear() noexcept { fast_ = slow_ = 0.0f; place_ = 0.0; since_ = 1.0; gain_.snap (0.0); }
    void time (double seconds) noexcept { step_ = grid_ / std::max (seconds, 0.001); }
    void listen (const float* l, const float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i) fast_ = settled (std::max (fast_ * fall_, std::max (std::abs (l[i]), std::abs (r[i]))));
    }
    void tick() noexcept
    {
        since_ += grid_;
        // A pick: a jump of 5 dB against the last tenth of a second.
        if (fast_ > 0.002f && fast_ > 1.78f * slow_ && since_ > 0.09) { place_ = 0.0; since_ = 0.0; }
        slow_ += (fast_ > slow_ ? rise_ : drop_) * (fast_ - slow_);
        place_ = std::min (1.0, place_ + step_);
        gain_.set (place_ * place_ * (3.0 - 2.0 * place_)); gain_.tick();
    }
    float next() noexcept { return gain_.next(); }
private:
    float fast_ = 0.0f, slow_ = 0.0f, fall_ = 0.99f, rise_ = 0.1f, drop_ = 0.1f;
    double place_ = 0.0, step_ = 0.01, since_ = 1.0, grid_ = 0.001;
    Glide gain_;
};

// Low and high shelf for two channels; they may be turned while they run.
class ShelfPair
{
public:
    void prepare (double fs, double lowHz, double highHz) noexcept
    {
        fs_ = fs; lowHz_ = lowHz; highHz_ = highHz; low_.prepare (fs, 25.0); high_.prepare (fs, 25.0); clear();
    }
    void clear() noexcept { for (auto& f : bass_) f.reset(); for (auto& f : treble_) f.reset(); }
    void set (double lowDb, double highDb, bool now) noexcept { low_.set (lowDb); high_.set (highDb); if (now) { low_.snap(); high_.snap(); tune(); } }
    void tick() noexcept
    {
        const bool moving = ! (low_.resting() && high_.resting());
        low_.tick(); high_.tick(); if (moving) tune();
    }
    void process (float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i) { l[i] = (float) treble_[0].process (bass_[0].process (l[i])); r[i] = (float) treble_[1].process (bass_[1].process (r[i])); }
    }
private:
    void tune() noexcept { for (size_t c = 0; c < 2; ++c) { bass_[c].lowShelf (fs_, lowHz_, 0.7, low_.end()); treble_[c].highShelf (fs_, highHz_, 0.7, high_.end()); } }
    double fs_ = 48000.0, lowHz_ = 250.0, highHz_ = 3000.0;
    Glide low_, high_;
    std::array<dsp::Biquad, 2> bass_, treble_;
};
} // namespace mr::reverb
