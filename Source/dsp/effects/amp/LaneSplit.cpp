// Marshall JCM800 2205 and 2210, the split channel heads of 50 and 100 W with reverb, whole. From the makers' own drawings, "2205 Preamp",
// "2205 STD Output Stage & PSU", "2210 Preamp" and "2210 STD Output Stage & PSU", issue 2 of May 1988, and the figures of their handbook
// for the split channel amplifiers (page 5). No voltages are printed on the drawings.
//
// It is not a 2203 or 2204 with a second channel: no stage and no tone network of those is here.
//   * One first stage for both channels. Normal goes on through a passive bass and treble control and its volume into two stages without
//     bypassed cathodes. Boost goes through 2 nF, 100k and a double gain control with a stage of 470k between the two halves, whose cathode a
//     diode holds at half a volt; behind it a bridge with one more diode across it cuts at three diode drops both ways; then volume, one more
//     stage, and a tone network that hangs on the plate and has its middle control in a leg of its own.
//   * All tubes play all the time. The switch is an array of transistors that puts 0.22 uF from the grids of the other channel to ground. So a
//     little of the low end of Normal gets through while Boost is on, if its volume is up, as in the amplifier.
//   * The master is a resistor from the point where both meet to ground. Reverb and effects loop hang there too: 470k into 10k, so 25 mV are
//     enough for the loop, and a last stage makes them loud again.
//   * The springs are driven by one half of an ECC83 through a transformer, with 4.7 nF from plate to cathode.
// The two models are one switch: 47 or 220 pF at the last boost stage, two or four EL34 with their stoppers and screen resistors, 3.4k or 1.7k from plate to plate, one or two cabinets.
// Ours: supply voltage, grid voltage, both transformers, the loudness and the lengths of the springs ("Hammond type 4", the handbook says;
// the one of the 4210 gives two seconds), how well the transistors conduct. Left out: the D.I. output and the loop's jacks; nothing is in the loop.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, volumeN, trebleN, bassN, gainB, volumeB, treble, middle, bass, reverbDial, masterDial, presence, model, reverbPedal, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown };
constexpr unsigned normal = 1, boost = 2, m2205 = 1, m2210 = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Boost" },
    { "volumeNormal", "Normal Volume", Unit::none, 5.5f }, { "trebleNormal", "Normal Treble", Unit::none, 5.0f }, { "bassNormal", "Normal Bass", Unit::none, 5.0f },
    { "gain", "Boost Gain", Unit::none, 6.5f }, { "volumeBoost", "Boost Volume", Unit::none, 7.0f }, { "treble", "Boost Treble", Unit::none, 5.0f }, { "middle", "Boost Middle", Unit::none, 6.0f }, { "bass", "Boost Bass", Unit::none, 5.0f },
    { "reverb", "Master Reverb", Unit::none, 0.0f }, { "master", "Master Volume", Unit::none, 7.0f }, { "presence", "Master Presence", Unit::none, 5.0f },
    { "model", "Model", Unit::choice, 0.0f, "2205 (50 W)|2210 (100 W)" }, { "reverbPedal", "Reverb pedal", Unit::choice, 1.0f, "Off|On" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
};
void derive (const float*, float*) {}

// One half of an ECC83, 1k with 22 uF. Its 4.7 nF and the coil together let the drive fall from some 1300 Hz on.
const Tank kTank { "rd", "rvg", reverbDial, 1.0, 90.0, { "12AX7", 450.0, 1500.0, 80e3, 1000.0 }, 1300.0, { { 0.0330, 4100.0 }, { 0.0410, 4500.0 } }, 2, 2.0, 0.9, 0.7, 0.0008, { nullptr, 0.0, 0.0, 0.0, 0.0 } };

const Part kParts[] = {
    // The first two filters are 50 uF in the 2205 and 100 uF in the 2210
    V ("HT", "B1", 455.0), C ("PS.C43", "B1", "0", 50e-6).on (model, m2205), C ("PS.C43.2", "B1", "0", 100e-6).on (model, m2210), L ("PS.T3", "B1", "B2", 5.0, 100.0), C ("PS.C43b", "B2", "0", 50e-6).on (model, m2205), C ("PS.C43b.2", "B2", "0", 100e-6).on (model, m2210),
    R ("PS.R59", "B2", "BP", 10e3), C ("PS.C44", "BP", "0", 50e-6), R ("PS.R58", "BP", "BA", 10e3), C ("PS.C44b", "BA", "0", 50e-6), R ("PS.V3B", "B2", "0", 330e3),

    // The first stage, for both
    R ("Rin", "in", "0", 1e6), C ("C1", "in", "g1", 47e-9), R ("R1", "g1", "0", 1e6), triode ("V1A", "12AX7", "p1", "g1", "k1"), R ("R4", "BA", "p1", 100e3), R ("R2", "k1", "0", 2700.0), C ("C2", "k1", "0", 0.47e-6),

    // Normal: bass, treble, volume, two stages
    C ("C6", "p1", "bt", 22e-9), pot ("VR3", "bb", "n1", "bt", 1e6, Law::audio15, bassN), R ("R26", "bb", "0", 100e3), C ("C3", "p1", "n1", 5e-9), R ("R5", "n1", "n2", 100e3), C ("C5", "n3", "ht", 10e-9), pot ("VR2", "hb", "n2", "ht", 1e6, Law::audio15, trebleN), C ("C23", "hb", "0", 2e-9), R ("R6", "n2", "n3", 330e3),
    pot ("VR1", "0", "g2", "n3", 1e6, Law::audio15, volumeN), C ("C4", "n3", "g2", 100e-12), C ("C40", "g2", "s1", 0.22e-6), R ("IC1a", "s1", "0", 25.0).on (channel, boost), R ("IC1a.0", "s1", "0", 10e6),
    triode ("V2A", "12AX7", "p2", "g2", "k2"), R ("R14", "BA", "p2", 150e3), R ("R13", "k2", "0", 10e3), C ("C13", "p2", "g3", 22e-9), R ("R15", "g3", "0", 470e3),
    triode ("V2B", "12AX7", "p3", "g3", "k3"), R ("R17", "BA", "p3", 100e3), R ("R16", "k3", "0", 1500.0), C ("C14", "p3", "y1", 22e-9), R ("R18", "y1", "y2", 150e3), R ("R19", "y2", "0", 100e3), C ("C15", "y2", "0", 470e-12), R ("R21", "y2", "bus", 470e3),

    // Boost: gain, a stage, gain once more, the bridge, volume, a stage, the tone network
    C ("C7", "p1", "q1", 2e-9), R ("R11", "q1", "q2", 100e3), pot ("VR4A", "0", "q3", "q2", 1e6, Law::audio15, gainB), C ("C39", "q3", "g4", 47e-9), R ("R12", "g4", "0", 220e3), C ("C11", "g4", "s2", 0.22e-6), R ("IC1b", "s2", "0", 25.0).on (channel, normal), R ("IC1b.0", "s2", "0", 10e6),
    triode ("V1B", "12AX7", "p4", "g4", "k4"), R ("R7", "BA", "p4", 470e3), R ("R3", "k4", "0", 10e3), diode ("D1", "k4", "0", 7.03e-9, 1.808),
    C ("C8", "p4", "r1", 22e-9), pot ("VR4B", "0", "r2", "r1", 1e6, Law::audio15, gainB), R ("R20", "r2", "r3", 27e3), C ("C16", "r2", "r3", 2e-9), diode ("DB1", "r3", "0", 7.03e-9, 5.42), diode ("DB2", "0", "r3", 7.03e-9, 5.42),
    pot ("VR5", "0", "g5", "r3", 1e6, Law::audio15, volumeB), C ("C12", "g5", "s3", 0.22e-6), R ("IC1c", "s3", "0", 25.0).on (channel, normal), R ("IC1c.0", "s3", "0", 10e6),
    triode ("V3A", "12AX7", "p5", "g5", "k5"), C ("C48", "g5", "k5", 47e-12).on (model, m2205), C ("C45", "g5", "k5", 220e-12).on (model, m2210), R ("R27", "BA", "p5", 100e3), R ("R24", "k5", "0", 1500.0), C ("C18", "k5", "0", 22e-6), C ("C22", "p5", "BA", 2e-9),
    R ("R28", "p5", "b1", 10e3), C ("C17", "b1", "th", 470e-12), R ("R23", "b1", "tx", 56e3), C ("C19", "tx", "tl", 22e-9), C ("C21", "tx", "tm", 22e-9), rheostat ("VR7", "tm", "0", 100e3, Law::audio15, middle),
    pot ("VR6", "tl", "tw", "th", 220e3, Law::linear, treble), R ("R33", "tl", "bs", 4700.0), rheostat ("VR8", "bs", "0", 1e6, Law::audio15, bass), C ("C20", "tl", "0", 2e-9), R ("R22", "tw", "bus", 100e3),

    // Where both meet: the master, the way to the springs, what comes back, the loop with nothing in it
    rheostat ("VR10", "bus", "0", 1e6, Law::audio15, masterDial), R ("R35", "bus", "z1", 220e3), C ("C27", "z1", "rd", 10e-9), R ("R36", "rd", "0", 1e6),
    V ("RV1", "rvg", 180.0), C ("RV1.C", "rvg", "g6", 1e-6), R ("RV1.R", "g6", "0", 220e3), triode ("V4B", "12AX7", "p6", "g6", "k6"), R ("R38", "BA", "p6", 100e3), R ("R39", "k6", "0", 1500.0),
    C ("C29", "p6", "w1", 10e-9), R ("R42", "w1", "vw", 10e3), pot ("VR9", "0", "vw", "vt", 100e3, Law::audio15, reverbDial), R ("TR2", "vw", "0", 25.0).on (reverbPedal, 1), R ("R31", "vt", "j", 56e3), R ("R32", "bus", "j", 470e3), C ("C24", "bus", "j", 100e-12), R ("R29", "j", "0", 10e3),
    C ("C26", "j", "g7", 0.22e-6), R ("R34", "g7", "0", 1e6), triode ("V4A", "12AX7", "p7", "g7", "k7"), R ("R30", "BA", "p7", 100e3), R ("R25", "k7", "0", 1500.0),

    // Phase inverter on 22k. Feedback from the 4 ohm tap through 100k, written as what the tap in use sees
    C ("C25", "p7", "V5.g1", 22e-9), R ("R41", "V5.g1", "V5.j", 330e3), R ("R44", "V5.g2", "V5.j", 120e3), R ("R43", "V5.k", "V5.j", 470.0), R ("R45", "V5.j", "fb", 22e3), C ("C30", "V5.g2", "fb", 100e-9), R ("R48", "fb", "0", 4700.0),
    triode ("V5A", "12AX7", "V5.a", "V5.g1", "V5.k"), triode ("V5B", "12AX7", "V5.b", "V5.g2", "V5.k"), R ("R49", "BP", "V5.a", 82e3), R ("R50", "BP", "V5.b", 100e3), C ("C33", "V5.a", "V5.b", 100e-12),
    R ("R47", "spk", "fb", 200e3).on (model, m2205), R ("R47.0", "fb", "0", 200e3).on (model, m2205), R ("R47.2", "spk", "fb", 141.4e3).on (model, m2210), R ("R47.3", "fb", "0", 341.4e3).on (model, m2210), C ("C31", "fb", "pr", 100e-9), rheostat ("VR11", "pr", "0", 22e3, Law::audio15, presence, true),

    C ("C32", "V5.a", "OUT.d1", 22e-9).charges ("OUT.V6", false), C ("C34", "V5.b", "OUT.d2", 22e-9).charges ("OUT.V7", false), V ("OUT.VB", "bias", -43.0).idle(), R ("R52", "OUT.d1", "bias", 220e3), R ("R53", "OUT.d2", "bias", 220e3),
    R ("R60", "OUT.d1", "OUT.g1", 5600.0).on (model, m2205), R ("R61", "OUT.d2", "OUT.g2", 5600.0).on (model, m2205), R ("R62", "B2", "OUT.s1", 1000.0).on (model, m2205), R ("R63", "B2", "OUT.s2", 1000.0).on (model, m2205),
    R ("R60.2", "OUT.d1", "OUT.g1", 2800.0).on (model, m2210), R ("R62.2", "OUT.d2", "OUT.g2", 2800.0).on (model, m2210), R ("R64.2", "B2", "OUT.s1", 500.0).on (model, m2210), R ("R66.2", "B2", "OUT.s2", 500.0).on (model, m2210),
    pentode ("OUT.V6", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1").on (model, m2205), pentode ("OUT.V7", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2").on (model, m2205),
    pentode ("OUT.V6", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (model, m2210), pentode ("OUT.V7", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (model, m2210),
    // The 2205 plays one cabinet at 16 ohm, the 2210 two of them at 8, as the table on the handbook's back cover has them: 3.4k and 1.7k from plate
    // to plate with one and the same ratio. The second cabinet is written down here, the first one comes from the frame
    transformer ("T2", "OUT.p1", "B1", "OUT.p2", "spk", 7.289, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0).on (load, 3), R ("RL.2", "spk", "0", 16.0).on (load, 2).on (model, m2210),
    R ("S2.Re", "spk", "e0", 12.8).on (load, 1).on (model, m2210), L ("S2.Le", "e0", "e1", 1.2e-3, 0.0), R ("S2.Rl", "e0", "e1", 32.0), R ("S2.Rm", "e1", "0", 96.0), C ("S2.Cm", "e1", "0", 92.1e-6), L ("S2.Lm", "e1", "0", 33.95e-3, 0.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == shown);

const LaneData kLane { { "amp.split-lead", "Split Lead", "Marshall JCM800 2205 / 2210 split channel, both channels and reverb",
    "Normal and Boost with their own dials, the reverb, the empty effects loop and the power section, solved from the makers' drawings of May 1988 for both models; the switch chooses the 50 W or the 100 W one. Boost clips in a bridge of diodes between two tube stages, and Normal lets a little of its low end through while Boost is on, because the channels are switched by grounding grids through capacitors. The master works on both. Held against the handbook's figures for sensitivity, tone controls, presence and output power. The springs are a model of waves on two wires of 33 and 41 ms, driven by one tube half along its load line; the tube behind them is part of the circuit. No voltages are printed: supply, grid voltage, both transformers and how loud the springs come back are ours. The D.I. output is left out. The pedal is the reverb half of the foot switch; Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 42.0, 72.0, model }, "spk", "p7", 50.0, false, 4, -12.2, 12.3 },
    shown, derive, { model }, &kTank };
} // namespace
const LaneData& splitLead() { return kLane; }
} // namespace mr::amp::lane
