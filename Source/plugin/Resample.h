#pragma once
// Another sample rate for any stretch of a file. A frame of the result depends on nothing but its place, so that a file
// can be read in pieces from anywhere and the pieces fit. The filter is the one that whole files go through (Recorder.cpp).
// Not for the audio thread: the loader of the studio and the writer of a take use it.
#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <numeric>
#include <vector>

class RateChange
{
public:
    using Frame = juce::int64;
    RateChange (int from, int to)
    {
        const Frame g = std::gcd ((Frame) juce::jmax (1, from), (Frame) juce::jmax (1, to)); up_ = juce::jmax ((Frame) 1, to / g); down_ = juce::jmax ((Frame) 1, from / g); if (same()) return;
        const double cut = 0.96 * juce::jmin (1.0, (double) to / (double) from), pi = juce::MathConstants<double>::pi; half_ = 8 * juce::jlimit (3, 24, (int) std::ceil (3.0 / cut)); const int taps = 2 * half_; bank_.resize ((size_t) (up_ * taps));
        for (Frame p = 0; p < up_; ++p)
        {
            double sum = 0.0; auto* h = bank_.data() + p * taps; std::vector<double> x ((size_t) taps);
            for (int k = 0; k < taps; ++k)
            {
                const double at = (double) (k - half_ + 1) - (double) p / (double) up_, w = at / (double) half_, sinc = std::abs (at) < 1.0e-9 ? cut : std::sin (pi * cut * at) / (pi * at);
                x[(size_t) k] = std::abs (w) >= 1.0 ? 0.0 : sinc * (0.42 + 0.5 * std::cos (pi * w) + 0.08 * std::cos (2.0 * pi * w)); sum += x[(size_t) k];
            }
            for (int k = 0; k < taps; ++k) h[k] = (float) (x[(size_t) k] / sum);
        }
    }
    bool same() const noexcept { return up_ == down_; }
    Frame length (Frame in) const noexcept { return (in * up_ + down_ - 1) / down_; }                     // frames that come out of so many
    Frame there (Frame in) const noexcept { return (2 * in * up_ + down_) / (2 * down_); }                // the frame of the result that is nearest to this one
    Frame back (Frame out) const noexcept { return (2 * out * down_ + up_) / (2 * up_); }
    Frame first (Frame out) const noexcept { return same() ? out : out * down_ / up_ - half_ + 1; }        // the first frame that is needed for this one
    Frame last (Frame out) const noexcept { return same() ? out : out * down_ / up_ + half_; }             // and the last
    // n frames from `at`. in: the frames from `begin` on, all from first (at) to last (at + n - 1).
    void make (Frame at, int n, const float* in, Frame begin, float* out) const noexcept
    {
        if (same()) { std::copy (in + (at - begin), in + (at - begin) + n, out); return; }
        const int taps = 2 * half_; Frame base = at * down_ / up_, phase = at * down_ % up_;
        for (int i = 0; i < n; ++i)
        {
            const auto* x = in + (base - half_ + 1 - begin); const auto* h = bank_.data() + phase * taps; float lane[8] {}; for (int k = 0; k < taps; k += 8) for (int j = 0; j < 8; ++j) lane[j] += x[k + j] * h[k + j];
            out[i] = lane[0] + lane[1] + lane[2] + lane[3] + lane[4] + lane[5] + lane[6] + lane[7]; phase += down_; base += phase / up_; phase %= up_;
        }
    }
private:
    Frame up_ = 1, down_ = 1; int half_ = 0; std::vector<float> bank_;
};

// The same for sound that comes in one piece after the other, two sides.
class RateStream
{
public:
    using Frame = juce::int64; using Put = std::function<bool (const float* const*, int)>;
    RateStream (int from, int to) : rate_ (from, to) { for (auto& x : held_) x.assign ((size_t) juce::jmax ((Frame) 0, -rate_.first (0)), 0.0f); begin_ = -(Frame) held_[0].size(); }
    bool same() const noexcept { return rate_.same(); }
    bool push (const float* const* in, int n, const Put& put) { for (int c = 0; c < 2; ++c) held_[(size_t) c].insert (held_[(size_t) c].end(), in[c], in[c] + n); came_ += n; return give (put, false); }
    bool finish (const Put& put) { if (same()) return true; const auto rest = (size_t) (rate_.last (rate_.length (came_)) - came_ + 1); for (auto& x : held_) x.insert (x.end(), rest, 0.0f); return give (put, true); }
private:
    bool give (const Put& put, bool all)
    {
        const Frame end = begin_ + (Frame) held_[0].size(), most = all ? rate_.length (came_) : std::numeric_limits<Frame>::max(); bool ok = true;
        while (next_ < most)
        {
            int n = 0; while (n < 2048 && next_ + n < most && rate_.last (next_ + n) < end) n += 1; if (n == 0) break;
            for (int c = 0; c < 2; ++c) { out_[(size_t) c].resize ((size_t) n); rate_.make (next_, n, held_[(size_t) c].data(), begin_, out_[(size_t) c].data()); } const float* d[] { out_[0].data(), out_[1].data() }; ok = put (d, n) && ok; next_ += n;
        }
        if (const auto done = (int) juce::jlimit ((Frame) 0, (Frame) held_[0].size(), rate_.first (next_) - begin_); done > 8192 || all) { for (auto& x : held_) x.erase (x.begin(), x.begin() + done); begin_ += done; } return ok;
    }
    RateChange rate_; std::array<std::vector<float>, 2> held_, out_; Frame begin_ = 0, next_ = 0, came_ = 0;
};
