#pragma once
// Constants of every semiconductor the drive family uses, by the type written in
// the netlists. General data-sheet figures; fitted ones say so. The germanium
// types vary widely from one transistor to the next.

#include <string_view>

namespace mr::drive::parts
{
struct OpAmp    { std::string_view name; double dcGain, gbw, slew; };           // Hz, V/s
struct Diode    { std::string_view name; double is, n; };                       // i = is (exp (v / (n Vt)) - 1)
struct Bipolar  { std::string_view name; double is, bf, br; bool pnp; double leakage; bool darlington; };
struct Jfet     { std::string_view name; double idss, vp, lambda; };
struct Mosfet   { std::string_view name; double k, vt, lambda, bodyIs, bodyN; }; // id = k / 2 (vgs - vt)^2
struct Inverter { std::string_view name; double kn, vtn, kp, vtp, lambda; };
struct Triode   { std::string_view name; double mu, ex, kg1, kp, kvb, grid; };   // Koren
struct Coil     { std::string_view name; double ratioHalf, rHalf, rSecondary, lSecondary; }; // of one half of the primary

inline constexpr OpAmp kOpAmps[]
{
    { "TL072", 2e5, 3e6, 1.3e7 },
    { "TL074", 2e5, 3e6, 1.3e7 },
    { "TL082", 2e5, 3e6, 1.3e7 },
    { "JRC4558", 1e5, 3e6, 1e6 },
    { "JRC4580", 3e5, 1.5e7, 5e6 },
    { "M5218", 3e5, 7e6, 2.2e6 },
    { "BA728", 1e5, 1e6, 5e5 },
    { "TA7136", 1e5, 3e6, 1.5e6 },
    { "RC3403", 2e5, 1e6, 6e5 },
    { "LM308", 3e5, 1e6, 3e5 },
    { "LM741", 2e5, 1e6, 5e5 },
    { "LM1458", 1.6e5, 1e6, 5e5 },
    { "MC33178", 2e5, 5e6, 2e6 },
    { "TLC2262", 1e5, 7.3e5, 5.5e5 },
    { "TLC2264", 1e5, 7.3e5, 5.5e5 },
    { "UPC4570", 3e5, 1.5e7, 7e6 },
    { "LM833", 3e5, 1.5e7, 7e6 },
    { "NJM4565", 2e5, 1e7, 4e6 },
    { "AD712", 2e5, 4e6, 2e7 },
    { "TL071", 2e5, 3e6, 1.3e7 },
    { "LM833", 3e5, 1.5e7, 7e6 },
    { "OPA2134", 1e6, 8e6, 2e7 },
    { "OP275", 2e5, 9e6, 2.2e7 },
    { "CA3260", 3.2e5, 4e6, 1e7 },
    { "NE5532", 1e5, 1e7, 9e6 },
    { "LF347", 1e5, 4e6, 1.3e7 },
    { "LF353", 1e5, 4e6, 1.3e7 },
    { "LM386", 2e5, 6e6, 2e6 },       // a small power amplifier: 300 kHz at a gain of 20, as its data sheet says; the slew rate is a guess
};

// MA856: fitted to 0.82 V at 5 mA. Germanium: fitted to 0.35 V at 5 mA.
inline constexpr Diode kDiodes[]
{
    { "1N4148", 2.52e-9, 1.752 },
    { "1N914", 2.52e-9, 1.752 },
    { "1S2473", 2.52e-9, 1.752 },
    { "1S1588", 2.52e-9, 1.752 },
    { "1SS133", 2.52e-9, 1.752 },
    { "MA856", 2.8e-10, 1.9 },
    { "1N34A", 2e-7, 1.35 },
    { "1N270", 2e-7, 1.35 },
    { "1SS188FM", 2e-7, 1.35 },
    { "1N456", 1e-9, 1.85 },
    { "BAT41", 1e-7, 1.03 },
    { "LEDRED", 2.8e-19, 1.9 },
    { "LEDBLUE", 6.3e-17, 3.5 },       // fitted to 2.75 V at 1 mA
    { "1N4007", 7.0e-9, 1.81 },
    { "2N7000BODY", 1.6e-14, 1.0 },   // the diode between source and drain, as in the table of the MOSFETs
    { "1N916", 2.52e-9, 1.752 },
};

// Two back to back, as one part: i = 2 is sinh (v / (n Vt)).
inline constexpr Diode kZeners[]
{
    { "BZB984C3V3", 1.7e-8, 12.2 },
    { "1N4678", 2.7e-9, 9.25 },
};

// A Darlington is two equal transistors. Its gain falls at small currents; this resistor
// from the inner base to the emitter stands for that. An assumption, like in the calculation
// that the numbers of the specification come from.
inline constexpr double kDarlingtonLeak = 1.0e6;

inline constexpr Bipolar kBipolars[]
{
    { "2SC2240", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC1815BL", 1e-14, 500.0, 3.0, false, 0.0, false },
    { "2SC2458", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC2459", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC3378", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC3378GR", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC732", 1e-14, 300.0, 3.0, false, 0.0, false },
    { "2SC2362", 1e-14, 500.0, 3.0, false, 0.0, false },
    { "2SA970", 1e-14, 300.0, 3.0, true, 0.0, false },
    { "2SA1335", 1e-14, 300.0, 3.0, true, 0.0, false },
    { "2SA1335GR", 1e-14, 300.0, 3.0, true, 0.0, false },
    { "2SA1049", 1e-14, 300.0, 3.0, true, 0.0, false },
    { "2N3904", 7e-15, 200.0, 3.0, false, 0.0, false },
    { "2N5089", 6e-15, 600.0, 3.0, false, 0.0, false },
    { "2N5087", 6e-15, 400.0, 3.0, true, 0.0, false },
    { "2N5088", 6e-15, 450.0, 3.0, false, 0.0, false },
    { "MPSA18", 6e-15, 800.0, 3.0, false, 0.0, false },
    { "2N3392", 1e-14, 200.0, 3.0, false, 0.0, false },
    { "BC109C", 2e-14, 500.0, 3.0, false, 0.0, false },
    { "BC849C", 2e-14, 500.0, 3.0, false, 0.0, false },
    { "BC169B", 2e-14, 300.0, 3.0, false, 0.0, false },
    { "2N5306", 1e-14, 130.0, 3.0, false, 0.0, true },
    { "2N5308", 1e-14, 110.0, 3.0, false, 0.0, true },
    { "MPSA13", 1e-14, 110.0, 3.0, false, 0.0, true },
    { "MPSA14", 1e-14, 140.0, 3.0, false, 0.0, true },
    { "OC44", 1e-6, 80.0, 5.0, true, 1e-6, false },
    { "2N2614", 1e-6, 120.0, 5.0, true, 2e-6, false },
    { "BC184C", 2e-14, 450.0, 3.0, false, 0.0, false },
    { "BDY61", 2e-12, 80.0, 3.0, false, 0.0, false },    // a power transistor: about 0.63 V at 70 mA
};

inline constexpr Jfet kJfets[]
{
    { "J201", 6e-4, -0.8, 0.01 },
    { "2xJ201LOW", 5.2e-4, -0.5, 0.01 }, // two in parallel, from the low end of the range: on 22k and 1k they rest at half of 9 V
    { "2N5457", 0.003, -1.8, 0.01 },
    { "2N5458", 0.006, -2.9, 0.01 },
    { "PF5102", 0.01, -1.1, 0.01 },
    { "BC264D", 0.009, -2.8, 0.01 },
    { "2SK117GR", 0.0045, -0.6, 0.01 },
    { "2SK184GR", 0.0045, -0.6, 0.01 },
    { "2SK30AY", 0.002, -1.6, 0.01 },
    { "J113", 0.012, -1.6, 0.01 },
};

inline constexpr Mosfet kMosfets[]
{
    { "2N7000", 0.2, 2.1, 0.01, 1.6e-14, 1.0 },
    { "BS170", 0.2, 2.1, 0.01, 1.6e-14, 1.0 },
};

// Fitted to the drive currents and transfer curves of the data sheet.
inline constexpr Inverter kInverters[]
{
    { "CD4049UB", 0.0044, 2.0, 0.0012, 1.5, 0.03 },
};

inline constexpr Triode kTriodes[]
{
    { "12AX7", 100.0, 1.4, 1060.0, 600.0, 300.0, 6e-4 },
};

inline constexpr Coil kCoils[]
{
    { "42TM018", 0.5, 500.0, 1000.0, 5.3 },
    { "LO1166", 0.2941, 6.0, 40.0, 2.9 }, // 1+1 to 1.7+1.7, all in series; 1 H seen from the front is a guess
};

template <typename Part, size_t N>
constexpr const Part* find (const Part (&table)[N], std::string_view name) noexcept
{
    for (const auto& p : table) if (p.name == name) return &p;
    return nullptr;
}
} // namespace mr::drive::parts
