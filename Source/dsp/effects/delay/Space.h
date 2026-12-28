#pragma once
// Diffusion and small rooms for echoes that turn into clouds.

#include "Lines.h"

namespace mr::delay
{
// Schroeder all-pass whose delay may be swept.
class Smear
{
public:
    void prepare (double samples, double gain) { line_.prepare (samples + 64.0); delay_ = samples; gain_ = gain; }
    void clear() noexcept { line_.clear(); }
    double process (double x, double sweep = 0.0) noexcept
    {
        const double d = sweep == 0.0 ? line_.at ((int) delay_ - 1) : line_.read (delay_ - 1.0 + sweep);
        const double v = x - gain_ * d;
        line_.write (v);
        return d + gain_ * v;
    }

private:
    Line line_;
    double delay_ = 17.0, gain_ = 0.6;
};

// Tank of N lines (4 or 8) with a Hadamard matrix. Every line is damped so that all of
// them reach -60 dB together: at `seconds` for low and middle frequencies, sooner
// above `damp`. The matrix loses nothing, so the decay never turns into growth.
template <int N>
class Tank
{
public:
    static_assert (N == 4 || N == 8);
    // `size` scales the lines, 1 is a hall of 30 to 80 ms per line.
    void prepare (double sampleRate, double size)
    {
        constexpr double ms[8] { 29.7, 37.1, 41.1, 43.7, 53.3, 61.9, 71.3, 79.7 };
        fs_ = sampleRate;
        for (int k = 0; k < N; ++k)
        {
            // Odd lengths without common factors keep the lines from ringing together.
            samples_[(size_t) k] = (int) (0.001 * ms[N == 8 ? k : 2 * k + 1] * size * fs_) | 1;
            line_[(size_t) k].prepare (samples_[(size_t) k] + 0.002 * fs_ + 40.0);
        }
        clear();
    }
    void clear() noexcept { for (auto& l : line_) l.clear(); low_.fill (0.0); }
    void set (double seconds, double damp, double swayMs = 0.0) noexcept
    {
        // One pole per line. At high frequencies the decay takes a third of the time.
        for (int k = 0; k < N; ++k)
        {
            const double g = std::pow (10.0, -3.0 * samples_[(size_t) k] / (fs_ * seconds)), high = g * g * g;
            // y = g (1 - p) / (1 - p z^-1): g at DC, `high` at the frequency `damp` and above on the average.
            const double w = 2.0 * kPi * std::min (damp, 0.45 * fs_) / fs_, r = high / g, c = std::cos (w), a = 1.0 - r * r, b = 1.0 - r * r * c;
            pole_[(size_t) k] = a > 1.0e-9 ? std::clamp ((b - std::sqrt (std::max (0.0, b * b - a * a))) / a, 0.0, 0.98) : 0.0;
            gain_[(size_t) k] = g;
        }
        sway_ = 0.001 * swayMs * fs_;
    }
    // Mono in, two outputs that share nothing but the source.
    void process (double x, double& left, double& right, double phase = 0.0) noexcept
    {
        std::array<double, N> v;
        for (int k = 0; k < N; ++k)
        {
            const auto n = (size_t) k;
            const double s = sway_ == 0.0 ? line_[n].at (samples_[n] - 1) : line_[n].read (samples_[n] - 1 + sway_ * (1.0 + std::sin (2.0 * kPi * (phase + 0.137 * k))));
            low_[n] = s * gain_[n] * (1.0 - pole_[n]) + pole_[n] * low_[n];
            v[n] = low_[n];
        }
        left = right = 0.0;
        for (int k = 0; k < N; ++k) (k % 2 == 0 ? left : right) += (k % 4 < 2 ? 1.0 : -1.0) * v[(size_t) k];
        const double out = 2.0 / std::sqrt ((double) N);
        left *= out; right *= out;
        for (int step = 1; step < N; step <<= 1)     // fast Hadamard transform
            for (int i = 0; i < N; i += 2 * step)
                for (int k = i; k < i + step; ++k) { const double a = v[(size_t) k], b = v[(size_t) (k + step)]; v[(size_t) k] = a + b; v[(size_t) (k + step)] = a - b; }
        const double scale = 1.0 / std::sqrt ((double) N);
        for (int k = 0; k < N; ++k) line_[(size_t) k].write (scale * v[(size_t) k] + ((k & 1) == 0 ? x : -x) * scale);
    }

private:
    double fs_ = 48000.0, sway_ = 0.0;
    std::array<Line, N> line_;
    std::array<int, N> samples_ {};
    std::array<double, N> gain_ {}, pole_ {}, low_ {};
};
} // namespace mr::delay
