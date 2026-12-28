#pragma once
// Elementary parts for engines that are written out one by one: a delay whose place glides,
// also used as an all-pass, and a loss for three bands. No structure lives in here.

#include "Block.h"

namespace mr::reverb::own
{
class Line
{
public:
    void prepare (double fs, double longestMs)
    {
        size_t n = 64; while ((double) n < 0.001 * longestMs * fs + 32.0) n <<= 1;
        data_.assign (n, 0.0f); mask_ = (uint32_t) n - 1; w_ = 0;
    }
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
    // Call once per grid step, also when nothing moves. A place is reached one step later,
    // and never by more than half a sample per sample, so that no knob tears the sound.
    void to (double samples) noexcept
    {
        pos_ = goal_;
        goal_ = std::clamp (std::clamp (samples, 2.0, (double) mask_ - 8.0), pos_ - 0.5 * kGrid, pos_ + 0.5 * kGrid);
        step_ = (goal_ - pos_) / kGrid;
    }
    void jump (double samples) noexcept { pos_ = goal_ = std::clamp (samples, 2.0, (double) mask_ - 8.0); step_ = 0.0; }
    float read() noexcept
    {
        const int i = (int) pos_; const float f = (float) (pos_ - i); pos_ += step_;
        const uint32_t p = w_ - (uint32_t) i;
        const float b = data_[p & mask_];
        if (f == 0.0f) return b;
        const float a = data_[(p + 1) & mask_], c = data_[(p - 1) & mask_], e = data_[(p - 2) & mask_];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    // What went in `part` of the present length ago.
    float tap (float part) const noexcept { return data_[(w_ - (uint32_t) std::max (1, (int) (part * (float) pos_))) & mask_]; }
    void push (float x) noexcept { data_[w_ & mask_] = settled (x); ++w_; }
    float pass (float x, float g) noexcept { const float d = read(), v = x - g * d; push (v); return d + g * v; }
private:
    std::vector<float> data_ = std::vector<float> (64, 0.0f);
    uint32_t mask_ = 63, w_ = 0;
    double pos_ = 2.0, goal_ = 2.0, step_ = 0.0;
};

// Takes from a loop of `seconds` what each band has to lose there: two one-pole filters.
class Loss
{
public:
    void clear() noexcept { a_ = b_ = 0.0f; }
    void corners (double fs, double lowHz, double highHz) noexcept
    {
        kl_ = (float) (1.0 - std::exp (-2.0 * kPi * lowHz / fs)); kh_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (highHz, 0.45 * fs) / fs));
    }
    void set (double seconds, double decay, double low, double high) noexcept
    {
        const auto g = [&] (double t) { return t >= kNever ? 1.0 : std::pow (10.0, -3.0 * seconds / t); };
        const double m = g (decay), h = decay >= kNever ? 1.0 : g (decay * high), l = decay >= kNever ? 1.0 : g (decay * low);
        h_ = (float) h; p_ = (float) (m - h); q_ = (float) (l - m);
    }
    float run (float x) noexcept { a_ = settled (a_ + kh_ * (x - a_)); b_ = settled (b_ + kl_ * (x - b_)); return h_ * x + p_ * a_ + q_ * b_; }
    // Decay of a loop of that length at a frequency, from the filter in use.
    double decay (double hz, double fs, double seconds) const noexcept
    {
        const double w = 2.0 * kPi * hz / fs, c = std::cos (w), s = std::sin (w);
        double re = h_, im = 0.0;
        for (const auto& [gain, k] : { std::pair { (double) p_, (double) kh_ }, std::pair { (double) q_, (double) kl_ } })
        {
            const double a = 1.0 - (1.0 - k) * c, b = (1.0 - k) * s, n = gain * k / (a * a + b * b); re += n * a; im -= n * b;
        }
        const double db = 10.0 * std::log10 (re * re + im * im);
        return db > -1.0e-6 ? kNever : -60.0 * seconds / db;
    }
private:
    float h_ = 1.0f, p_ = 0.0f, q_ = 0.0f, kh_ = 1.0f, kl_ = 0.0f, a_ = 0.0f, b_ = 0.0f;
};
} // namespace mr::reverb::own
