#pragma once
// The valve reverb box of 1963, part by part. Three pieces, cut where hardly any
// current flows back:
//
//   FirstStage    input triode, up to the joint of its two plate resistors
//   SecondStage   coupling, Dwell, second triode, coupling into the output valve
//   PowerStage    output pentode, transformer and the drive coil of the tank
//   Recovery      triode behind the pickup coil, Tone, Mixer, dry follower
//
// Every piece is written down as a netlist for the shared circuit solver, except the
// output stage: that solver has neither a pentode nor a transformer, so it has a small
// one of its own. What runs is a faster way to the same answer, and the tests hold it
// against the netlists. In both driver stages everything follows from one voltage of
// the valve, so one unknown is solved for instead of a matrix. The two triodes of the
// last piece see millivolts, or a few volts out of a hundred, and run as the linear
// sources they are there, with amplification and resistance taken from the netlist at
// rest.

#include "../../core/Circuit.h"
#include "../../core/Dsp.h"

namespace mr::reverb::brown
{
// 12AT7 and 7025 as Koren models. The 12AT7 is fitted to its data sheet (250 V, -2 V:
// 10 mA, 5.5 mA/V, 10.9 kohm; 100 V, -1 V: 3.7 mA, 4 mA/V, 15 kohm) and to the small
// currents that follow from the voltages printed on the schematic.
inline circuit::TriodeModel driverTriode() noexcept   { return { 76.0, 1.0, 307.7, 277.3, 4500.0, 6.0e-4 }; }
inline circuit::TriodeModel recoveryTriode() noexcept { return { 100.0, 1.4, 1060.0, 600.0, 300.0, 6.0e-4 }; }

void buildFirstStage (circuit::Circuit&);
// The first stage solved for its plate current. Gives the change of the joint's voltage.
class FirstStage
{
public:
    bool prepare (double fs);
    void reset() noexcept;
    double process (double grid) noexcept;
    double cathodeVolts() const noexcept { return idleCathode_; }
    double plateVolts() const noexcept   { return idlePlate_; }
    long long failures() const noexcept  { return failures_; }
private:
    double gCathode_ = 0.0, gBranch_ = 0.0, gCoupling_ = 0.0;     // capacitor, coupling branch, its capacitor
    double cathode_ = 0.0, coupling_ = 0.0, current_ = 0.0, before_ = 0.0; // history currents and the last two plate currents
    double idleCurrent_ = 0.0, idleCathode_ = 0.0, idlePlate_ = 0.0, idleJoint_ = 0.0;
    long long failures_ = 0;
};
int  buildSecondStage (circuit::Circuit&);                      // returns the Dwell pot
// The second stage, from the change of the joint's voltage to the grid of the output
// valve, solved for the voltage between grid and cathode.
class SecondStage
{
public:
    bool prepare (double fs);
    void reset() noexcept;
    void dwell (double position) noexcept;                        // 0 to 1, linear
    double process (double joint) noexcept;
    double cathodeVolts() const noexcept { return idleCathode_; }
    double plateVolts() const noexcept   { return idlePlate_; }
    long long failures() const noexcept  { return failures_; }
private:
    double gFirst_ = 0.0, gSecond_ = 0.0, gIn_ = 0.0, gOut_ = 0.0, rGrid_ = 0.0, position_ = 0.5; // couplings, branches, source of the grid
    double first_ = 0.0, second_ = 0.0, bias_ = 0.0, before_ = 0.0, diode_ = 0.0;                 // history currents, last two answers
    double idleBias_ = 0.0, idleCathode_ = 0.0, idlePlate_ = 0.0;
    long long failures_ = 0;
};
struct RecoveryPots { int tone = 0, mixer = 0; };
RecoveryPots buildRecovery (circuit::Circuit&);                 // the whole netlist; inputs: pickup coil, dry sound

// A valve around its operating point: amplification, plate resistance.
struct SmallSignal { double mu = 0.0, rp = 0.0; };
SmallSignal smallSignal (const circuit::TriodeModel&, double gridCathode, double plateCathode) noexcept;
// The same netlist with the valves as linear sources. Its inputs want the pickup
// voltage times `wetGain` and the dry sound times `dryGain`.
struct Recovery { circuit::Circuit circuit; RecoveryPots pots; double wetGain = 0.0, dryGain = 0.0; };
bool buildLinearRecovery (Recovery&, double fs);

// 6K6GT in class A, cathode resistor with its capacitor, screen on the supply, and a
// single-ended transformer into the 8 ohm coil of the tank.
class PowerStage
{
public:
    struct Currents { double plate, screen; };
    // Koren's pentode, fitted to the data sheet: 250 V, -18 V gives 32 mA, 2.3 mA/V and
    // about 90 kohm, 315 V, -21 V on a 250 V screen gives 25.5 mA and 2.1 mA/V.
    static Currents pentode (double gridCathode, double plateCathode, double screenCathode) noexcept;
    // The same with its slopes against the three voltages.
    struct Slopes { Currents at; double plateG, plateP, plateS, screenG, screenP, screenS; };
    static Slopes slopes (double gridCathode, double plateCathode, double screenCathode) noexcept;

    void prepare (double fs) noexcept;
    void reset() noexcept;
    // Grid voltage in, current through the coil of the tank in amperes out.
    double process (double grid) noexcept;

    double cathodeVolts() const noexcept { return idleCathode_; }
    double plateVolts() const noexcept   { return idlePlate_; }
    double plateCurrent() const noexcept { return idleCurrent_; }
    long long failures() const noexcept  { return failures_; }

    static constexpr double kSupply = 295.0, kCathode = 1000.0, kCathodeCap = 25.0e-6;
    static constexpr double kTurns = 30.6;                       // sqrt (7500 / 8)
    static constexpr double kWinding = 417.0;                    // 10 V between supply and plate at 24 mA
    static constexpr double kPrimary = 15.0, kLeakage = 0.15;    // henries, our choice: not published
    static constexpr double kIron = 75.0e3;                      // losses of the core, our choice
    static constexpr double kCoilOhms = 0.81, kCoilHenries = 1.27e-3;

private:
    double fs_ = 96000.0;
    double gMain_ = 0.0, gLoad_ = 0.0, rLoad_ = 0.0, gCap_ = 0.0;
    double main_ = 0.0, load_ = 0.0, cap_ = 0.0;                 // history currents of the trapezoidal rule
    double cathode_ = 25.0, plate_ = 285.0, cathodeBefore_ = 25.0, plateBefore_ = 285.0;
    double idleMain_ = 0.0, idleCap_ = 0.0, idleCathode_ = 0.0, idlePlate_ = 0.0, idleCurrent_ = 0.0;
    long long failures_ = 0;
};
} // namespace mr::reverb::brown
