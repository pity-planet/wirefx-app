#pragma once
// The solved parts of the two octave dividers, with their component values. The
// blocks join them with logic; the tests compare each part with its transfer
// function worked out by hand.
//
// Every netlist can be given to either solver: SmallNet runs in the blocks, the core's
// Circuit checks it in the tests. Voltages count from the reference of the circuit.

#include "SmallNet.h"

namespace mr { class Effect; }

namespace mr::pitch::parts
{
// Samples in all parts of one of the two blocks for which the solver found no answer.
long long failures (const Effect&) noexcept;

constexpr double kOpen = 1.0e9;                                 // a JFET that is off

// A switch is thrown between two samples. In the sample after that the multiplier gets
// the mean of its two gains, weighted by the time each was there: that is what keeps the
// edge where it belongs. This is the resistance of the switch that gives this mean when
// the wave reaches it through `series` and `shunt` lies across it; `old` is 0 to 1.
double between (double from, double to, double old, double series, double shunt) noexcept;

// --- pitch.stair-sub -------------------------------------------------------------------
constexpr double kStairReference = 9.0 * 5.6 / 10.3;            // R46, R39: 4.893 V
constexpr double kStairSwitch = 600.0;                          // 2SK30A at a little below zero volts
template <typename N> void stairFront (N&);                     // input network and gain stage
template <typename N> void stairDetector (N&);                  // filter; outputs the nodes S and M
template <typename N> int stairOctave (N&, int octave);         // clamp, multiplier, low-pass; returns the switch
template <typename N> void stairMixer (N&, int pots[3]);        // direct, octave 1, octave 2 in; one out

// --- pitch.lockstep -----------------------------------------------------------------------
constexpr double kLockSupply = 12.0;                            // either way
constexpr double kLockSwitch = 500.0 + 4.7e3;                   // the JFET with R63
template <typename N> void lockFront (N&);
template <typename N> void lockClamp (N&);
template <typename N> void lockHolder (N&);                     // held peak, its jumps, its average
template <typename N> int lockMultiplier (N&);                  // multiplier and both filters; returns the switch
// Octave up. Its supply lies behind 2.2k (R27) and carries about 1 mA: 9.8 V are left.
constexpr double kSplitSupply = 9.8;
struct SplitWave { double emitter, collector; };
template <typename N> void lockBase (N&);
SplitWave lockTransistor (double base) noexcept;                // changes against the resting point, volts
template <typename N> void lockRectifier (N&);                  // emitter and collector in
template <typename N> void lockMixer (N&, int& tone, int& mix); // clean, filter 1, filter 2, ringer in; out, bass only
} // namespace mr::pitch::parts
