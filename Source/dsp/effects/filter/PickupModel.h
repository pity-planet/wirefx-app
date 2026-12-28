#pragma once
// Magnetic pickups with the controls and the cable behind them. A coil with its
// resistance in series, loaded by a capacitance and a resistance, is a second-order
// low-pass, so the change from one pickup to another is a single section: the zeros
// remove the resonance that is there, the poles put in the one that is wanted.
//
// Inductances are measurements by a pickup specialist (published by GITEC). Capacitance,
// resistance and load are ordinary values, not those of one instrument.

#include "Sections.h"

namespace mr::filter::voicing
{
struct Pickup
{
    double henry, ohm;
    double farad;                               // winding and cable
    double load;                                // everything to ground, in parallel; the tone capacitor is a short up here

    double hz() const noexcept { return std::sqrt ((1.0 + ohm / load) / (henry * farad)) / (2.0 * kPi); }
    double q() const noexcept  { return std::sqrt (henry * farad * (1.0 + ohm / load)) / (ohm * farad + henry / load); }
    double peakHz() const noexcept { return hz() * std::sqrt (1.0 - 0.5 / (q() * q())); }
};

namespace pickups
{
constexpr double kCable = 500.0e-12, kInput = 1.0e6;
constexpr double loadOf (double volume, double tone) noexcept { return 1.0 / (1.0 / volume + 1.0 / tone + 1.0 / kInput); }

constexpr Pickup single    { 2.2, 6000.0, 110.0e-12 + kCable, loadOf (250.0e3, 250.0e3) };
constexpr Pickup humbucker { 4.2, 7800.0, 120.0e-12 + kCable, loadOf (500.0e3, 500.0e3) };
constexpr Pickup halfTone  { 1.1, 3000.0, 220.0e-12 + kCable, loadOf (250.0e3, 125.0e3) };  // two single coils in parallel
constexpr Pickup bassSingle    { 3.6,  8000.0, 130.0e-12 + kCable, loadOf (250.0e3, 250.0e3) };
constexpr Pickup bassHumbucker { 6.0, 10500.0, 150.0e-12 + kCable, loadOf (250.0e3, 250.0e3) };
constexpr Pickup bassActive    { 3.6,  8000.0, 130.0e-12 + 60.0e-12, 250.0e3 };             // the same coil into a buffer on board
}

// From one pickup to another, unity at low frequencies.
inline Shape change (const Pickup& from, const Pickup& to) noexcept
{
    const double r = to.hz() / from.hz();
    return { to.hz(), to.q(), 1.0, r * to.q() / from.q(), r * r, 0.0 };
}
// Takes the resonance out and carries on upwards by 12 dB at most.
inline Shape flatten (const Pickup& from) noexcept
{
    constexpr double q = 0.7071;
    return { 2.0 * from.hz(), q, 1.0, 2.0 * q / from.q(), 4.0, 0.0 };
}
// A second section that takes the tip off a change that rises above `db`; flat for one
// that does not. Narrow, so that the flanks of the resonance stay where they are.
inline Shape trim (const Shape& s, double db) noexcept
{
    double top = 0.0, at = 1000.0;
    for (double hz = 200.0; hz < 24000.0; hz *= 1.005) if (const double g = std::abs (responseOf (s, hz)); g > top) { top = g; at = hz; }
    const double over = dsp::gainToDb (top) - db;
    return over <= 0.0 ? flat() : bell (at, 3.0, -1.1 * over);
}
} // namespace mr::filter::voicing
