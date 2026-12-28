#pragma once
// Names the note a single string plays, within two of its periods.
//
// The sound is compared with itself one lag earlier, for all lags at once, at about
// 12 kHz and without the high partials. Every lag forgets at its own pace, faster
// the shorter it is, so a high note does not wait for the window of a low one.

#include "../../core/Dsp.h"

namespace mr::modulation
{
class NoteFinder
{
public:
    static constexpr double kLowest = 30.0, kHighest = 1200.0; // Hz

    void prepare (double sampleRate) noexcept
    {
        by_ = std::max (1, (int) std::lround (sampleRate / 12000.0));
        rate_ = sampleRate / by_;
        rumble_.highpass (sampleRate, 35.0, 0.7071);
        low_[0].lowpass (sampleRate, 900.0, 0.5412); low_[1].lowpass (sampleRate, 900.0, 1.3066);
        first_ = std::max (4, (int) (rate_ / kHighest)); last_ = std::min (kLags - 2, (int) (rate_ / kLowest) + 1);
        for (int t = 0; t < kLags; ++t) keep_[(size_t) t] = (float) std::exp (-1.0 / std::max (0.4 * t, 0.003 * rate_));
        reset();
    }
    void reset() noexcept
    {
        rumble_.reset(); for (auto& f : low_) f.reset();
        past_.fill (0.0f); apart_.fill (0.0f); power_.fill (0.0f); ratio_.fill (1.0f);
        at_ = 0; count_ = 0; due_ = 0; agreed_ = 0; candidate_ = 0.0; lag_ = 0.0;
    }

    // Digital level in. True when the note has just been measured again.
    bool push (double x) noexcept
    {
        const double y = low_[1].process (low_[0].process (rumble_.process (x)));
        if (++count_ < by_) return false;
        count_ = 0;
        at_ = (at_ - 1) & (kPast - 1);
        past_[(size_t) at_] = past_[(size_t) (at_ + kPast)] = (float) y;
        const float* p = past_.data() + at_;
        const float now = p[0], square = now * now;
        for (int t = first_ - 1; t <= last_ + 1; ++t)
        {
            const float then = p[t], gap = now - then;
            apart_[(size_t) t] = keep_[(size_t) t] * apart_[(size_t) t] + gap * gap;
            power_[(size_t) t] = keep_[(size_t) t] * power_[(size_t) t] + square + then * then;
        }
        if (++due_ < 8) return false;
        due_ = 0;
        return measure();
    }
    // The note heard last, 0 before the first one.
    double hertz() const noexcept { return lag_ > 0.0 ? rate_ / lag_ : 0.0; }

private:
    static constexpr int kLags = 424, kPast = 1024;

    // The bottom of the dip around lag t, between the samples.
    double bottom (int t) const noexcept
    {
        const double a = ratio_[(size_t) t - 1], b = ratio_[(size_t) t], c = ratio_[(size_t) t + 1], bend = a - 2.0 * b + c;
        return bend > 1.0e-9 ? t + std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : t;
    }
    bool dip (int t) const noexcept { return ratio_[(size_t) t] <= ratio_[(size_t) t - 1] && ratio_[(size_t) t] < ratio_[(size_t) t + 1]; }

    bool measure() noexcept
    {
        float least = 1.0f;
        for (int t = first_ - 1; t <= last_ + 1; ++t)
        {
            // The constant stands for a noise of about -66 dBFS.
            const float r = apart_[(size_t) t] / (power_[(size_t) t] + 1.0e-5f);
            ratio_[(size_t) t] = r;
            least = std::min (least, power_[(size_t) t] > 4.0e-5f ? r : 1.0f);
        }
        if (least > 0.12f) { agreed_ = 0; return false; }

        // The shortest lag that is nearly as good as the best is the period; the others
        // are multiples of it.
        const float bar = 1.5f * least + 0.04f;
        int t = first_;
        while (t <= last_ && ! (ratio_[(size_t) t] < bar && dip (t))) ++t;
        if (t > last_) { agreed_ = 0; return false; }
        double lag = bottom (t);
        for (int k = 2; k <= 8 && k * lag < last_ - 1; ++k)
        {
            // The same dip several periods back is worth so many times the precision.
            int m = (int) std::lround (k * lag);
            if (ratio_[(size_t) m + 1] < ratio_[(size_t) m]) ++m; else if (ratio_[(size_t) m - 1] < ratio_[(size_t) m]) --m;
            if (m > last_ || ratio_[(size_t) m] > bar || ! dip (m)) break;
            lag = bottom (m) / k;
        }
        agreed_ = std::abs (lag - candidate_) < 0.015 * lag ? agreed_ + 1 : 0;
        candidate_ = lag;
        if (agreed_ < 2) return false;
        lag_ = std::abs (lag - lag_) < 0.015 * lag ? lag_ + 0.3 * (lag - lag_) : lag;
        return true;
    }

    int by_ = 4, first_ = 10, last_ = 400, at_ = 0, count_ = 0, due_ = 0, agreed_ = 0;
    double rate_ = 12000.0, candidate_ = 0.0, lag_ = 0.0;
    dsp::Biquad rumble_;
    std::array<dsp::Biquad, 2> low_;
    std::array<float, 2 * kPast> past_ {};
    std::array<float, kLags> keep_ {}, apart_ {}, power_ {}, ratio_ {};
};
} // namespace mr::modulation
