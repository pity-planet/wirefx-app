#pragma once
// What the whole kit goes through: a stereo-linked compressor and a small room.

#include "../dsp/core/Dsp.h"

#include <array>

namespace mr::drums
{
// Feed-forward, peak-sensing, with a 6 dB soft knee. The gain reduction itself is
// smoothed, so the attack time is the same however far the level overshoots.
class BusCompressor
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { reduction_ = 0.0; }
    void set (double thresholdDb, double ratio, double attackMs, double releaseMs, double makeupDb) noexcept
    {
        threshold_ = thresholdDb;
        slope_ = 1.0 - 1.0 / std::max (ratio, 1.0);
        attack_ = 1.0 - std::exp (-1000.0 / (std::max (attackMs, 0.02) * fs_));
        release_ = 1.0 - std::exp (-1000.0 / (std::max (releaseMs, 1.0) * fs_));
        makeup_ = dsp::dbToGain (makeupDb);
        off_ = slope_ <= 0.0 && makeupDb == 0.0;
        floor_ = dsp::dbToGain (thresholdDb - 0.5 * kKnee);
    }

    // Reduction in dB, positive, for a steady peak level.
    double curve (double levelDb) const noexcept
    {
        const double over = levelDb - threshold_;
        if (over <= -0.5 * kKnee) return 0.0;
        if (over >= 0.5 * kKnee) return slope_ * over;
        const double x = over + 0.5 * kKnee;
        return slope_ * x * x / (2.0 * kKnee);
    }

    void process (float* l, float* r, int n) noexcept
    {
        if (off_) { reduction_ = 0.0; return; }
        for (int i = 0; i < n; ++i)
        {
            const double level = std::max (std::abs ((double) l[i]), std::abs ((double) r[i]));
            const double wanted = level > floor_ ? curve (20.0 * std::log10 (level)) : 0.0;
            reduction_ += (wanted > reduction_ ? attack_ : release_) * (wanted - reduction_);
            if (reduction_ < 1.0e-6) reduction_ = 0.0;
            const double g = reduction_ > 0.0 ? makeup_ * std::exp (-0.11512925464970228 * reduction_) : makeup_;
            l[i] = (float) (l[i] * g);
            r[i] = (float) (r[i] * g);
        }
    }
    double reductionDb() const noexcept { return reduction_; }

private:
    static constexpr double kKnee = 6.0;
    double fs_ = 48000.0, threshold_ = 0.0, slope_ = 0.0, attack_ = 1.0, release_ = 1.0, makeup_ = 1.0, floor_ = 1.0;
    double reduction_ = 0.0;
    bool off_ = true;
};

// Early reflections off the walls of a drum room, then a feedback network of
// eight delays whose gains are worked out from the wanted decay time.
class DrumRoom
{
public:
    void prepare (double sampleRate)
    {
        fs_ = sampleRate;
        early_[0].prepare ((int) (0.05 * fs_)); early_[1].prepare ((int) (0.05 * fs_));
        for (size_t i = 0; i < kLines; ++i)
        {
            // Lengths without a common factor, 11 to 41 ms.
            static constexpr double ms[kLines] { 11.21, 14.83, 18.47, 22.69, 26.33, 31.07, 35.71, 41.23 };
            length_[i] = std::max (4, (int) std::lround (ms[i] * 0.001 * fs_));
            lines_[i].prepare (length_[i]);
            damping_[i].set (fs_, 6500.0);
        }
        for (size_t i = 0; i < kTaps; ++i)
        {
            static constexpr double left[kTaps]  { 3.7, 7.9, 11.3, 17.1, 23.9, 31.9 };
            static constexpr double right[kTaps] { 4.9, 6.7, 13.1, 16.3, 25.7, 34.3 };
            tapL_[i] = (int) std::lround (left[i] * 0.001 * fs_);
            tapR_[i] = (int) std::lround (right[i] * 0.001 * fs_);
        }
        low_[0].set (fs_, 90.0); low_[1].set (fs_, 90.0);
        t60_ = 0.0;
        setDecay (0.5);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : early_) d.reset();
        for (auto& d : lines_) d.reset();
        for (auto& d : damping_) d.reset();
        for (auto& d : low_) d.reset();
        quiet_ = kQuiet;
    }

    void setDecay (double t60) noexcept
    {
        if (t60 == t60_) return;
        t60_ = t60;
        for (size_t i = 0; i < kLines; ++i) gain_[i] = std::pow (10.0, -3.0 * length_[i] / (fs_ * std::max (t60, 0.05)));
        // The energy of the tail grows with its length; this holds its loudness.
        level_ = 0.42 * std::sqrt (0.5 / std::max (t60, 0.05));
    }

    bool idle() const noexcept { return quiet_ >= (int) fs_; }

    // Replaces the buffers with the sound of the room.
    void process (float* l, float* r, int n) noexcept
    {
        double peak = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double inL = low_[0].high (l[i]), inR = low_[1].high (r[i]);
            early_[0].push (inL); early_[1].push (inR);
            double eL = 0.0, eR = 0.0;
            for (size_t t = 0; t < kTaps; ++t)
            {
                // Every other reflection comes from the opposite wall.
                static constexpr double g[kTaps] { 0.62, -0.51, 0.43, 0.34, -0.27, 0.2 };
                eL += g[t] * early_[t & 1].tap (tapL_[t]);
                eR += g[t] * early_[1 - (t & 1)].tap (tapR_[t]);
            }

            double x[kLines], sum = 0.0;
            for (size_t k = 0; k < kLines; ++k)
            {
                x[k] = damping_[k].low (lines_[k].tap (length_[k] - 1)) * gain_[k];
                sum += x[k];
            }
            // Householder reflection: loses no energy, connects every line to every other.
            const double back = sum * (-2.0 / (double) kLines);
            for (size_t k = 0; k < kLines; ++k) lines_[k].push (x[k] + back + ((k & 1) ? eR : eL));

            const double a = x[0] - x[2] + x[4] - x[6] + 0.5 * (x[1] - x[5]), b = x[1] - x[3] + x[5] - x[7] + 0.5 * (x[2] - x[6]);
            l[i] = (float) (0.5 * eL + level_ * a);
            r[i] = (float) (0.5 * eR + level_ * b);
            peak = std::max ({ peak, std::abs (inL), std::abs (inR), std::abs ((double) l[i]), std::abs ((double) r[i]) });
        }
        // After a second below -120 dB the machine stops calling us.
        if (peak > 1.0e-6) quiet_ = 0;
        else if (! idle()) { quiet_ += n; if (idle()) reset(); }
    }

private:
    static constexpr size_t kLines = 8, kTaps = 6;
    static constexpr int kQuiet = 1 << 30;
    double fs_ = 48000.0, t60_ = 0.0, level_ = 0.0;
    std::array<dsp::DelayLine, 2> early_;
    std::array<dsp::DelayLine, kLines> lines_;
    std::array<dsp::OnePole, kLines> damping_;
    std::array<dsp::OnePole, 2> low_;
    std::array<int, kLines> length_ {};
    std::array<double, kLines> gain_ {};
    std::array<int, kTaps> tapL_ {}, tapR_ {};
    int quiet_ = kQuiet;
};
} // namespace mr::drums
