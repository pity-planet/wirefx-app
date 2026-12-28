#pragma once
// The core of an audio transformer.
//
// The flux is the integral of the winding's voltage, so the same level fills the core more
// the lower the note. What the core takes to be magnetized does not rise in a straight line
// with the flux: it follows its square (Rayleigh's law), and this current is lost in the
// resistance in front of the winding. The wave bends at its zero crossings, the bass far
// more than the treble. A direct current through the winding shifts the core to one side
// and turns the third harmonic into a second one.

#include "Kernel.h"

namespace mr::dynamics
{
class Iron
{
public:
    static constexpr double kHz = 100.0;        // a sine of `level` at this frequency gives a flux of about 1
    // leakHz: below this corner the flux does not grow any more, the winding is short of inductance.
    void prepare (double rate, double leakHz) noexcept { step_ = 6.283185307179586 * kHz / rate; leak_ = 6.283185307179586 * leakHz / rate; }
    // share: of the signal that is lost at a flux of 1. standing: flux of the direct current.
    void set (double level, double share, double standing) noexcept { level_ = level; per_ = 1.0 / level; share_ = share; standing_ = standing; }
    void reset() noexcept { flux_ = 0.0; }
    double tick (double x) noexcept
    {
        // The straight part of the curve belongs to the published response and is left out.
        const double f = flux_ + standing_, lost = f * std::abs (f) - standing_ * (standing_ + 2.0 * flux_);
        const double y = x * per_ - share_ * lost;
        flux_ = std::clamp (flux_ + step_ * y - leak_ * flux_, -kMost, kMost);
        return y * level_;
    }
private:
    static constexpr double kMost = 12.0;
    double step_ = 0.01, leak_ = 0.005, level_ = 1.0, per_ = 1.0, share_ = 0.0, standing_ = 0.0, flux_ = 0.0;
};
} // namespace mr::dynamics
