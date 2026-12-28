#pragma once
// Two plucked strings to try the outputs with: the high E at the left, the B at the right, then both. One hears where the
// sound comes out and which side is which. Never louder than -24 dB below full: somebody may have headphones on.
#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <complex>

class Chime
{
public:
    static constexpr float kMost = 0.063f;                 // -24 dB
    static constexpr double kSeconds = 1.4;
    void prepare (double rate) noexcept { rate_ = rate; at_ = -1; asked_ = false; }
    void ring (float gain) noexcept     { gain_ = juce::jlimit (0.0f, 1.0f, gain); asked_ = true; }        // any thread; pressed again it begins again
    // Audio thread: adds it to the outputs. No memory, no lock.
    void add (juce::AudioBuffer<float>& b, int outs, int n) noexcept
    {
        if (asked_.exchange (false)) { at_ = 0; now_ = gain_.load(); for (auto& s : strings_) s.on = false; } if (at_ < 0 || outs < 1) return;
        const auto end = (juce::int64) (kSeconds * rate_), fade = juce::jmax ((juce::int64) 1, (juce::int64) (0.08 * rate_));
        for (int i = 0; i < n; ++i, ++at_)
        {
            if (at_ >= end) { at_ = -1; return; } float side[2] {};
            for (size_t k = 0; k < strings_.size(); ++k) { auto& s = strings_[k]; if (at_ == (juce::int64) (kPlucks[k].at * rate_)) s.pluck (kPlucks[k].hz, rate_); if (s.on) side[kPlucks[k].side] += s.next(); }
            const float g = now_ * juce::jmin (1.0f, (float) (end - at_) / (float) fade); if (outs == 1) { side[0] = 0.5f * (side[0] + side[1]); side[1] = 0.0f; }
            for (int c = 0; c < juce::jmin (2, outs); ++c) b.addSample (c, i, juce::jlimit (-kMost, kMost, g * side[c]));
        }
    }

private:
    struct Pluck { double at, hz; int side; }; static constexpr std::array<Pluck, 4> kPlucks { { { 0.0, 329.63, 0 }, { 0.35, 246.94, 1 }, { 0.7, 329.63, 0 }, { 0.7, 246.94, 1 } } };
    // Five partials that turn and fade; the high ones go first, as on a string.
    struct Ringing
    {
        std::array<std::complex<double>, 5> z {}, turn {}; bool on = false;
        void pluck (double hz, double rate) noexcept { for (size_t p = 0; p < z.size(); ++p) { const double k = (double) p + 1.0; z[p] = kParts[p] * kLoud; turn[p] = std::polar (std::exp (-(3.2 + 1.8 * (k - 1.0)) / rate), juce::MathConstants<double>::twoPi * hz * k / rate); } on = true; }
        float next() noexcept { double v = 0.0; for (size_t p = 0; p < z.size(); ++p) { v += z[p].imag(); z[p] *= turn[p]; } return (float) v; }
        static constexpr std::array<double, 5> kParts { 0.50, 0.24, 0.14, 0.08, 0.04 }; static constexpr double kLoud = 0.056;      // with what is left of the first stroke it stays below kMost
    };
    std::array<Ringing, 4> strings_; juce::int64 at_ = -1; double rate_ = 48000.0; float now_ = 1.0f; std::atomic<float> gain_ { 1.0f }; std::atomic<bool> asked_ { false };
};
