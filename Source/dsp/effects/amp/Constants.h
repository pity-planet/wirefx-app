#pragma once
// Numbers shared by the operating point solver and the running network.

namespace mr::amp
{
// Weight of the new sample in every integration step. One half would be the trapezoidal
// rule, whose ringing at half the sample rate never dies; this much more damps it.
constexpr double kTheta = 0.52, kRest = 1.0 - kTheta;
constexpr double kLeak = 1.0e-12;                    // siemens from every node to ground
constexpr double kThermal = 0.02585;
constexpr double kDiodeLeak = 1.0e-9;                // siemens across a diode: a few nanoamperes at most, like a real one
constexpr double kEndStop = 1.0;                     // ohms left at the end of a track

// Operational amplifier: gain at DC, bandwidth, and how hard the rails are.
constexpr double kOpenLoop = 2.0e5, kBandwidth = 2.0 * 3.14159265358979 * 3.0e6, kRailSlope = 100.0, kRailKnee = 0.05;
// Zener pair: drop of the forward diode, knee, and a slope resistance of 20 ohm.
constexpr double kZenerDrop = 0.7, kZenerKnee = 0.1, kZenerSlope = 0.05;

// A change of a tube's steepness counts against this gain at least, see Cluster::floorAt.
constexpr double kGainFloor = 5.0;

void jfetCurrent (double vgs, double vds, double beta, double pinch, double& i, double& gm, double& gd) noexcept;
} // namespace mr::amp
