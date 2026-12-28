#pragma once
// Finds what the mouth does to a voice, by linear prediction, so that another source than
// the vocal cords can speak through it.
//
// The mouth is a normalised lattice. Its reflection coefficients stay between -1 and 1
// while they glide, so the filter is stable at every moment. Every stage is a rotation:
// it can only pass on what is stored, so a mouth that changes its shape from one sample
// to the next makes no bang.

#include "VocalDsp.h"

namespace mr::vocal
{
class SourceFilter
{
public:
    void prepare (double fs)
    {
        // One millisecond of memory, as long as that is no more than 96 taps.
        order_ = std::clamp ((int) std::lround (fs / 1000.0), 48, 96);
        length_ = (int) std::lround (0.025 * fs);
        hop_ = (int) std::lround (0.005 * fs);
        fs_ = fs;
        const size_t n = (size_t) length_, p = (size_t) order_;
        ring_.assign (2 * n, 0.0); window_.assign (n, 0.0); piece_.assign (n + p, 0.0);
        lag_.assign (p + 1, 0.0); sum_.assign (p + 1, 0.0); a_.assign (p + 1, 0.0); last_.assign (p + 1, 0.0);
        found_.assign (p, 0.0); wanted_.assign (p, 0.0); k_.assign (p, 0.0);
        cosine_.assign (p, 1.0); state_.assign (p + 1, 0.0);

        // The newest sound counts most: a slow rise, and a short fall at the end.
        power_ = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double u = ((double) i + 0.5) / (double) n;
            const double w = u < 0.8 ? 0.5 - 0.5 * std::cos (kPi * u / 0.8) : std::cos (0.5 * kPi * (u - 0.8) / 0.2);
            window_[n - 1 - i] = w;         // newest first
            power_ += w * w;
        }
        for (size_t l = 0; l <= p; ++l) { const double x = 2.0 * kPi * 40.0 * (double) l / fs; lag_[l] = std::exp (-0.5 * x * x); }
        lag_[0] = 1.0001;
        setGlide (3.0);
        reset();
    }
    void reset() noexcept
    {
        for (auto* v : { &ring_, &found_, &wanted_, &k_, &state_ }) std::fill (v->begin(), v->end(), 0.0);
        std::fill (cosine_.begin(), cosine_.end(), 1.0);
        at_ = 0; untilNext_ = hop_; awake_ = 0;
        before_ = after_ = 0.0;
        size_ = strength_ = 0.0;
        jump_ = false;
    }
    void setGlide (double ms) noexcept { glide_ = onePole (ms, fs_); }
    // Held: the mouth keeps its shape until renew(), which changes it at once. Only the
    // first 25 ms after a silence are followed, or a word would begin with the last mouth.
    void hold (bool on) noexcept       { if (held_ && ! on) wanted_ = found_; held_ = on; }
    void renew() noexcept              { wanted_ = found_; jump_ = true; }

    // The next sample of the voice.
    void listen (double x) noexcept
    {
        const double e = x - kEmphasis * before_;
        before_ = x;
        const size_t n = (size_t) length_;
        at_ = at_ == 0 ? n - 1 : at_ - 1;
        ring_[at_] = ring_[at_ + n] = e;
        if (--untilNext_ <= 0) { untilNext_ = hop_; estimate(); }

        const size_t p = (size_t) order_;
        const double s = jump_ ? 1.0 : glide_;
        jump_ = false;
        const double* const target = wanted_.data();
        double* const k = k_.data();
        double* const c = cosine_.data();
        for (size_t i = 0; i < p; ++i)
        {
            k[i] += s * (target[i] - k[i]);
            c[i] = std::sqrt (1.0 - k[i] * k[i]);
        }
        size_ += glide_ * (strength_ - size_);
    }
    // Speaks `source`, which has an rms of 1, through the mouth of the newest sample. The
    // result is as loud as the voice.
    double speak (double source) noexcept
    {
        double y = source * size_;
        for (size_t i = (size_t) order_; i-- > 0;)
        {
            const double b = state_[i];
            state_[i + 1] = k_[i] * y + cosine_[i] * b;
            y = cosine_[i] * y - k_[i] * b;
        }
        state_[0] = y;
        after_ = y + kEmphasis * after_;
        if (std::abs (after_) < 1.0e-30) after_ = 0.0;
        return after_;
    }

private:
    static constexpr double kEmphasis = 0.9;

    void estimate() noexcept
    {
        const size_t n = (size_t) length_, p = (size_t) order_;
        const double* const x = ring_.data() + at_;
        double* const s = piece_.data();
        for (size_t i = 0; i < n; ++i) s[i] = x[i] * window_[i];

        double* const r = sum_.data();
        std::fill (sum_.begin(), sum_.end(), 0.0);
        for (size_t i = 0; i < n; ++i)
        {
            const double v = s[i];
            const double* const later = s + i;  // zeros behind the end
            for (size_t l = 0; l <= p; ++l) r[l] += v * later[l];
        }
        if (r[0] < 1.0e-9 * power_)             // -90 dBFS
        {
            std::fill (found_.begin(), found_.end(), 0.0);
            strength_ = 0.0;
            awake_ = 0;
        }
        else
        {
            ++awake_;
            strength_ = std::sqrt (r[0] / power_);
            for (size_t l = 0; l <= p; ++l) r[l] *= lag_[l];
            double error = r[0];
            a_[0] = 1.0;
            for (size_t m = 1; m <= p; ++m)
            {
                double q = 0.0;
                for (size_t i = 0; i < m; ++i) q += a_[i] * r[m - i];
                const double c = std::clamp (-q / error, -0.99999, 0.99999);
                found_[m - 1] = c;
                a_[m] = 0.0;
                for (size_t i = 0; i <= m; ++i) last_[i] = a_[i];
                for (size_t i = 1; i <= m; ++i) a_[i] = last_[i] + c * last_[m - i];
                error *= 1.0 - c * c;
            }
        }
        if (! held_ || awake_ <= length_ / hop_) wanted_ = found_;
    }

    double fs_ = 48000.0, glide_ = 1.0, power_ = 1.0;
    int order_ = 48, length_ = 1200, hop_ = 240, untilNext_ = 240, awake_ = 0; // awake: estimates since the last silence
    size_t at_ = 0;
    std::vector<double> ring_, window_, piece_, lag_, sum_, a_, last_;  // sound, newest first; one estimate
    std::vector<double> found_, wanted_, k_;                            // reflection coefficients: newest estimate, goal, now
    std::vector<double> cosine_, state_;                                // sqrt (1 - k^2); what runs back through the lattice
    double before_ = 0.0, after_ = 0.0, size_ = 0.0, strength_ = 0.0;
    bool held_ = false, jump_ = false;
};
} // namespace mr::vocal
