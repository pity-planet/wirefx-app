// Fender Deluxe Reverb and Twin Reverb, both AB763, whole: the Normal and the Vibrato channel, the reverb with its driver and recovery tubes,
// and the vibrato with its oscillator, neon lamp and photocell, from the makers' schematics ("Deluxe Reverb-Amp AB763", "Twin
// Reverb-Amp AB763", second drawing in the copy that was read; voltages as printed there).
//
// The two are sisters: the makers drew one preamplifier for both. What the larger one has of its own: middle dials and bright switches where
// the smaller one has 6.8k and a fixed 47 pF, four 6L6GC on 460 V behind silicon where the other has two 6V6 behind a GZ34, a stiffer
// chain of filters, 100 ohm instead of 47 at the foot of the feedback, a 4 ohm load. Tank, oscillator and photocell are the same parts.
//
//   * The channel that is not plugged in still loads the one that is: its share of the common cathode and its mixing resistor stay.
//   * The recovery tube V4A is in the list. It shares its cathode with the stage that mixes dry and wet, so both lean on each other.
//   * The photocell stands across the Intensity dial, behind the last stage of the channel and in front of the phase inverter: LaneSweep.h.
// Ours: the output transformers, the resistance behind the rectifiers, how loud the springs come back (the drawing names no levels), the
// lamp and the photocell, whose makers give no curves.
#include "LaneSweep.h"

namespace mr::amp::lane
{
namespace
{
constexpr unsigned normal = 1, vibrato = 2;

namespace small
{
enum { channel, volume1, treble1, bass1, volume2, treble2, bass2, reverbDial, speed, intensity, vibratoPedal, reverbPedal, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown };
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Vibrato" },
    { "volume1", "Normal Volume", Unit::none, 3.6f }, { "treble1", "Normal Treble", Unit::none, 6.0f }, { "bass1", "Normal Bass", Unit::none, 4.0f },
    { "volume2", "Vibrato Volume", Unit::none, 3.6f }, { "treble2", "Vibrato Treble", Unit::none, 6.0f }, { "bass2", "Vibrato Bass", Unit::none, 4.0f },
    { "reverb", "Reverb", Unit::none, 2.5f }, { "speed", "Speed", Unit::none, 5.0f }, { "intensity", "Intensity", Unit::none, 0.0f },
    { "vibratoPedal", "Vibrato pedal", Unit::choice, 1.0f, "Off|On" }, { "reverbPedal", "Reverb pedal", Unit::choice, 1.0f, "Off|On" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "N|V" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel]; }

// Both halves of the 12AT7 side by side on 22k to 8 ohm: each half by itself sees twice of everything. Springs of 33 and 41 ms, "long".
const Tank kTank { "rd", "rvg", reverbDial, 1.0, 40.0, { "12AT7", 415.0, 2000.0, 45e3, 4400.0 }, 2000.0, { { 0.0330, 4100.0 }, { 0.0410, 4500.0 } }, 2, 3.2, 0.95, 0.7, 0.00025, { nullptr, 0.0, 0.0, 0.0, 0.0 } };
std::unique_ptr<Sweep> make() { return makeLampSweep ({ 415.0, -55.0, speed, vibratoPedal }); }
const Shake kShake { make, { nullptr, nullptr }, "w", "cell", 4500.0, intensity };

const Part kParts[] = {
    V ("HT", "B1", 420.0), C ("PS.C0", "B1", "0", 32e-6), L ("PS.TR2", "B1", "B2", 4.0, 100.0), C ("PS.CB", "B2", "0", 16e-6), R ("PS.RC", "B2", "B3", 10e3), C ("PS.CC", "B3", "0", 16e-6), R ("PS.RD", "B3", "B4", 10e3), C ("PS.CD", "B4", "0", 16e-6),
    // What draws current and is not in the list: the driver of the springs, the vibrato's tubes, the channel that is not plugged in
    R ("PS.V35", "B2", "0", 69e3), R ("PS.V1", "B4", "0", 165e3).on (way, vibrato), R ("PS.V24", "B4", "0", 82e3).on (way, normal),
    R ("Rin", "in", "0", 1e6), R ("Rs", "in", "g1", 34e3),

    // The first stage and what stands on its plate, once for each channel
    triode ("V1A", "12AX7", "a.p", "g1", "a.k").on (way, normal), triode ("V2A", "12AX7", "a.p", "g1", "a.k").on (way, vibrato), R ("a.Ra", "B4", "a.p", 100e3), R ("a.Rk", "a.k", "0", 1500.0), C ("a.Ck", "a.k", "0", 25e-6),
    C ("t.Ct", "a.p", "t.h", 250e-12), R ("t.Rs", "a.p", "t.x", 100e3), C ("t.Cb", "t.x", "t.l", 100e-9), C ("t.Cm", "t.x", "t.m", 47e-9), R ("t.Rm", "t.m", "0", 6800.0),
    pot ("n.T", "t.l", "t.o", "t.h", 250e3, Law::audio15, treble1).on (way, normal), rheostat ("n.B", "t.l", "t.m", 250e3, Law::audio15, bass1).on (way, normal), pot ("n.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume1).on (way, normal),
    pot ("v.T", "t.l", "t.o", "t.h", 250e3, Law::audio15, treble2).on (way, vibrato), rheostat ("v.B", "t.l", "t.m", 250e3, Law::audio15, bass2).on (way, vibrato), pot ("v.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume2).on (way, vibrato), C ("v.CBR", "t.o", "g2", 47e-12).on (way, vibrato),
    // V1B and V2B share 820 ohm and 25 uF: each has half of it
    triode ("V1B", "12AX7", "b.p", "g2", "b.k").on (way, normal), triode ("V2B", "12AX7", "b.p", "g2", "b.k").on (way, vibrato), R ("b.Ra", "B4", "b.p", 100e3), R ("b.Rk", "b.k", "0", 1640.0), C ("b.Ck", "b.k", "0", 12.5e-6),
    C ("n.C", "b.p", "m1", 47e-9).on (way, normal), R ("n.MIX", "m1", "pi", 220e3).on (way, normal), R ("n.idle", "pi", "0", 241e3).on (way, normal),

    // Vibrato: 3.3M past the reverb, and what comes back joins at the grid of V4B
    C ("v.C", "b.p", "r1", 20e-9).on (way, vibrato), R ("RREV", "r1", "g4", 3.3e6).on (way, vibrato), C ("CREV", "r1", "g4", 10e-12).on (way, vibrato), R ("RG4", "g4", "0", 220e3).on (way, vibrato), C ("CDRV", "r1", "rd", 500e-12).on (way, vibrato), R ("RDRV", "rd", "0", 1e6).on (way, vibrato),
    V ("RV.S", "rvg", 180.0), C ("RV.C", "rvg", "rg", 1e-6).on (way, vibrato), R ("RV.R", "rg", "0", 220e3).on (way, vibrato), R ("RV.P", "rg", "0", 1.0).on (way, vibrato).on (reverbPedal, 1),
    triode ("V4A", "12AX7", "c.p", "rg", "d.k").on (way, vibrato), R ("c.Ra", "B4", "c.p", 100e3).on (way, vibrato), C ("c.C", "c.p", "c.o", 3e-9).on (way, vibrato), pot ("RVB", "0", "c.w", "c.o", 100e3, Law::linear, reverbDial).on (way, vibrato), R ("RG4b", "c.w", "g4", 470e3).on (way, vibrato),
    triode ("V4B", "12AX7", "d.p", "g4", "d.k").on (way, vibrato), R ("d.Ra", "B4", "d.p", 100e3).on (way, vibrato), R ("d.Rk", "d.k", "0", 820.0).on (way, vibrato), C ("d.Ck", "d.k", "0", 25e-6).on (way, vibrato),
    C ("d.C", "d.p", "m2", 100e-9).on (way, vibrato), pot ("INT", "0", "w", "m2", 50e3, Law::reverse15, intensity).on (way, vibrato), V ("LDR.S", "cell", 180.0), R ("LDR", "w", "w1", 4500.0).on (way, vibrato), C ("LDR.C", "w1", "cell", 100e-6).on (way, vibrato),
    R ("v.MIX", "m2", "pi", 220e3).on (way, vibrato), R ("v.idle", "pi", "0", 258e3).on (way, vibrato),

    C ("V6.Ci", "pi~", "V6.g1", 1e-9), R ("V6.Rg1", "V6.g1", "V6.j", 1e6), R ("V6.Rg2", "V6.g2", "V6.j", 1e6), R ("V6.Rk", "V6.k", "V6.j", 470.0), R ("V6.Rt", "V6.j", "fb", 22e3), C ("V6.C2", "V6.g2", "fb", 100e-9),
    triode ("V6A", "12AT7", "V6.a", "V6.g1", "V6.k"), triode ("V6B", "12AT7", "V6.b", "V6.g2", "V6.k"), R ("V6.Ra", "B3", "V6.a", 82e3), R ("V6.Rb", "B3", "V6.b", 100e3),
    C ("OUT.C1", "V6.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("OUT.C2", "V6.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -35.0, -40.0).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 1500.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 1500.0), R ("OUT.Rc1", "B2", "OUT.s1", 470.0), R ("OUT.Rc2", "B2", "OUT.s2", 470.0),
    pentode ("OUT.V1", "6V6", "OUT.p1", "OUT.g1", "0", "OUT.s1"), pentode ("OUT.V2", "6V6", "OUT.p2", "OUT.g2", "0", "OUT.s2"),
    transformer ("OT", "OUT.p1", "B1", "OUT.p2", "spk", 14.361, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0), R ("RFB", "spk", "fb", 820.0), R ("RFG", "fb", "0", 47.0),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

const LaneData kLane { { "amp.black-combo-22", "Black Combo 22", "Fender Deluxe Reverb AB763, both channels, reverb and vibrato",
    "Both channels with their own dials, the tube reverb and the vibrato, solved from the makers' schematic. The springs are a model of waves on two wires of 33 and 41 ms; the tube that drives them is computed along its load line, the one behind them is part of the circuit. The vibrato is a tremolo: its oscillator is solved from its parts and lights a neon lamp, a photocell behind the lamp bleeds the signal at the Intensity dial. Lamp and photocell are typical ones, not measured; how loud the springs come back is ours, as are the output transformer and the resistance of the rectifier. One channel is plugged in at a time. The pedals are the two foot switches; Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 192.4 }, "spk", "pi", 22.0, false, 4, -15.7, 0.9 },
    shown, derive, { way }, &kTank, &kShake };
} // namespace small

namespace large
{
enum { channel, bright1, volume1, treble1, middle1, bass1, bright2, volume2, treble2, middle2, bass2, reverbDial, speed, intensity, vibratoPedal, reverbPedal, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, bright };
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Vibrato" },
    { "bright1", "Normal Bright", Unit::choice, 0.0f, "Off|On" }, { "volume1", "Normal Volume", Unit::none, 3.0f }, { "treble1", "Normal Treble", Unit::none, 6.0f }, { "middle1", "Normal Middle", Unit::none, 5.0f }, { "bass1", "Normal Bass", Unit::none, 4.5f },
    { "bright2", "Vibrato Bright", Unit::choice, 0.0f, "Off|On" }, { "volume2", "Vibrato Volume", Unit::none, 3.0f }, { "treble2", "Vibrato Treble", Unit::none, 6.0f }, { "middle2", "Vibrato Middle", Unit::none, 5.0f }, { "bass2", "Vibrato Bass", Unit::none, 4.5f },
    { "reverb", "Reverb", Unit::none, 2.5f }, { "speed", "Speed", Unit::none, 5.0f }, { "intensity", "Intensity", Unit::none, 0.0f },
    { "vibratoPedal", "Vibrato pedal", Unit::choice, 1.0f, "Off|On" }, { "reverbPedal", "Reverb pedal", Unit::choice, 1.0f, "Off|On" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "N|V" }, { "_bright", "", Unit::choice, 0.0f, "0|1" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel]; inner[1] = f[channel] > 0.5f ? f[bright2] : f[bright1]; }

const Tank kTank { "rd", "rvg", reverbDial, 1.0, 40.0, { "12AT7", 458.0, 2000.0, 45e3, 4400.0 }, 2000.0, { { 0.0330, 4100.0 }, { 0.0410, 4500.0 } }, 2, 3.2, 0.95, 0.7, 0.00025, { nullptr, 0.0, 0.0, 0.0, 0.0 } };
std::unique_ptr<Sweep> make() { return makeLampSweep ({ 458.0, -60.0, speed, vibratoPedal }); }
const Shake kShake { make, { nullptr, nullptr }, "w", "cell", 4500.0, intensity };

const Part kParts[] = {
    // Two 70 uF one above the other behind the silicon
    V ("HT", "B1", 460.0), C ("PS.C0", "B1", "0", 35e-6), L ("PS.TR2", "B1", "B2", 4.0, 100.0), C ("PS.CB", "B2", "0", 20e-6), R ("PS.RC", "B2", "B3", 1000.0), C ("PS.CC", "B3", "0", 20e-6), R ("PS.RD", "B3", "B4", 4700.0), C ("PS.CD", "B4", "0", 20e-6),
    R ("PS.V35", "B2", "0", 78e3), R ("PS.V1", "B4", "0", 161e3).on (way, vibrato), R ("PS.V24", "B4", "0", 80e3).on (way, normal),
    R ("Rin", "in", "0", 1e6), R ("Rs", "in", "g1", 34e3),

    triode ("V1A", "12AX7", "a.p", "g1", "a.k").on (way, normal), triode ("V2A", "12AX7", "a.p", "g1", "a.k").on (way, vibrato), R ("a.Ra", "B4", "a.p", 100e3), R ("a.Rk", "a.k", "0", 1500.0), C ("a.Ck", "a.k", "0", 25e-6),
    C ("t.Ct", "a.p", "t.h", 250e-12), R ("t.Rs", "a.p", "t.x", 100e3), C ("t.Cb", "t.x", "t.l", 100e-9), C ("t.Cm", "t.x", "t.m", 47e-9),
    pot ("n.T", "t.l", "t.o", "t.h", 250e3, Law::audio15, treble1).on (way, normal), rheostat ("n.B", "t.l", "t.m", 250e3, Law::audio15, bass1).on (way, normal), rheostat ("n.M", "t.m", "0", 10e3, Law::audio15, middle1).on (way, normal), pot ("n.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume1).on (way, normal),
    pot ("v.T", "t.l", "t.o", "t.h", 250e3, Law::audio15, treble2).on (way, vibrato), rheostat ("v.B", "t.l", "t.m", 250e3, Law::audio15, bass2).on (way, vibrato), rheostat ("v.M", "t.m", "0", 10e3, Law::audio15, middle2).on (way, vibrato), pot ("v.VOL", "0", "g2", "t.o", 1e6, Law::audio15, volume2).on (way, vibrato),
    C ("BRIGHT", "t.o", "g2", 120e-12).on (bright, 2),
    triode ("V1B", "12AX7", "b.p", "g2", "b.k").on (way, normal), triode ("V2B", "12AX7", "b.p", "g2", "b.k").on (way, vibrato), R ("b.Ra", "B4", "b.p", 100e3), R ("b.Rk", "b.k", "0", 1640.0), C ("b.Ck", "b.k", "0", 12.5e-6),
    C ("n.C", "b.p", "m1", 47e-9).on (way, normal), R ("n.MIX", "m1", "pi", 220e3).on (way, normal), R ("n.idle", "pi", "0", 241e3).on (way, normal),

    C ("v.C", "b.p", "r1", 20e-9).on (way, vibrato), R ("RREV", "r1", "g4", 3.3e6).on (way, vibrato), C ("CREV", "r1", "g4", 10e-12).on (way, vibrato), R ("RG4", "g4", "0", 220e3).on (way, vibrato), C ("CDRV", "r1", "rd", 500e-12).on (way, vibrato), R ("RDRV", "rd", "0", 1e6).on (way, vibrato),
    V ("RV.S", "rvg", 180.0), C ("RV.C", "rvg", "rg", 1e-6).on (way, vibrato), R ("RV.R", "rg", "0", 220e3).on (way, vibrato), R ("RV.P", "rg", "0", 1.0).on (way, vibrato).on (reverbPedal, 1),
    triode ("V4A", "12AX7", "c.p", "rg", "d.k").on (way, vibrato), R ("c.Ra", "B4", "c.p", 100e3).on (way, vibrato), C ("c.C", "c.p", "c.o", 3e-9).on (way, vibrato), pot ("RVB", "0", "c.w", "c.o", 100e3, Law::linear, reverbDial).on (way, vibrato), R ("RG4b", "c.w", "g4", 470e3).on (way, vibrato),
    triode ("V4B", "12AX7", "d.p", "g4", "d.k").on (way, vibrato), R ("d.Ra", "B4", "d.p", 100e3).on (way, vibrato), R ("d.Rk", "d.k", "0", 820.0).on (way, vibrato), C ("d.Ck", "d.k", "0", 25e-6).on (way, vibrato),
    C ("d.C", "d.p", "m2", 100e-9).on (way, vibrato), pot ("INT", "0", "w", "m2", 50e3, Law::reverse15, intensity).on (way, vibrato), V ("LDR.S", "cell", 180.0), R ("LDR", "w", "w1", 4500.0).on (way, vibrato), C ("LDR.C", "w1", "cell", 100e-6).on (way, vibrato),
    R ("v.MIX", "m2", "pi", 220e3).on (way, vibrato), R ("v.idle", "pi", "0", 258e3).on (way, vibrato),

    C ("V6.Ci", "pi~", "V6.g1", 1e-9), R ("V6.Rg1", "V6.g1", "V6.j", 1e6), R ("V6.Rg2", "V6.g2", "V6.j", 1e6), R ("V6.Rk", "V6.k", "V6.j", 470.0), R ("V6.Rt", "V6.j", "fb", 22e3), C ("V6.C2", "V6.g2", "fb", 100e-9),
    triode ("V6A", "12AT7", "V6.a", "V6.g1", "V6.k"), triode ("V6B", "12AT7", "V6.b", "V6.g2", "V6.k"), R ("V6.Ra", "B3", "V6.a", 82e3), R ("V6.Rb", "B3", "V6.b", 100e3),
    C ("OUT.C1", "V6.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("OUT.C2", "V6.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -52.0).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 750.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 750.0), R ("OUT.Rc1", "B2", "OUT.s1", 235.0), R ("OUT.Rc2", "B2", "OUT.s2", 235.0),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B1", "OUT.p2", "spk", 11.18, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 4.0), R ("RFB", "spk", "fb", 820.0), R ("RFG", "fb", "0", 100.0),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == bright + 1);

const LaneData kLane { { "amp.black-combo-85", "Black Combo 85", "Fender Twin Reverb AB763, both channels, reverb and vibrato",
    "Both channels with their own dials and bright switches, the tube reverb and the vibrato, solved from the makers' schematic. The springs are a model of waves on two wires of 33 and 41 ms; the tube that drives them is computed along its load line, the one behind them is part of the circuit. The vibrato is a tremolo: its oscillator is solved from its parts and lights a neon lamp, a photocell behind the lamp bleeds the signal at the Intensity dial. Lamp and photocell are typical ones, not measured; how loud the springs come back is ours, as are the output transformer and the resistance of the supply. One channel is plugged in at a time. The pedals are the two foot switches; Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 47.2 }, "spk", "pi", 85.0, false, 4, -11.2, 4.8 },
    shown, derive, { way }, &kTank, &kShake };
} // namespace large
} // namespace
const LaneData& blackCombo() { return small::kLane; }
const LaneData& blackTwin() { return large::kLane; }
} // namespace mr::amp::lane
