#pragma once
// What stands behind the convolution in every block of the family: both cuts, Mix and
// Level. All four glide on their own and need no new response.

#include "../../core/Dsp.h"

namespace mr::cab
{
// Second order, 12 dB per octave. At the end of its range a cut is out of the way entirely.
class Cut
{
public:
    static constexpr double kLowest = 20.0, kHighest = 20000.0; // the two ends, Hz

    void prepare (double sampleRate, bool high) noexcept
    {
        fs_ = sampleRate; high_ = high;
        goal_.prepare (sampleRate, 20.0);
        goal_.snap (std::log (high ? kHighest : kLowest));
        snap();
    }
    void set (double hz) noexcept { goal_.set (std::log (hz)); }
    void snap() noexcept { goal_.snap (goal_.target()); tune(); left_.reset(); right_.reset(); }

    void process (float* l, float* r, int n) noexcept
    {
        const auto filtered = [this] (dsp::Svf& f, double x) { const auto y = f.process (x); return x + share_ * ((high_ ? y.low : y.high) - x); };
        if (goal_.moving())
            for (int i = 0; i < n; ++i)
            {
                goal_.next(); tune();
                l[i] = (float) filtered (left_, l[i]); r[i] = (float) filtered (right_, r[i]);
            }
        else
        {
            if (goal_.value() != goal_.target()) { goal_.snap (goal_.target()); tune(); }
            if (share_ <= 1.0e-9) { left_.reset(); right_.reset(); return; }
            for (int i = 0; i < n; ++i) { l[i] = (float) filtered (left_, l[i]); r[i] = (float) filtered (right_, r[i]); }
        }
    }

private:
    void tune() noexcept
    {
        const double hz = std::exp (goal_.value());
        left_.set (fs_, hz, 0.70710678); right_.set (fs_, hz, 0.70710678);
        share_ = high_ ? std::clamp ((kHighest - hz) / 2000.0, 0.0, 1.0) : std::clamp ((hz - kLowest) / 5.0, 0.0, 1.0);
    }

    dsp::Smoother goal_;
    dsp::Svf left_, right_;
    double fs_ = 48000.0, share_ = 0.0;     // of the filtered signal
    bool high_ = false;
};

class Output
{
public:
    void prepare (double sampleRate) noexcept
    {
        low_.prepare (sampleRate, false); high_.prepare (sampleRate, true);
        mix_.prepare (sampleRate, 20.0);  level_.prepare (sampleRate, 20.0);
        mix_.set (1.0); level_.set (1.0);
    }
    void setLowCut (double hz) noexcept      { low_.set (hz); }
    void setHighCut (double hz) noexcept     { high_.set (hz); }
    void setMix (double percent) noexcept    { mix_.set (percent / 100.0); }
    void setLevel (double decibel) noexcept  { level_.set (dsp::dbToGain (decibel)); }
    // Everything is where it was going, and nothing is remembered.
    void snap() noexcept { low_.snap(); high_.snap(); mix_.snap (mix_.target()); level_.snap (level_.target()); }

    // l, r: the input, which becomes the output. wetL, wetR: what came out of the convolution; it is changed.
    void process (float* l, float* r, float* wetL, float* wetR, int n) noexcept
    {
        low_.process (wetL, wetR, n);
        high_.process (wetL, wetR, n);
        for (int i = 0; i < n; ++i)
        {
            const double mix = mix_.next(), level = level_.next();
            l[i] = (float) (level * (l[i] + mix * (wetL[i] - l[i])));
            r[i] = (float) (level * (r[i] + mix * (wetR[i] - r[i])));
        }
    }

    // A low cut rings down by 60 dB after the response has ended.
    static double ringing (double lowCut) noexcept { return lowCut > Cut::kLowest ? 1.6 / lowCut : 0.0; }

private:
    Cut low_, high_;
    dsp::Smoother mix_, level_;
};
} // namespace mr::cab
