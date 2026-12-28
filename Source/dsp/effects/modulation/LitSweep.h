#pragma once
// What the two vibes with op-amp stages have in common besides the frame: sweep oscillators that are solved before
// anybody plays, and a cadmium cell that counts its charge carriers.

#include "Modulation.h"

namespace mr::modulation
{
// Speed and wave of an oscillator at thirteen places of its speed control, in volts around its mean.
struct SolvedSweep
{
    static constexpr int kPlaces = 12, kSteps = 64;
    std::array<double, kPlaces + 1> hertz {};
    std::array<std::array<double, kSteps + 1>, kPlaces + 1> volts {};

    double speed (double place) const noexcept
    {
        const double x = std::clamp (place, 0.0, 1.0) * kPlaces; const size_t i = (size_t) std::min ((int) x, kPlaces - 1);
        return hertz[i] * std::pow (hertz[i + 1] / hertz[i], x - (double) i);
    }
    // Where the control would stand for this speed: a sweep that follows the song has the wave of its speed.
    double placeOf (double hz) const noexcept
    {
        if (hz <= hertz[0]) return 0.0;
        for (size_t i = 0; i < kPlaces; ++i) if (hz <= hertz[i + 1]) return ((double) i + std::log (hz / hertz[i]) / std::log (hertz[i + 1] / hertz[i])) / kPlaces;
        return 1.0;
    }
    double at (double place, double phase) const noexcept
    {
        const double x = std::clamp (place, 0.0, 1.0) * kPlaces, t = phase * kSteps;
        const size_t i = (size_t) std::min ((int) x, kPlaces - 1), k = (size_t) std::clamp ((int) t, 0, kSteps - 1);
        const double a = t - (double) k, low = dsp::lerp (volts[i][k], volts[i][k + 1], a), high = dsp::lerp (volts[i + 1][k], volts[i + 1][k + 1], a);
        return dsp::lerp (low, high, x - (double) i);
    }
    // One turn, `turn (t)` for t from 0 to 1, moved so that it begins in the middle on its way up.
    template <typename Fn> void keep (size_t place, double hz, Fn&& turn)
    {
        std::array<double, kSteps> v {};
        double mean = 0.0;
        for (int k = 0; k < kSteps; ++k) { v[(size_t) k] = turn ((double) k / kSteps); mean += v[(size_t) k] / kSteps; }
        int from = 0;
        for (int k = 0; k < kSteps; ++k) if (v[(size_t) k] < mean && v[(size_t) ((k + 1) % kSteps)] >= mean) from = (k + 1) % kSteps;
        for (int k = 0; k <= kSteps; ++k) volts[place][(size_t) k] = v[(size_t) ((from + k) % kSteps)] - mean;
        hertz[place] = hz;
    }
};

// Light makes carriers, carriers find each other again: the more of them there are, the faster. So the cell brightens
// quickly and forgets slowly, and the more slowly the darker it is. At rest its conductance follows the light to the
// power of 0.8. Both are counted from a reference.
class CarrierCell
{
public:
    void prepare (double rate, double seconds) noexcept { rate_ = rate; seconds_ = seconds; step_ = 1.0 / (seconds * rate); }
    void snap (double light) noexcept { n_ = std::pow (std::max (light, 1.0e-6), 0.8); }
    double next (double light) noexcept { return next (light, step_); }
    double coarse (double light, double seconds) noexcept { return next (light, seconds / seconds_); }
    double value() const noexcept { return n_; }
private:
    double next (double light, double step) noexcept { return n_ = std::max (1.0e-4, n_ + step * (light - n_ * std::sqrt (std::sqrt (n_)))); }
    double rate_ = 48000.0, seconds_ = 0.01, step_ = 0.0, n_ = 1.0;
};
} // namespace mr::modulation
