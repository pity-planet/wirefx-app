// Marshall 1974, the 18 W 1x12 combo of 1965, both channels with their two jacks each, and its tremolo. From two drawings that people have
// made of the originals: a handwritten one, "18 Watt Amplifier 1958, 1973, 1974", and a redrawn one, revision 5 of 2001, with 325, 300 and
// 280 V along the supply. Where they differ the second one is taken: 47k below the phase inverter (56k in the other), 125 ohm in the
// output cathodes (100), 10 nF at the tone control of the first channel (0.1 uF), the output transformer at the reservoir.
//
// Nothing here is that of the larger Marshalls: no cathode follower, no tone network of three dials, no feedback. Each channel is one
// stage, and each has its own grid of the phase inverter.
//   * Normal: both halves of V1 side by side on one 100k. The high jack drives the two of them, the low jack one; the other then only loads
//     it. (So the redrawn sheet. In the handwritten one each jack has a half of its own, and the manual of the reissue calls the two alike.) The Tone control stands with its wiper on ground: to one side 10 nF take the treble away, to the other 100k take the bass.
//   * Tremolo: V3A gets its supply from the plate of V3B through 220k and stands on the same cathode. When V3B swings, V3A gets more and
//     less volts and is pushed towards its end by its own cathode. The Intensity control is the foot of that cathode. LaneThrob.h solves the
//     two tubes at the slow pace; here V3A plays the guitar between the two moving voltages. Its Tone and Volume share one wiper.
// In the amplifier the second channel leads to the second grid of the phase inverter. Here the channel that is played comes in at the first
// one and the outputs change places: the inverter has 100k on both sides, so that is the same circuit seen from behind.
// Panel, order of the controls and the way they turn from the manual of the reissue, pages 4 and 5. The cable between the channels that page
// 5 describes is not here: on both drawings the two channels drive opposite grids, so they would take from each other.
// Ours: the output transformer, the resistance of the EZ81, the taper of the speed control.
#include "LaneThrob.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, volumeN, toneN, volumeT, toneT, intensity, speed, pedal, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown };
constexpr unsigned hiN = 1, loN = 2, hiT = 4, loT = 8, nor = hiN | loN, trem = hiT | loT;

const Knob kKnobs[] = {
    { "channel", "Input", Unit::choice, 0.0f, "Normal Hi|Normal Lo|Tremolo Hi|Tremolo Lo" },
    { "volumeNormal", "Normal Volume", Unit::none, 5.0f }, { "toneNormal", "Normal Tone", Unit::none, 6.0f }, { "volumeTremolo", "Tremolo Volume", Unit::none, 6.0f }, { "toneTremolo", "Tremolo Tone", Unit::none, 5.0f },
    { "intensity", "Intensity", Unit::none, 5.0f }, { "speed", "Speed", Unit::none, 5.0f }, { "pedal", "Tremolo pedal", Unit::choice, 1.0f, "Off|On" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_jack", "", Unit::choice, 0.0f, "1|2|3|4" },
};
constexpr int jack = shown;
void derive (const float* f, float* inner) { inner[0] = f[channel]; }

constexpr double kPlate = 183.0, kCathode = 1.35, kBehind = 38e3;
std::unique_ptr<Sweep> make() { return makeCathodeSweep ({ 280.0, kPlate, kCathode, kBehind, speed, intensity, pedal, channel, trem }); }
const Shake kShake { make, { "trp", "trk" }, nullptr, nullptr, 0.0, 0 };

const Part kParts[] = {
    V ("HT", "B1", 325.0), C ("PS.C20a", "B1", "0", 32e-6), R ("PS.R5", "B1", "B2", 1500.0), C ("PS.C20b", "B2", "0", 16e-6), R ("PS.R6", "B2", "B3", 8200.0), C ("PS.C2", "B3", "0", 16e-6),
    // the channel that is not played still draws its current
    R ("PS.V1", "B3", "0", 210e3).on (jack, trem), R ("PS.V3", "B3", "0", 290e3),
    R ("Rin", "in", "0", 1e6),

    // Normal. The guitar goes straight to the grids; 1k only keeps them apart from the jack for the solver
    R ("J2", "in", "g1", 1e3).on (jack, nor), triode ("V1", "12AX7", "p1", "g1", "k1", 2.0).on (jack, hiN), triode ("V1", "12AX7", "p1", "g1", "k1").on (jack, loN), triode ("V1B", "12AX7", "p1", "gz", "k1").on (jack, loN), R ("J2.0", "gz", "0", 1e3),
    R ("R7", "B3", "p1", 100e3).on (jack, nor), R ("R2", "k1", "0", 820.0).on (jack, nor), C ("C11", "k1", "0", 50e-6).on (jack, nor),
    C ("C6", "p1", "tc", 10e-9).on (jack, nor), pot ("R30", "tc", "0", "tr", 500e3, Law::audio15, toneN).on (jack, nor), R ("R1", "tr", "vt", 100e3).on (jack, nor), C ("C5", "p1", "vt", 5e-9).on (jack, nor), pot ("R31", "0", "vw", "vt", 500e3, Law::audio15, volumeN).on (jack, nor), R ("PI.n", "vw", "pi", 1.0).on (jack, nor),

    // Tremolo. V3B with its 100k is a source of 38k with 50 nF across it, the cathode one of 39 ohm: 50 uF at 80 Hz
    R ("J4", "in", "gt", 34e3).on (jack, hiT), R ("R27", "in", "gt", 68e3).on (jack, loT), R ("R28", "gt", "0", 68e3).on (jack, loT),
    V ("SW.V3Bp", "trp", kPlate), R ("V3B.rp", "trp", "tp", kBehind).on (jack, trem), C ("C7", "tp", "0", 50e-9).on (jack, trem), V ("SW.V3Bk", "trk", kCathode), R ("V3B.rk", "trk", "kt", 39.0).on (jack, trem),
    triode ("V3A", "12AX7", "pt", "gt", "kt").on (jack, trem), R ("R12", "tp", "pt", 220e3).on (jack, trem), C ("C15", "pt", "x1", 5e-9).on (jack, trem), R ("R29", "x1", "0", 470e3).on (jack, trem), C ("C12", "x1", "tt", 5e-9).on (jack, trem),
    pot ("R35", "0", "tw", "tt", 500e3, Law::audio15, volumeT).on (jack, trem), C ("C14", "tt", "ta", 470e-12).on (jack, trem), pot ("R34", "tb", "tw", "ta", 500e3, Law::audio15, toneT).on (jack, trem), C ("C13", "tb", "0", 5e-9).on (jack, trem), R ("PI.t", "tw", "pi", 1.0).on (jack, trem),

    // Phase inverter. Behind the other grid stands the volume control of the channel that rests
    C ("C1", "pi~", "V2.g1", 10e-9).on (jack, nor), C ("C18", "pi~", "V2.g1", 22e-9).on (jack, trem), C ("C18o", "V2.g2", "ow", 22e-9).on (jack, nor), C ("C1o", "V2.g2", "ow", 10e-9).on (jack, trem),
    pot ("R35o", "0", "ow", "ot", 500e3, Law::audio15, volumeT).on (jack, nor), R ("Ro.t", "ot", "0", 330e3).on (jack, nor), pot ("R31o", "0", "ow", "ot", 500e3, Law::audio15, volumeN).on (jack, trem), R ("Ro.n", "ot", "0", 82e3).on (jack, trem),
    R ("R9", "V2.g1", "V2.j", 470e3), R ("R23", "V2.g2", "V2.j", 470e3), R ("R13", "V2.k", "V2.j", 820.0), R ("R17", "V2.j", "0", 47e3),
    triode ("V2A", "12AX7", "V2.a", "V2.g1", "V2.k"), triode ("V2B", "12AX7", "V2.b", "V2.g2", "V2.k"), R ("R18", "B3", "V2.a", 100e3), R ("R19", "B3", "V2.b", 100e3),
    C ("C16", "V2.a", "OUT.d1", 10e-9).charges ("OUT.V4", false).on (jack, nor), C ("C17", "V2.b", "OUT.d2", 10e-9).charges ("OUT.V5", false).on (jack, nor), C ("C16t", "V2.a", "OUT.d2", 10e-9).charges ("OUT.V5", false).on (jack, trem), C ("C17t", "V2.b", "OUT.d1", 10e-9).charges ("OUT.V4", false).on (jack, trem),

    // Two EL84 on one cathode resistor and one screen resistor
    R ("R15", "OUT.d1", "0", 470e3), R ("R16", "OUT.d2", "0", 470e3), R ("R21", "OUT.d1", "OUT.g1", 8200.0), R ("R22", "OUT.d2", "OUT.g2", 8200.0), R ("R20", "OUT.k", "0", 125.0).idle(), C ("C3", "OUT.k", "0", 50e-6), R ("R25", "B2", "OUT.s", 100.0),
    pentode ("OUT.V4", "EL84", "OUT.p1", "OUT.g1", "OUT.k", "OUT.s"), pentode ("OUT.V5", "EL84", "OUT.p2", "OUT.g2", "OUT.k", "OUT.s"),
    transformer ("T2", "OUT.p1", "B1", "OUT.p2", "spk", 11.18, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0),
    master ("MASTER", "pi", "pi~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == jack + 1);

const LaneData kLane { { "amp.london-eighteen", "London Eighteen", "Marshall 1974 18 W combo, both channels and tremolo",
    "Both channels with their four jacks, solved from two drawings that were made of original amplifiers. Each channel is one stage in front of its own grid of the phase inverter: no tone network of three dials, no feedback, two EL84. Normal plays both halves of its tube in the high jack and one in the low jack, as one of the drawings has it. The tremolo is the original one: the tube beside the first stage swings, gives it its plate voltage and shares its cathode, whose foot is the Intensity control; both are solved from their parts. The voltages of 325, 300 and 280 V are those of one drawing. Output transformer, the resistance of the EZ81 and the taper of the speed control are ours. Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 280.0 }, "spk", "pi", 18.0, false, 4, -16.5, 10.6 },
    shown, derive, { jack }, nullptr, &kShake };
} // namespace
const LaneData& londonEighteen() { return kLane; }
} // namespace mr::amp::lane
