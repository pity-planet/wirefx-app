#pragma once
// Values of the two FET limiters, mono and stereo, as one table each. The parts
// that are not on a drawing are named as such.

#include "FetLoop.h"

namespace mr::dynamics
{
struct FetUnit
{
    double inputPot, series;                      // Input pot and the resistor in front of the FET
    double idss, pinch, load, gateShare, tap, gain, forward, high, low;
    double controlGain, controlBalance, controlLimit;
    Junction junction;
    double memory, attackPot, attackStop, kick;   // attackStop: resistor that is always there
    double rest;                                  // control voltage without signal, relative to the gate lift
    double idleDb;                                // reduction at rest that the Q-bias trimmer is set for
    double gateFeed, gateBlock, gateBleed, gateLift;
    double couple, feed;
    double lineGain, lineLimit;                   // output pot to output terminals
    // What the closed loop leaves out, chosen for the level of a guitar.
    double residue, residueLevel;                 // third harmonic the gate feedback does not cancel, and its level at the preamp
    double lean;                                  // second harmonic of a single-ended output stage: this times peak over limit, halved. 0: push-pull
    double coreLevel, coreShare, coreStanding;    // output transformer, see Iron.h
    double air, airHz;                            // the forward top of the lightly loaded transformer
    double floorHz, floorDb;                      // what the coupling leaves of the bass
    double trim;                                  // keeps the loudness of the unit without all this
    double openHz, openDb;                        // the middle: forward or stepping back
};

// Mono unit with discrete amplifiers.
//   preamp        1 + (R21 + R15 + R16) / (R13 + R14), the trimmer R16 where the FET bends least
//   gate share    half of the feedback node, (1 + (R15 + R16) / (R13 + R14)) / 2: three quarters
//   control amp   -9.7 from Q12 with R62, R63, R68 and the divider R64 / R65; the second output,
//                 inverted by Q14, is 9.5 % smaller. From the operating points of the drawing
//   FET           a selected 2N5457: pinch-off inside the range of the Q-bias trimmer, which
//                 ends at -1.17 V, and a current near the small end of the data sheet's 1 to
//                 5 mA, with which the ratios come out near their labels
//   Q-bias        set as the manual says: the output falls by 1 dB
//   line amp      with its transformer brought to the published total of 45 dB
inline FetUnit monoFetUnit() noexcept
{
    FetUnit u {};
    u.inputPot = 10.0e3; u.series = 27.0e3;
    u.idss = 1.5e-3; u.pinch = -1.1; u.load = 1.0 / 560.0e3;
    u.gain = 1.0 + (7500.0 + 150.0 + 30.0) / 360.0; u.gateShare = 0.5 * (1.0 + 180.0 / 360.0); u.tap = 90.0; u.forward = 0.0;
    u.high = 13.0; u.low = -9.6;                                   // Q3's collector between saturation and 25.8 V
    u.controlGain = 9.7; u.controlBalance = 0.905; u.controlLimit = 12.5;
    u.junction = { 1.0e-13, kVt };
    u.memory = 0.22e-6; u.attackPot = 25.0e3; u.attackStop = 470.0; u.kick = 22.0e-9;
    u.rest = 0.0; u.idleDb = 1.0;                                  // rest is found from the trimmer's 1 dB
    u.gateFeed = 4.4e6; u.gateBlock = 0.22e-6; u.gateBleed = 0.0; u.gateLift = 0.0;
    u.couple = 6.8e-6; u.feed = 47.0e3;
    u.lineGain = 9.38; u.lineLimit = 17.4;                         // +24 dBm
    // Three units on a bench, 1 kHz: 0.15 to 0.53 % at +16 dBu without limiting, 6 to 8 % at +26 dBu, and at 7 dB
    // of reduction with 20:1 and both times fastest a third harmonic of -50 to -58 dB. A 50 Hz tone shows nothing
    // of the transformer, and the response is printed as 20 Hz to 20 kHz within 1 dB: nothing is tilted here.
    u.residue = 0.02; u.residueLevel = 1.0; u.lean = 0.012;
    u.coreLevel = 2.0; u.coreShare = 0.0015; u.coreStanding = 0.3; u.air = 0.0; u.airHz = 3000.0; u.floorHz = 170.0; u.floorDb = 0.0; u.openHz = 1500.0; u.openDb = 0.0; u.trim = 1.0;
    return u;
}
// Share of the preamp output at the switch, and of the way from the resting
// voltage to -10 V: ratios 4, 8, 12, 20 and all four buttons.
inline double monoTap (int ratio) noexcept    { constexpr double t[5] { 47.0 / 283.0, 103.0 / 283.0, 159.0 / 283.0, 227.0 / 283.0, 47.0 / 103.0 }; return t[std::clamp (ratio, 0, 4)]; }
inline double monoLadder (int ratio) noexcept { constexpr double t[5] { 150.0 / 4880.0, 620.0 / 4880.0, 1180.0 / 4880.0, 2680.0 / 4880.0, 150.0 / 2350.0 }; return t[std::clamp (ratio, 0, 4)]; }
// Release: 5M track whose wiper meets 270k. 1 is the fast end.
inline double monoRelease (double position) noexcept { const double low = 5.0e6 * position + 1.0; return 5.0e6 * (1.0 - position) + low * 270.0e3 / (low + 270.0e3); }

// Stereo unit with op-amps on +-18 V.
//   preamp        1 + (R7 + R8) / (R9 + R10), with R5 feeding a little input forward
//   side chain    inverter with RN3 over R31 (and R32, R33 or R34), full wave, minus a current
//   FET           nominal, inside the data sheet of the 2N5564 family; the current factor is the
//                 one that reproduces the compression curves printed in the manual
//   Q-bias        lifts the source; set as the manual says: the output falls by 3 dB
//   line amp      17 dB, and a transformer that brings the total to the published 45 dB
inline FetUnit stereoFetUnit() noexcept
{
    FetUnit u {};
    u.inputPot = 1.0e3; u.series = 4.7e3;
    u.idss = 13.0e-3; u.pinch = -1.2; u.load = 1.0 / 100.0e3;
    u.gain = 1.0 + (1300.0 + 30.1) / 60.2; u.gateShare = 0.75; u.tap = 15.05; u.forward = 1330.1 / 2200.0;
    u.high = 16.5; u.low = -16.5;
    u.controlGain = 1.0; u.controlBalance = 1.0; u.controlLimit = 16.5;
    u.junction = { 5.0e-15, kVt };
    u.memory = 1.0e-6; u.attackPot = 25.0e3; u.attackStop = 68.0; u.kick = 0.0;
    u.rest = 0.0; u.idleDb = 3.0;
    u.gateFeed = 2.0e6; u.gateBlock = 22.0e-6; u.gateBleed = 1.0 / 220.0e3; u.gateLift = 0.0;
    u.couple = 0.0; u.feed = 0.0;
    u.lineGain = (1.0 + 91.0 / 15.0) * 1.60; u.lineLimit = 16.5 * 1.60;
    u.residue = 0.065; u.residueLevel = 1.0; u.lean = 0.0;
    u.coreLevel = 1.6; u.coreShare = 0.13; u.coreStanding = 0.0; u.air = 0.58; u.airHz = 3200.0; u.floorHz = 160.0; u.floorDb = -3.0; u.openHz = 700.0; u.openDb = -2.2; u.trim = 1.31;
    return u;
}
inline double parallel (double a, double b) noexcept { return a * b / (a + b); }
inline double stereoGain (int ratio) noexcept
{
    constexpr double add[4] { 0.0, 4.7e3, 2.7e3, 1.3e3 };
    return 4.7e3 / (ratio <= 0 ? 6.2e3 : parallel (6.2e3, add[std::min (ratio, 3)]));
}
// Volts taken from the rectified signal: R38 from +18 V, R39 from the ladder R35, R36, R37,
// which both channels share. The currents flow into a node at the drop of the compensation
// diode CR10, 0.52 V at 0.17 mA.
constexpr double kStereoDiode = 0.52;
inline double stereoOffset (int ratio, double node = kStereoDiode) noexcept
{
    const double base = (18.0 - node) / 270.0e3 * 4.7e3;
    if (ratio <= 0) return base;
    if (ratio >= 3) return base + (18.0 - node) / 18.0e3 * 4.7e3;
    const double low = ratio == 1 ? 910.0 : 1470.0, total = 2970.0;
    return base + (18.0 * low / total - node) / (18.0e3 + 2.0 * parallel (low, total - low)) * 4.7e3;
}
inline double stereoRelease (double position) noexcept { return 5.0e6 * (1.0 - position) + 47.0e3; }
} // namespace mr::dynamics
