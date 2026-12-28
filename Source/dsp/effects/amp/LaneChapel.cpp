// Vox AC30/6 and AC15, whole, each with its Vib/Trem channel, from the works drawings of Jennings Musical Industries: OS/065 (AC30.36,
// 29.4.60 with the changes up to issue 4 of 11.9.64) and OA/031 (AC15 circuit no. 3, 29.4.60 with the change of 7.2.61: C42 in, C17
// and R15 out). The Top Boost unit of the AC30 stands in circuit with the Brilliant channel when its switch is on; its parts are those of a
// redrawn sheet of that unit, and that it meets the other channel behind the same 220k is taken from the plain amplifier.
//
// The Vib/Trem channel. A stage, then a splitter with 22k at both ends. From plate and cathode two networks each make a signal that turns its
// phase at a tone of its own. They feed the two grids of a 12AU7 with one load and one cathode resistor, and the oscillator pushes those
// grids up and down against each other: the sound wanders from one phase to the other, and that is a vibrato. The Tremolo switch grounds
// the lower network through 0.1 uF; then only one half carries the signal and it gets louder and softer. A ladder of four capacitors keeps
// the oscillator itself out of the power section. All of that is in the list; the oscillator runs beside it (LaneSweep.h) and hangs on it
// at the two 0.1 uF behind its splitter.
//
// What the two amplifiers do not share: the AC15 has an EF86 with 220k for its Normal channel, a Brilliance switch, the vibrato's signal
// taken straight from the first plate, 33 nF past the 47k in the load, 12k instead of 15k, 10 nF throughout, two EL84 over 130 ohm. The AC30
// has a 12AX7 half for each of its other channels, 47k in front of the 100k, 150 nF to four EL84 over 50 ohm.
//
// In both the Vib/Trem volume leads to the second grid of the phase inverter. Here every channel comes in at the first one, and the two outputs
// change places for this one: the inverter has the same parts on both sides, so that is the same circuit seen from behind.
// Ours: first supply voltages, choke, output transformers, the resistance behind the rectifier.
#include "LaneSweep.h"

namespace mr::amp::lane
{
namespace
{
namespace thirty
{
enum { channel, speed, vibTrem, volumeV, volumeN, volumeB, topBoost, treble, bass, cut, pedal, depth, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown };
constexpr unsigned nor = 1, bri = 2, top = 4, norBri = 8, norTop = 16, vib = 32, hasN = nor | norBri | norTop, hasB = bri | norBri, hasT = top | norTop, plain = 63 & ~vib;
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Normal|Brilliant|Normal + Brilliant|Vib/Trem" },
    { "speed", "Speed", Unit::choice, 1.0f, "Slow|Medium|Fast" }, { "vibTrem", "Vib/Trem", Unit::choice, 0.0f, "Vibrato|Tremolo" }, { "volumeVib", "Vib/Trem Volume", Unit::none, 6.0f },
    { "volumeNormal", "Normal Volume", Unit::none, 4.5f }, { "volumeBrilliant", "Brilliant Volume", Unit::none, 3.4f },
    { "topBoost", "Top Boost unit", Unit::choice, 1.0f, "Not fitted|Fitted" }, { "treble", "Treble", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 4.5f }, { "cut", "Tone cut", Unit::none, 3.0f },
    { "pedal", "Vib/Trem pedal", Unit::choice, 1.0f, "Off|On" }, { "depth", "Depth preset (inside)", Unit::none, 4.0f },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 2.0f, "N|B|T|NB|NT|V" },
};
void derive (const float* f, float* inner) { const int c = (int) (f[channel] + 0.5f), t = f[topBoost] > 0.5f ? 1 : 0; inner[0] = (float) (c == 0 ? 0 : c == 1 ? 1 + t : c == 2 ? 3 + t : 5); }

std::unique_ptr<Sweep> make() { return makeSplitterSweep ({ 215.0, 750e3, 22e-9, speed, depth, pedal, channel, 3 }); }
const Shake kShake { make, { "lfp", "lfk" }, nullptr, nullptr, 0.0, 0 };

const Part kParts[] = {
    V ("HT", "B1", 330.0), C ("PS.C39", "B1", "0", 16e-6), L ("PS.CH1", "B1", "B2", 15.0, 100.0), C ("PS.C40", "B2", "0", 16e-6), R ("PS.R10", "B2", "B3", 22e3), C ("PS.C4", "B3", "0", 8e-6), R ("PS.R11", "B2", "BP", 22e3), C ("PS.C8", "BP", "0", 8e-6), R ("PS.R42", "B2", "S", 22e3), C ("PS.C19", "S", "0", 32e-6),
    R ("Rin", "in", "0", 1e6),

    // V1, one half for each of the two plain channels; the cathode is shared
    R ("R12", "in", "gn", 34e3).on (way, hasN), triode ("V1B", "12AX7", "pn", "gn", "k1").on (way, hasN), R ("R6", "B3", "pn", 220e3).on (way, hasN), C ("C2", "pn", "tn", 47e-9).on (way, hasN), pot ("VR1", "0", "wn", "tn", 500e3, Law::audio15, volumeN).on (way, hasN), R ("R7", "wn", "pi", 220e3).on (way, hasN),
    R ("R1", "in", "gb", 34e3).on (way, hasB | hasT), triode ("V1A", "12AX7", "pb", "gb", "k1").on (way, hasB | hasT), R ("R5", "B3", "pb", 220e3).on (way, hasB | hasT), C ("C3", "pb", "tb", 500e-12).on (way, hasB | hasT),
    R ("R4", "k1", "0", 1500.0).on (way, norBri | norTop), C ("C1", "k1", "0", 25e-6).on (way, norBri | norTop), R ("R4.2", "k1", "0", 3000.0).on (way, nor | bri | top), C ("C1.2", "k1", "0", 12.5e-6).on (way, nor | bri | top),
    pot ("VR2", "0", "wb", "tb", 500e3, Law::audio15, volumeB).on (way, hasB), R ("R9", "wb", "pi", 220e3).on (way, hasB), R ("R9.0", "pi", "0", 220e3).on (way, nor), R ("R7.0", "pi", "0", 220e3).on (way, bri | top),

    // Top Boost: a stage and a follower behind the volume, two 1M dials that lean on each other
    pot ("VR2t", "0", "g2", "tb", 500e3, Law::audio15, volumeB).on (way, hasT), C ("TB.C1", "tb", "g2", 100e-12).on (way, hasT), triode ("TB.V1", "12AX7", "p2", "g2", "k2").on (way, hasT), R ("TB.R1", "B3", "p2", 100e3).on (way, hasT), R ("TB.R2", "k2", "0", 1500.0).on (way, hasT), C ("TB.C2", "k2", "0", 25e-6).on (way, hasT),
    triode ("TB.V2", "12AX7", "B3", "p2", "k3").on (way, hasT), R ("TB.R3", "k3", "0", 56e3).on (way, hasT), C ("TB.C3", "k3", "th", 50e-12).on (way, hasT), R ("TB.R4", "k3", "tx", 100e3).on (way, hasT), C ("TB.C4", "tx", "tl", 22e-9).on (way, hasT), C ("TB.C5", "tx", "tm", 22e-9).on (way, hasT), R ("TB.R5", "tm", "0", 10e3).on (way, hasT),
    pot ("TB.T", "tl", "to", "th", 1e6, Law::audio15, treble).on (way, hasT), pot ("TB.B", "0", "tm", "tl", 1e6, Law::audio15, bass, true).on (way, hasT), R ("R9t", "to", "pi", 220e3).on (way, hasT),

    // Vib/Trem: V7, its two networks, the modulator V8, the ladder
    R ("R31", "in", "g7", 34e3).on (way, vib), triode ("V7A", "12AX7", "p7", "g7", "k7").on (way, vib), R ("R34", "k7", "0", 2200.0).on (way, vib), C ("C17", "k7", "0", 25e-6).on (way, vib), R ("R38", "p7", "x7", 47e3).on (way, vib), R ("R39", "x7", "S", 100e3).on (way, vib),
    C ("C18", "x7", "g8", 10e-9).on (way, vib), R ("R45", "g8", "c8", 1e6).on (way, vib), triode ("V7B", "12AX7", "p8", "g8", "k8").on (way, vib), R ("R48", "S", "p8", 22e3).on (way, vib), R ("R47", "k8", "c8", 2200.0).on (way, vib), R ("R46", "c8", "0", 22e3).on (way, vib),
    C ("C26", "p8", "y1", 500e-12).on (way, vib), R ("R58", "y1", "f1", 68e3).on (way, vib), R ("R55", "c8", "f1", 330e3).on (way, vib), C ("C23", "c8", "f1", 100e-12).on (way, vib), R ("R54", "f1", "0", 180e3).on (way, vib), C ("C22", "f1", "0", 200e-12).on (way, vib),
    C ("C27", "p8", "y2", 2.2e-9).on (way, vib), R ("R59", "y2", "f2", 68e3).on (way, vib), R ("R57", "c8", "f2", 330e3).on (way, vib), C ("C25", "c8", "f2", 500e-12).on (way, vib), R ("R56", "f2", "0", 180e3).on (way, vib), C ("C24", "f2", "0", 750e-12).on (way, vib), C ("C38", "f2", "0", 100e-9).on (way, vib).on (vibTrem, 2),
    C ("C20", "f1", "m1", 100e-9).on (way, vib), R ("R49", "m1", "j1", 470e3).on (way, vib), R ("R50", "j1", "0", 1e6).on (way, vib), V ("V9.p", "lfp", 195.0), R ("V9.rp", "lfp", "lf1", 21e3).on (way, vib), C ("C34", "lf1", "j1", 100e-9).on (way, vib),
    C ("C21", "f2", "m2", 100e-9).on (way, vib), R ("R52", "m2", "j2", 470e3).on (way, vib), R ("R53", "j2", "0", 1e6).on (way, vib), V ("V9.k", "lfk", 150.0), R ("V9.rk", "lfk", "lf2", 1500.0).on (way, vib), C ("C37", "lf2", "j2", 100e-9).on (way, vib),
    triode ("V8A", "12AU7", "q1", "m1", "k9").on (way, vib), triode ("V8B", "12AU7", "q2", "m2", "k9").on (way, vib), R ("R51", "k9", "0", 1500.0).on (way, vib), R ("R43", "q1", "q", 10e3).on (way, vib), R ("R44", "q2", "q", 10e3).on (way, vib),
    R ("R41", "q", "u", 47e3).on (way, vib), C ("C41", "q", "u", 5e-9).on (way, vib), R ("R40", "u", "S", 15e3).on (way, vib), R ("PS.V9", "S", "0", 130e3).on (way, vib), R ("PS.V1", "B3", "0", 530e3).on (way, nor | bri | top), R ("PS.V1v", "B3", "0", 265e3).on (way, vib),
    C ("C12", "u", "u1", 4.7e-9).on (way, vib), R ("R35", "u1", "0", 1e6).on (way, vib), C ("C13", "u1", "u2", 4.7e-9).on (way, vib), R ("R36", "u2", "0", 1e6).on (way, vib), C ("C14", "u2", "u3", 4.7e-9).on (way, vib), R ("R37", "u3", "0", 1e6).on (way, vib), C ("C15", "u3", "tv", 4.7e-9).on (way, vib),
    pot ("VR4", "0", "wv", "tv", 500e3, Law::audio15, volumeV).on (way, vib), R ("PI.v", "wv", "pi", 1.0).on (way, vib),

    // Phase inverter: the grid that is not played hangs on the volumes of the other side
    C ("C5", "pi~", "V2.g1", 47e-9), C ("C7", "V2.g2", "o2", 47e-9), R ("PI.o", "o2", "0", 1.0).on (way, plain), R ("PI.w", "o2", "0", 110e3).on (way, vib), R ("R8", "V2.g1", "V2.j", 1e6), R ("R17", "V2.g2", "V2.j", 1e6), R ("R16", "V2.k", "V2.j", 1200.0), R ("R15", "V2.j", "0", 47e3),
    triode ("V2A", "12AX7", "V2.a", "V2.g1", "V2.k"), triode ("V2B", "12AX7", "V2.b", "V2.g2", "V2.k"), R ("R18", "BP", "V2.a", 100e3), R ("R19", "BP", "V2.b", 100e3),
    C ("C6", "V2.a", "OUT.d1", 150e-9).charges ("OUT.V1", false).on (way, plain), C ("C9", "V2.b", "OUT.d2", 150e-9).charges ("OUT.V2", false).on (way, plain), C ("C6v", "V2.a", "OUT.d2", 150e-9).charges ("OUT.V2", false).on (way, vib), C ("C9v", "V2.b", "OUT.d1", 150e-9).charges ("OUT.V1", false).on (way, vib),
    rheostat ("VR3", "OUT.d1", "cu", 250e3, Law::audio15, cut, true), C ("C10", "cu", "OUT.d2", 4.7e-9), R ("R21", "OUT.d1", "0", 220e3), R ("R20", "OUT.d2", "0", 220e3),
    R ("R22", "OUT.d1", "OUT.g1", 750.0), R ("R23", "OUT.d2", "OUT.g2", 750.0), R ("R24", "OUT.k", "0", 50.0).idle(), C ("C11", "OUT.k", "0", 250e-6), R ("R25", "B2", "OUT.s1", 50.0), R ("R26", "B2", "OUT.s2", 50.0),
    pentode ("OUT.V1", "EL84", "OUT.p1", "OUT.g1", "OUT.k", "OUT.s1", 2.0), pentode ("OUT.V2", "EL84", "OUT.p2", "OUT.g2", "OUT.k", "OUT.s2", 2.0),
    transformer ("T1", "OUT.p1", "B1", "OUT.p2", "spk", 7.906, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

const LaneData kLane { { "amp.chapel-thirty", "Chapel Thirty", "Vox AC30/6 with Top Boost, all three channels",
    "Normal, Brilliant and Vib/Trem, with or without the Top Boost unit, solved from the works drawing of the AC30/6. The vibrato is the original one: two networks that turn the phase, and a double triode that wanders between them, driven by an oscillator that is solved from its parts; Tremolo grounds one of the two. The three speeds, slow to fast, are the 1M, 560k and 330k of the drawing. Normal + Brilliant is one guitar in both. The Top Boost parts are those of a redrawn sheet, and that it joins the others behind the same 220k is our reading. Supply voltage, choke and output transformer are ours. Depth is a preset inside the amplifier; Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 171.2 }, "spk", "pi", 30.0, false, 4, -17.3, 14.6 },
    shown, derive, { way }, nullptr, &kShake };
} // namespace thirty

namespace fifteen
{
enum { channel, speed, vibTrem, volumeV, volumeN, brilliance, cut, pedal, depth, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown };
constexpr unsigned nor = 1, vib = 2;
const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 0.0f, "II Normal|I Vib/Trem" },
    { "speed", "Speed", Unit::choice, 1.0f, "Slow|Medium|Fast" }, { "vibTrem", "Vib/Trem", Unit::choice, 0.0f, "Vibrato|Tremolo" }, { "volumeVib", "Volume I (Vib/Trem)", Unit::none, 6.0f }, { "volumeNormal", "Volume II (Normal)", Unit::none, 4.0f },
    { "brilliance", "Brilliance", Unit::choice, 1.0f, "Off|On" }, { "cut", "Top Cut", Unit::none, 3.0f }, { "pedal", "Vib/Trem pedal", Unit::choice, 1.0f, "Off|On" }, { "depth", "Depth preset (inside)", Unit::none, 4.0f },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 0.0f, "N|V" },
};
void derive (const float* f, float* inner) { inner[0] = f[channel]; }

std::unique_ptr<Sweep> make() { return makeSplitterSweep ({ 210.0, 1.0e6, 20e-9, speed, depth, pedal, channel, 1 }); }
const Shake kShake { make, { "lfp", "lfk" }, nullptr, nullptr, 0.0, 0 };

const Part kParts[] = {
    V ("HT", "B1", 325.0), C ("PS.C40", "B1", "0", 16e-6), L ("PS.CH1", "B1", "B2", 15.0, 100.0), C ("PS.C41", "B2", "0", 16e-6), R ("PS.R4", "B2", "B3", 22e3), C ("PS.C4", "B3", "0", 8e-6), R ("PS.R16", "B2", "BP", 22e3), C ("PS.C8", "BP", "0", 8e-6), R ("PS.R33", "B2", "S", 22e3), C ("PS.C20", "S", "0", 32e-6),
    R ("Rin", "in", "0", 1e6), R ("Rs", "in", "g1", 34e3),

    // Channel II: one pentode for everything
    pentode ("V1", "EF86", "p1", "g1", "k1", "s1").on (way, nor), R ("R1", "k1", "0", 2200.0).on (way, nor), C ("C2", "k1", "0", 25e-6).on (way, nor), R ("R3", "B3", "p1", 220e3).on (way, nor), R ("R2", "B3", "s1", 1e6).on (way, nor), C ("C1", "s1", "0", 100e-9).on (way, nor),
    C ("C3", "p1", "n1", 10e-9).on (way, nor), R ("SW5", "n1", "n2", 1.0).on (way, nor).on (brilliance, 1), C ("C5", "n1", "n2", 250e-12).on (way, nor), pot ("VR1", "0", "wn", "n2", 500e3, Law::audio15, volumeN).on (way, nor), R ("PI.n", "wn", "pi", 1.0).on (way, nor),

    // Channel I: V5, its two networks, the modulator V6, the ladder
    triode ("V5A", "12AX7", "p7", "g1", "k7").on (way, vib), R ("R29", "k7", "0", 2200.0).on (way, vib), C ("C18", "k7", "0", 25e-6).on (way, vib), R ("R31", "p7", "S", 150e3).on (way, vib),
    C ("C19", "p7", "g8", 10e-9).on (way, vib), R ("R36", "g8", "c8", 1e6).on (way, vib), triode ("V5B", "12AX7", "p8", "g8", "k8").on (way, vib), R ("R39", "S", "p8", 22e3).on (way, vib), R ("R38", "k8", "c8", 1500.0).on (way, vib), R ("R37", "c8", "0", 22e3).on (way, vib),
    C ("C27", "p8", "y1", 500e-12).on (way, vib), R ("R49", "y1", "f1", 68e3).on (way, vib), R ("R46", "c8", "f1", 330e3).on (way, vib), C ("C24", "c8", "f1", 100e-12).on (way, vib), R ("R45", "f1", "0", 180e3).on (way, vib), C ("C23", "f1", "0", 200e-12).on (way, vib),
    C ("C28", "p8", "y2", 2e-9).on (way, vib), R ("R50", "y2", "f2", 68e3).on (way, vib), R ("R48", "c8", "f2", 330e3).on (way, vib), C ("C26", "c8", "f2", 500e-12).on (way, vib), R ("R47", "f2", "0", 180e3).on (way, vib), C ("C25", "f2", "0", 750e-12).on (way, vib), C ("C30", "f2", "0", 100e-9).on (way, vib).on (vibTrem, 2),
    C ("C21", "f1", "m1", 100e-9).on (way, vib), R ("R40", "m1", "j1", 470e3).on (way, vib), R ("R41", "j1", "0", 1e6).on (way, vib), V ("V7.p", "lfp", 195.0), R ("V7.rp", "lfp", "lf1", 21e3).on (way, vib), C ("C31", "lf1", "j1", 100e-9).on (way, vib),
    C ("C22", "f2", "m2", 100e-9).on (way, vib), R ("R43", "m2", "j2", 470e3).on (way, vib), R ("R44", "j2", "0", 1e6).on (way, vib), V ("V7.k", "lfk", 150.0), R ("V7.rk", "lfk", "lf2", 1500.0).on (way, vib), C ("C29", "lf2", "j2", 100e-9).on (way, vib),
    triode ("V6A", "12AU7", "q1", "m1", "k9").on (way, vib), triode ("V6B", "12AU7", "q2", "m2", "k9").on (way, vib), R ("R42", "k9", "0", 1500.0).on (way, vib), R ("R34", "q1", "q", 10e3).on (way, vib), R ("R35", "q2", "q", 10e3).on (way, vib),
    R ("R32", "q", "u", 47e3).on (way, vib), C ("C42", "q", "u", 33e-9).on (way, vib), R ("R30", "u", "S", 12e3).on (way, vib), R ("PS.V7", "S", "0", 130e3).on (way, vib),
    C ("C13", "u", "u1", 5e-9).on (way, vib), R ("R12", "u1", "0", 1e6).on (way, vib), C ("C14", "u1", "u2", 5e-9).on (way, vib), R ("R13", "u2", "0", 1e6).on (way, vib), C ("C15", "u2", "u3", 5e-9).on (way, vib), R ("R14", "u3", "0", 1e6).on (way, vib), C ("C16", "u3", "tv", 5e-9).on (way, vib),
    pot ("VR2", "0", "wv", "tv", 500e3, Law::audio15, volumeV).on (way, vib), R ("PI.v", "wv", "pi", 1.0).on (way, vib),

    // Phase inverter: a volume at each of its grids
    C ("C6", "pi~", "V2.g1", 10e-9), C ("C10", "V2.g2", "0", 10e-9), R ("R9", "V2.g1", "V2.j", 1e6), R ("R11", "V2.g2", "V2.j", 1e6), R ("R10", "V2.k", "V2.j", 1200.0), R ("R8", "V2.j", "0", 47e3),
    triode ("V2A", "12AX7", "V2.a", "V2.g1", "V2.k"), triode ("V2B", "12AX7", "V2.b", "V2.g2", "V2.k"), R ("R17", "BP", "V2.a", 100e3), R ("R18", "BP", "V2.b", 100e3),
    C ("C7", "V2.a", "OUT.d1", 10e-9).charges ("OUT.V1", false).on (way, nor), C ("C9", "V2.b", "OUT.d2", 10e-9).charges ("OUT.V2", false).on (way, nor), C ("C7v", "V2.a", "OUT.d2", 10e-9).charges ("OUT.V2", false).on (way, vib), C ("C9v", "V2.b", "OUT.d1", 10e-9).charges ("OUT.V1", false).on (way, vib),
    rheostat ("VR3", "OUT.d1", "cu", 250e3, Law::audio15, cut, true), C ("C11", "cu", "OUT.d2", 5e-9), R ("R19", "OUT.d1", "0", 220e3), R ("R20", "OUT.d2", "0", 220e3),
    R ("R21", "OUT.d1", "OUT.g1", 1500.0), R ("R23", "OUT.d2", "OUT.g2", 1500.0), R ("R22", "OUT.k", "0", 130.0).idle(), C ("C12", "OUT.k", "0", 50e-6), R ("R24", "B2", "OUT.s1", 100.0), R ("R25", "B2", "OUT.s2", 100.0),
    pentode ("OUT.V1", "EL84", "OUT.p1", "OUT.g1", "OUT.k", "OUT.s1"), pentode ("OUT.V2", "EL84", "OUT.p2", "OUT.g2", "OUT.k", "OUT.s2"),
    transformer ("T1", "OUT.p1", "B1", "OUT.p2", "spk", 11.18, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

const LaneData kLane { { "amp.chapel-fifteen", "Chapel Fifteen", "Vox AC15 (1961), both channels",
    "Channel II with its EF86 and channel I, Vib/Trem, solved from the works drawing of the third circuit with the changes of February 1961. The vibrato is the original one: two networks that turn the phase, and a double triode that wanders between them, driven by an oscillator that is solved from its parts; Tremolo grounds one of the two. The three speeds, slow to fast, are the 1M, 560k and 330k of the drawing. Supply voltage, choke and output transformer are ours. Depth is a preset inside the amplifier; Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 270.0 }, "spk", "pi", 15.0, false, 4, -15.4, 15.2 },
    shown, derive, { way }, nullptr, &kShake };
} // namespace fifteen
} // namespace
const LaneData& chapelThirty() { return thirty::kLane; }
const LaneData& chapelFifteen() { return fifteen::kLane; }
} // namespace mr::amp::lane
