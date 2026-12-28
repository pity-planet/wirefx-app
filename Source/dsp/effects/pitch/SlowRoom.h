#pragma once
// A program that runs at about 23 kHz inside a rig that does not: one long low-pass on the way down and the same on the way
// up, so that nothing above 11 kHz comes in and no mirror goes out.

#include "Tracker.h"

namespace mr::pitch
{
class SlowRoom
{
public:
    static constexpr double kTop = 11000.0;

    void prepare (double sampleRate)
    {
        divide_ = std::max (1, (int) std::lround (sampleRate / 23000.0));
        taps_ = roundUp (48 * divide_); row_ = taps_ / divide_;
        const double rate = sampleRate / divide_, cut = std::min (kTop, 0.475 * rate) / sampleRate;
        std::vector<double> h ((size_t) taps_);
        double total = 0.0;
        for (int n = 0; n < taps_; ++n)
        {
            const double x = n - 0.5 * (taps_ - 1), u = x / (0.5 * taps_), a = 2.0 * kPi * cut * x;
            // A Kaiser window for 65 dB.
            double term = 1.0, window = 1.0; const double z = 0.5 * 6.5 * std::sqrt (std::max (0.0, 1.0 - u * u));
            for (int k = 1; k < 30; ++k) { term *= (z / k) * (z / k); window += term; }
            h[(size_t) n] = window * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a);
            total += h[(size_t) n];
        }
        down_.assign ((size_t) taps_, 0.0f); up_.assign ((size_t) taps_, 0.0f);
        for (int n = 0; n < taps_; ++n) down_[(size_t) n] = (float) (h[(size_t) n] / total);
        // One row for each place between two slow samples, the newest slow sample last.
        for (int p = 0; p < divide_; ++p)
            for (int k = 0; k < row_; ++k) up_[(size_t) (p * row_ + row_ - 1 - k)] = (float) divide_ * down_[(size_t) (k * divide_ + p)];
        in_.prepare (taps_ + 8); out_.prepare (row_ + 8);
        reset();
    }
    void reset() noexcept          { in_.reset(); out_.reset(); count_ = 0; }
    int  divide() const noexcept   { return divide_; }
    double delay() const noexcept  { return taps_ - 1.0; }      // both ways, in samples of the rig

    template <typename Fn>
    double process (double x, Fn&& slow) noexcept
    {
        in_.push ((float) x);
        if (count_ == 0) out_.push ((float) slow ((double) dot (in_.newest() - taps_ + 1, down_.data(), taps_)));
        const double y = dot (out_.newest() - row_ + 1, up_.data() + count_ * row_, row_);
        count_ = (count_ + 1) % divide_;
        return y;
    }

private:
    std::vector<float> down_, up_;
    History in_, out_;
    int divide_ = 2, taps_ = 96, row_ = 48, count_ = 0;
};
} // namespace mr::pitch
