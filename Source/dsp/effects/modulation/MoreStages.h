#pragma once
// Parts of the phasers that came later: all-pass stages around a bent channel, and a
// photocell that forgets the light the more slowly the darker it gets.

#include "Modulation.h"

namespace mr::modulation
{
// Stage whose channel follows a plain square law, with nothing done against its bend:
// i = beta (2 o v - v v) up to v = o and constant beyond, o being how far it is open.
struct BentStage : AllPass
{
    static double conductance (double beta, double open) noexcept { return 2.0 * beta * std::max (open, 0.0); } // for a small signal
    double run (double in, double fixed, double beta, double open) noexcept
    {
        const double o = std::max (open, 1.0e-6), current = g * in - x, sum = g + fixed, beyond = (current - beta * o * o) / sum;
        double p = beyond;
        if (beyond < o) { const double b = sum + 2.0 * beta * o; p = 2.0 * current / (b + std::sqrt (std::max (0.0, b * b - 4.0 * beta * current))); }
        settle (in, p);
        return 2.0 * p - in;
    }
};

// Stage with half of what stands across the channel on its gate: straight for both signs up
// to v = 2 o. Beyond, or when the gate alone would keep it shut, it carries beta (o + v / 2)
// squared, or nothing while that sum is negative.
struct HalfDrainStage : AllPass
{
    double run (double in, double fixed, double beta, double open) noexcept
    {
        const double current = g * in - x, sum = g + fixed, size = std::abs (current), o = std::max (open, 0.0);
        double v = size / (sum + 2.0 * beta * o);
        if (v > 2.0 * o)
        {
            v = size / sum;
            if (open + 0.5 * v > 0.0)
            {
                const double b = sum + beta * open, c = size - beta * open * open;
                v = 2.0 * c / (b + std::sqrt (std::max (0.0, b * b + beta * c)));
            }
        }
        const double p = current < 0.0 ? -v : v;
        settle (in, p);
        return 2.0 * p - in;
    }
};

// Cadmium cell beside a lamp or a light-emitting diode. It brightens within milliseconds. In
// the dark its charge finds fewer and fewer partners, so the time it needs grows with the
// root of its resistance. Works on the logarithm.
class LitCell
{
public:
    // `darker` seconds are meant at `ohms`.
    void prepare (double sampleRate, double brighter, double darker, double ohms) noexcept { up_ = 1.0 - std::exp (-1.0 / (brighter * sampleRate)); down_ = 1.0 / (darker * sampleRate); at_ = std::log (ohms); }
    void snap (double logOhms) noexcept { log_ = logOhms; }
    double next (double steadyLogOhms) noexcept
    {
        const double gap = steadyLogOhms - log_;
        log_ += gap * (gap < 0.0 ? up_ : std::min (1.0, down_ * std::exp (0.5 * (at_ - log_))));
        return log_;
    }
    double logOhms() const noexcept { return log_; }
private:
    double up_ = 1.0, down_ = 1.0, at_ = 9.0, log_ = 9.0;
};
} // namespace mr::modulation
