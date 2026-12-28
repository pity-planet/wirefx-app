#pragma once
// Parts of the eight resonators, their switches and their level stages.

#include "Swept.h"

namespace mr::filter
{
// Band-pass with two feedback paths around one op-amp. Audio - input - n; n - shunt -
// ground; C from n to the inverting input and C from n to the output; feedback resistor
// from the output to the inverting input. In the Mids voicing an analogue switch puts a
// second resistor beside each of the three. A pulse-width-modulated switch puts a further
// one across shunt and feedback: its duty cycle, 0 to 1, moves the band up.
struct BellParts
{
    double farads, input, shunt, feedback;
    double midsInput, midsShunt, midsFeedback;      // 0: this band has no such switch
};
constexpr int kBells = 8;
constexpr BellParts kBellParts[kBells] {
    { 100.0e-9, 21.5e3,  665.0,  97.6e3,     0.0,   0.0,     0.0 },
    {  68.0e-9, 52.3e3, 1580.0, 360.0e3,  34.8e3, 562.0, 130.0e3 },
    {  47.0e-9, 51.1e3, 1540.0, 340.0e3,  34.0e3, 536.0, 124.0e3 },
    {  33.0e-9, 48.7e3, 1430.0, 324.0e3,  30.9e3, 464.0, 118.0e3 },
    {  22.0e-9, 47.5e3, 1430.0, 324.0e3,  31.6e3, 464.0, 118.0e3 },
    {  15.0e-9, 47.5e3, 1400.0, 316.0e3,  30.9e3, 442.0, 115.0e3 },
    {  10.0e-9, 47.5e3, 1400.0, 309.0e3,  30.9e3, 442.0, 115.0e3 },
    {   6.8e-9, 47.5e3, 1400.0, 309.0e3,  30.9e3, 442.0, 113.0e3 },
};
constexpr double kSwitchOhms = 500.0;               // of an analogue switch at 10 V; not on the drawing
constexpr double kShiftShunt = 1820.0, kShiftFeedback = 267.0e3;
// The first band's shift switch is taken as a better one; see bandTable in the specification.
constexpr double kFirstShiftSwitch = 85.0;

// `mids` and `shift` from 0 to 1. The nodes solved by hand:
//   H (s) = -(s / (Ri C)) / (s^2 + 2 s / (Rf C) + 1 / (C^2 Rf (Ri || Rs)))
inline Shape bellShape (int band, double mids, double shift) noexcept
{
    const BellParts& p = kBellParts[band];
    const auto beside = [mids] (double ohms) { return ohms > 0.0 ? mids / (ohms + kSwitchOhms) : 0.0; };
    const double gi = 1.0 / p.input + beside (p.midsInput);
    const double gs = 1.0 / p.shunt + beside (p.midsShunt) + shift / (kShiftShunt + (band == 0 ? kFirstShiftSwitch : kSwitchOhms));
    const double gf = 1.0 / p.feedback + beside (p.midsFeedback) + shift / (kShiftFeedback + kSwitchOhms);
    return { std::sqrt (gf * (gi + gs)) / (2.0 * kPi * p.farads), 0.5 * std::sqrt ((gi + gs) / gf), 0.0, -0.5 * gi / gf, 0.0, 0.0 };
}

// The Bass voicing has a one-pole low-pass instead of the first band: 21.5 k in, 51.1 k
// and 47 nF across the op-amp. The shift moves its corner from 66 to 92 Hz; the resistor
// that does so is not in the parts list and was worked out from those two numbers.
struct LowBand { double hz, gain; };
inline LowBand lowBand (double shift) noexcept
{
    const double gf = 1.0 / 51.1e3 + shift / 131.5e3;
    return { gf / (2.0 * kPi * 47.0e-9), -1.0 / (21.5e3 * gf) };
}

// Level stage: 4.75 k and 47.5 ohm in front of a transistor pair. What goes in at one
// volt comes out at one volt when the slider is up; past 1.5 V it bends.
constexpr double kPairVolts = 2.0 * kVt * (4750.0 + 47.5) / 47.5;
} // namespace mr::filter
