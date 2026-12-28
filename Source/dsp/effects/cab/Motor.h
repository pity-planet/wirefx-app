#pragma once
// What a loudspeaker and a microphone do with the level. The coil of a loudspeaker warms
// up and leaves the even part of the magnet's field, a soft magnet is pushed back by the
// coil: loud sounds come out a little less loud, alnico more so than ceramic. A heavy
// microphone coil and a ribbon round off the fastest peaks. Both are a gain that both
// sides share, 1 for a guitar at -18 dBFS, so a stereo picture stays where it is.

#include "../../core/Dsp.h"

#include <algorithm>
#include <cmath>

namespace mr::cab
{
struct Give
{
    double squeeze = 0.0, attack = 8.0; // of the loudspeaker: dB lost for every dB louder; ms
    double soften = 0.0, ms = 1.0;      // of the microphone
    bool operator== (const Give&) const = default;
};

class Motor
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; tune(); snap(); }
    void set (const Give& g) noexcept { goal_ = g; tune(); }
    // Takes on what was set and forgets the level.
    void snap() noexcept { squeeze_ = goal_.squeeze; soften_ = goal_.soften; slow_ = quick_ = 0.0; gain_ = wanted(); count_ = 0; step_ = 0.0; }

    // l, r: what goes in. wetL, wetR: what came out of the convolution; it is changed.
    void process (const float* l, const float* r, float* wetL, float* wetR, int n) noexcept
    {
        if (goal_.squeeze == 0.0 && goal_.soften == 0.0 && squeeze_ < 1.0e-4 && soften_ < 1.0e-4 && std::abs (gain_ - 1.0) < 1.0e-6) return;
        for (int i = 0; i < n; ++i)
        {
            const double a = std::max (std::abs ((double) l[i]), std::abs ((double) r[i])), e = a < 1.0e3 ? a * a : 1.0e6;
            slow_ += (e > slow_ ? up_ : down_) * (e - slow_);
            quick_ += (e > quick_ ? quickUp_ : quickDown_) * (e - quick_);
            if (count_ == 0)
            {
                squeeze_ += glide_ * (goal_.squeeze - squeeze_); soften_ += glide_ * (goal_.soften - soften_);
                count_ = kEvery; step_ = (wanted() - gain_) / kEvery;
            }
            --count_; gain_ += step_;
            wetL[i] = (float) (wetL[i] * gain_); wetR[i] = (float) (wetR[i] * gain_);
        }
    }

private:
    static constexpr int kEvery = 16;
    static double yields (double level, double from, double usual, double exponent) noexcept { return exponent < 1.0e-5 ? 0.0 : exponent * std::log ((1.0 + usual / from) / (1.0 + level / from)); }
    double wanted() const noexcept { return std::exp (0.5 * (yields (slow_, 0.03, 0.08, squeeze_) + yields (quick_, 0.05, 0.12, soften_))); }
    void tune() noexcept
    {
        const auto share = [this] (double ms) { return 1.0 - std::exp (-1000.0 / (std::max (0.05, ms) * fs_)); };
        up_ = share (goal_.attack); down_ = share (110.0); quickUp_ = share (goal_.ms); quickDown_ = share (14.0); glide_ = 1.0 - std::pow (1.0 - share (20.0), kEvery);
        slow_ += 1.0e-30; quick_ += 1.0e-30;
    }

    double fs_ = 48000.0;
    Give goal_;
    double squeeze_ = 0.0, soften_ = 0.0, slow_ = 0.0, quick_ = 0.0, gain_ = 1.0, step_ = 0.0;
    double up_ = 0.01, down_ = 0.001, quickUp_ = 0.1, quickDown_ = 0.01, glide_ = 0.1;
    int count_ = 0;
};
} // namespace mr::cab
