#pragma once
// Two transconductance amplifiers around two capacitors, as a netlist. The tests
// build it as well.

#include "Network.h"

namespace mr::filter
{
struct DiceParts { int resonance = 0, first = 0, second = 0; };

constexpr double kDiceHertzPerAmp = 95.8e6; // centre by the bias current of each amplifier, small signals

// Outputs: 0 the original output, 1 the second capacitor, 2 the signal before the
// input divider, 3 the first capacitor behind its follower.
inline DiceParts describeDice (Netlist& n, double resonanceOhms = 1.0e6)
{
    DiceParts p;
    n.input ("in");
    n.C ("in", "b1", 47.0e-9);  n.R ("b1", "0", 100.0e3);
    n.opamp ("b1", "e1", "e1");                                 // emitter follower, taken as ideal
    n.C ("e1", "v1", 0.15e-6);  n.R ("v1", "0", 100.0e3);       // the range pot's track
    n.R ("v1", "x", 100.0e3);   n.R ("x", "0", 3.3e3);
    p.resonance = n.movable ("x", "q", resonanceOhms);
    p.first = n.ota ("lp", "x", "c", 4.2e-6);
    n.C ("c", "0", 1.0e-9);
    n.opamp ("c", "q", "q");                                    // JFET follower, taken as ideal
    n.R ("q", "y", 100.0e3);    n.R ("y", "0", 3.3e3);
    p.second = n.ota ("0", "y", "lp", 4.2e-6);
    n.C ("lp", "0", 33.0e-9);
    n.R ("q", "o1", 3.3e3);     n.C ("o1", "out", 0.15e-6);     n.R ("out", "0", 100.0e3);
    n.output ("out"); n.output ("lp"); n.output ("v1"); n.output ("q");
    return p;
}

// Rectifier for the envelope source: 1 M over 22 k, 3.3 k into 4.7 uF, 100 k down.
class DiceDetector
{
public:
    void prepare (double sampleRate) noexcept { up_ = 1.0 - std::exp (-1.0 / (3.3e3 * 4.7e-6 * sampleRate)); down_ = std::exp (-1.0 / (100.0e3 * 4.7e-6 * sampleRate)); reset(); }
    void reset() noexcept { value_ = 0.0; }
    double process (double volts, double sensitivity) noexcept
    {
        const double target = std::clamp (-volts * sensitivity * (1.0e6 / 22.0e3), 0.0, 8.0);
        if (target > value_) value_ += up_ * (target - value_);
        return value_ *= down_;
    }
    void setValue (double volts) noexcept { value_ = volts; }
    double value() const noexcept { return value_; }
private:
    double up_ = 1.0, down_ = 1.0, value_ = 0.0;
};
} // namespace mr::filter
