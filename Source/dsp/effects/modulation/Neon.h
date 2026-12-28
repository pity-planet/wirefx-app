#pragma once
// Oscillator, driver and neon lamp of the combo amplifiers' tremolo.

#include <array>
#include <cstddef>

namespace mr::modulation
{
// One cycle of light for both ends of the speed pot, solved from the netlist. The
// lamp is a diode behind 60 V. The first call takes a few hundredths of a second.
struct NeonCycle
{
    static constexpr int kPoints = 256;
    std::array<std::array<double, kPoints + 1>, 2> milliamps {};
    // Mean voltages, to be compared with those on the factory schematic.
    struct Volts { double plate = 0.0, cathode = 0.0, driverPlate = 0.0, driverCathode = 0.0; };
    std::array<Volts, 2> volts {};
    std::array<double, 2> hertz {};            // of the solved oscillator; the block uses the ladder's phase

    double at (double phase, double position) const noexcept
    {
        const double x = phase * kPoints; const std::size_t i = (std::size_t) x; const double f = x - (double) i;
        const auto read = [&] (const auto& t) { return t[i] + f * (t[i + 1] - t[i]); };
        return read (milliamps[0]) + position * (read (milliamps[1]) - read (milliamps[0]));
    }
};
const NeonCycle& neonCycle();
} // namespace mr::modulation
