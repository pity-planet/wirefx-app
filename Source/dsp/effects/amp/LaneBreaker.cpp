// Marshall 1962, the 2x12 combo that players call the Bluesbreaker, both channels with their two jacks each, and its tremolo, in both of its
// builds. The first one of 1965 from the handwritten sheet "JTM45, Basic Schematic for Marshall Trem Amps, Types 1961, 1962, 1987/T" with its
// chart of voltages. The reissue of 1989 from the makers' own drawing "1962 Reissue, Valve Tremolo Combo" (1962.DGM, issue 3 of 26.5.89 and
// issue 4 of 29.10.93, both read; no voltages). Names and order of the controls: the makers' page for the reissue.
//
// The first one is by circuit the JTM45 head that is here already, two KT66 on a GZ34 included, and that is what it was sold as; what is its own
// is the tremolo, the combo, 1k in front of both screen resistors and the output transformer behind the choke. The reissue shares only the plan
// with it: 150k in channel II, 470k instead of 270k into the mixing point, 220 pF beside it, 1k in the second cathode, 220 pF and 220k in the
// tone network, the second tube on the supply of the phase inverter, two 5881.
//
// The tremolo does not reach the output tubes. It hangs on the volume control of channel II and loads it: in the first one through 0.1 uF and 10k,
// with a germanium transistor that shorts the Intensity control to ground whenever the plate of an ECC83 goes down; in the reissue at the middle
// of a second way of 100k and 470k into the mixing point, with a field effect transistor. Channel I only feels it where the two meet, so it moves
// little there: that is how both are drawn. The oscillators are solved from their parts beside the signal (LaneThrob.h); a square law device
// stands for both transistors. The resistor at the germanium one's base is read as 43k behind 680k: the sheet does not show a point, and the
// drawing of the 1987T of 1970 has a tenth of both.
// The frame has one chain of filters for both builds: that of the first one, with the output transformer at the choke's far end. In the reissue
// it would be four times 50 uF, 10k and the near end. Ours: grid voltages, output transformer, the rectifier's resistance, the data of the
// transistors within what such types have, the taper of the speed control, the trimmer of the reissue's gate.
#include "LaneThrob.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, volumeII, volumeI, treble, middle, bass, presence, intensity, speed, pedal, build, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown };
constexpr unsigned highI = 1, lowI = 2, highII = 4, lowII = 8, jumped = 16, early = 1, again = 2;

const Knob kKnobs[] = {
    { "channel", "Input", Unit::choice, 0.0f, "I High|I Low|II High|II Low|I + II jumped" },
    { "volumeII", "Volume II", Unit::none, 7.0f }, { "volumeI", "Volume I", Unit::none, 7.0f }, { "treble", "Treble", Unit::none, 5.5f }, { "middle", "Middle", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 4.0f }, { "presence", "Presence", Unit::none, 4.0f },
    { "intensity", "Intensity", Unit::none, 6.0f }, { "speed", "Speed", Unit::none, 5.0f }, { "pedal", "Tremolo pedal", Unit::choice, 0.0f, "Off|On" }, { "build", "Build", Unit::choice, 0.0f, "1965 (KT66)|Reissue (5881)" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
};
void derive (const float*, float*) {}

constexpr double kAmps = 0.05, kShut = 8.0, kRest = 11.3;              // of the transistor in the list
std::unique_ptr<Sweep> make() { return makeEither (makeBaseSweep ({ 440.0, kRest, kAmps, kShut, 60.0, speed, pedal }), makeGateSweep ({ 330.0, kRest, 0.21, speed, pedal }), build); }
const Shake kShake { make, { "gs", nullptr }, nullptr, nullptr, 0.0, 0 };

const Part kParts[] = {
    V ("HT", "B1", 450.0), C ("PS.C1", "B1", "0", 32e-6), L ("PS.CH", "B1", "B2", 20.0, 100.0), C ("PS.C2", "B2", "0", 32e-6), R ("PS.R1", "B2", "BP", 8200.0), C ("PS.C3", "BP", "0", 16e-6), R ("PS.R2", "BP", "BV", 10e3), C ("PS.C4", "BV", "0", 16e-6),
    R ("PS.V2", "B2", "0", 330e3).on (build, early), R ("PS.V6", "BP", "0", 110e3).on (build, again),

    R ("Rin", "in", "0", 1e6),
    R ("J1h", "in", "g1", 34e3).on (channel, highI), R ("J1l", "in", "g1", 68e3).on (channel, lowI | jumped), R ("J1g", "g1", "0", 68e3).on (channel, lowI), R ("J1o", "g1", "0", 34e3).on (channel, highII | lowII),
    R ("J2h", "in", "g2", 34e3).on (channel, highII), R ("J2l", "in", "g2", 68e3).on (channel, lowII), R ("J2g", "g2", "0", 68e3).on (channel, lowII), R ("J2o", "g2", "0", 34e3).on (channel, highI | lowI),
    // the cable: 68k, 1M to ground, 34k, written as the triangle that does the same without a node of its own
    R ("JC1", "g1", "g2", 104.312e3).on (channel, jumped), R ("JC2", "g1", "0", 3.068e6).on (channel, jumped), R ("JC3", "g2", "0", 1.534e6).on (channel, jumped),

    // One cathode resistor for both channels
    triode ("V1b", "12AX7", "p1", "g1", "k1"), R ("R32", "BV", "p1", 100e3), triode ("V1a", "12AX7", "p2", "g2", "k1"), R ("R31.e", "BV", "p2", 100e3).on (build, early), R ("R31", "BV", "p2", 150e3).on (build, again), R ("R10", "k1", "0", 820.0), C ("C3.e", "k1", "0", 250e-6).on (build, early), C ("C3", "k1", "0", 330e-6).on (build, again),
    C ("C5.e", "p1", "t1", 20e-9).on (build, early), C ("C5", "p1", "t1", 22e-9).on (build, again), pot ("VR2", "0", "w1", "t1", 1e6, Law::audio15, volumeI), C ("CB1", "t1", "w1", 100e-12),
    R ("R18.e", "w1", "g3", 270e3).on (build, early), R ("R18", "w1", "g3", 470e3).on (build, again), C ("C6.e", "w1", "g3", 56e-12).on (build, early), C ("C6", "w1", "g3", 220e-12).on (build, again),
    C ("C4.e", "p2", "t2", 20e-9).on (build, early), C ("C4", "p2", "t2", 22e-9).on (build, again), pot ("VR1", "0", "w2", "t2", 1e6, Law::audio15, volumeII), C ("CB2", "t2", "w2", 100e-12).on (build, again),
    R ("R16.e", "w2", "g3", 270e3).on (build, early), R ("R16", "w2", "g3", 470e3).on (build, again),

    // The tremolo: its tube swings beside the signal, the transistor stands in the circuit
    R ("R1.e", "w2", "m", 1.0).on (build, early), R ("R1", "w2", "m", 100e3).on (build, again), R ("R17", "m", "g3", 470e3).on (build, again), C ("CT.e", "m", "ft", 0.1e-6).on (build, early), C ("CT", "m", "ft", 0.22e-6).on (build, again), R ("RT.e", "ft", "fi", 10e3).on (build, early), R ("RT", "ft", "fi", 1.0).on (build, again),
    pot ("VR7.e", "fl", "fd", "fi", 50e3, Law::linear, intensity).on (build, early), pot ("VR7", "fl", "fd", "fi", 220e3, Law::linear, intensity).on (build, again), R ("R5.e", "fl", "0", 33e3).on (build, early), R ("R5", "fl", "0", 100e3).on (build, again),
    jfet ("FET1", "fd", "fg", "0", -kAmps, kShut), V ("SW.gate", "gs", kRest), R ("R8", "gs", "fg", 470e3),

    // The second tube hangs on the last filter in the first build, on that of the phase inverter in the reissue
    R ("Q.e", "BV", "bq", 1.0).on (build, early), R ("Q", "BP", "bq", 1.0).on (build, again),
    triode ("V2a", "12AX7", "p3", "g3", "k3"), R ("V2a.Ra", "bq", "p3", 100e3), R ("R15.e", "k3", "0", 820.0).on (build, early), R ("R15", "k3", "0", 1000.0).on (build, again), triode ("V2b", "12AX7", "bq", "p3", "kf"), R ("R19", "kf", "0", 100e3),
    C ("C7.e", "kf", "th", 270e-12).on (build, early), C ("C7", "kf", "th", 220e-12).on (build, again), R ("R20", "kf", "tx", 56e3), C ("C8.e", "tx", "tl", 20e-9).on (build, early), C ("C8", "tx", "tl", 22e-9).on (build, again), C ("C9.e", "tx", "mw", 20e-9).on (build, early), C ("C9", "tx", "mw", 22e-9).on (build, again),
    pot ("VR3.e", "tl", "to", "th", 250e3, Law::linear, treble).on (build, early), pot ("VR3", "tl", "to", "th", 220e3, Law::linear, treble).on (build, again), rheostat ("VR5", "tl", "tm", 1e6, Law::audio15, bass), pot ("VR4.e", "0", "mw", "tm", 25e3, Law::linear, middle).on (build, early), pot ("VR4", "0", "mw", "tm", 22e3, Law::linear, middle).on (build, again),

    C ("C10", "to~", "V3.g1", 21e-9), R ("R22", "V3.g1", "V3.j", 1e6), R ("R24", "V3.g2", "V3.j", 1e6), R ("R23", "V3.k", "V3.j", 470.0), R ("R2", "V3.j", "fb", 10e3), C ("C11", "V3.g2", "fb", 100e-9),
    triode ("V3A", "12AX7", "V3.a", "V3.g1", "V3.k"), triode ("V3B", "12AX7", "V3.b", "V3.g2", "V3.k"), R ("R33", "BP", "V3.a", 82e3), R ("R34", "BP", "V3.b", 100e3), C ("C14", "V3.a", "V3.b", 47e-12),
    R ("R25", "spk", "fb", 27e3), pot ("VR6.e", "0", "pw", "fb", 5000.0, Law::linear, presence).on (build, early), pot ("VR6", "0", "pw", "fb", 4700.0, Law::linear, presence).on (build, again), C ("CPR", "pw", "0", 100e-9),

    C ("C12", "V3.a", "OUT.d1", 100e-9).charges ("OUT.V4", false), C ("C13", "V3.b", "OUT.d2", 100e-9).charges ("OUT.V5", false), V ("OUT.VBe", "bias", -48.5).on (build, early).idle(), V ("OUT.VB", "bias", -46.5).on (build, again).idle(), R ("R26", "OUT.d1", "bias", 220e3), R ("R27", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs0", "B2", "OUT.sj", 1000.0).on (build, early), R ("OUT.Rs0r", "B2", "OUT.sj", 1.0).on (build, again), R ("OUT.Rs1", "OUT.sj", "OUT.s1", 470.0), R ("OUT.Rs2", "OUT.sj", "OUT.s2", 470.0),
    pentode ("OUT.V4", "KT66", "OUT.p1", "OUT.d1", "0", "OUT.s1").on (build, early), pentode ("OUT.V5", "KT66", "OUT.p2", "OUT.d2", "0", "OUT.s2").on (build, early),
    pentode ("OUT.V4", "6L6GC", "OUT.p1", "OUT.d1", "0", "OUT.s1").on (build, again), pentode ("OUT.V5", "6L6GC", "OUT.p2", "OUT.d2", "0", "OUT.s2").on (build, again),
    transformer ("T2", "OUT.p1", "B2", "OUT.p2", "spk", 11.18, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
    master ("MASTER", "to", "to~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == shown);

const LaneData kLane { { "amp.london-breaker-45", "London Breaker 45", "Marshall 1962 Bluesbreaker combo, both channels and tremolo",
    "Both channels with their four jacks and the tremolo, in the build of 1965 and in that of the reissue, each solved from its own drawing. The first one is by circuit the JTM45 with KT66 and GZ34; its own are the tremolo, the screen resistors and the output transformer behind the choke. The reissue has other values from the first plate to the tone network and two 5881. The tremolo loads the volume control of channel II: an ECC83 that is solved from its parts opens a transistor, a germanium one in the first and a field effect one in the reissue. Channel I moves only a little, as both are drawn. I + II jumped is a cable from the low jack of I to the high one of II. The voltages of the first one are held against the chart on its drawing. Both builds share one chain of supply filters here. Grid voltages, output transformer, the resistance of the rectifier and the data of the transistors are ours. Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 145.0 }, "spk", "to", 35.0, false, 4, -17.7, -11.8 },
    shown, derive, { build }, nullptr, &kShake };
} // namespace
const LaneData& londonBreaker() { return kLane; }
} // namespace mr::amp::lane
