// Marshall Major, the 200 W heads with four KT88, both channels with their two jacks each. Three drawings, one for each place of Model:
//
//   1967 Lead, July 1970        importer's drawing 70-02-12
//   200 W, 1968                 "200 Watt Marshall Amp", 68 15 68-10, with a note of 600 V at the plates and -70 V of bias
//   1978 Bass, September 1970   importer's drawing 70-05-12
//
// The jacks, the first tube and the loudness dials are those of the 1959 (LaneLoudness.cpp). From the second tube on it is another amplifier:
//
//   * The tone network hangs on the plate of V2A, without a follower. The feedback of the whole power section comes back into the cathode of the same tube,
//     over 47k from the 16 ohm tap to 470 ohm, with the Presence dial across them, so treble and gain of that stage follow the loudspeaker.
//   * V2B splits the phase with 100k at its plate and 100k at its cathode, and gives nothing. An ECC82 with a common cathode resistor behind it
//     makes the volts for the output tubes.
//   * The screens of the KT88 hang on taps of the output transformer (ultra-linear): they follow their own plates, and the tubes work between pentode and triode.
//   * 1968: one cathode for both channels, no bright channel, 1.5k with only 20 nF across it in V2A and 56k and 250 pF in the tone network. 1967: a cathode for
//     each channel, 2.2 nF in the bright one with 500 pF past its mixing resistor, 33k and 500 pF. 1978: those of 1968 in front, and ten times the capacitors in front of
//     the output tubes.
// Ours: where the taps sit (43 of 100 turns), 2 kOhm from plate to plate and everything else about the output transformer, the resistance of the supply. A tap is
// a voltage behind the screen resistors here; what the screens draw does not come back into the winding. The grid resistors of the ECC82 are printed as 270 ohm in 1970 and as
// 270k in 1968; the first is taken for a slip. 100 ohm at each plate (1968) and what is written by hand into that drawing are left out.
// The drawing of 1968 has -70 V of bias by hand; -86 V stands here, with which the tubes draw a sensible 48 mA each.
// No manual was found: names and order of the controls are those of the 1959.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, volumeII, volumeI, treble, middle, bass, presence, model, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown };
constexpr unsigned highI = 1, lowI = 2, highII = 4, lowII = 8, jumped = 16;
constexpr unsigned lead = 1, early = 2, low = 4, oneCathode = early | low, year70 = lead | low;

const Knob kKnobs[] = {
    { "channel", "Input", Unit::choice, 0.0f, "I High|I Low|II High|II Low|I + II jumped" },
    { "volumeII", "Normal Loudness 2", Unit::none, 6.0f }, { "volumeI", "High Treble Loudness 1", Unit::none, 6.5f }, { "treble", "Treble", Unit::none, 5.5f }, { "middle", "Middle", Unit::none, 6.5f }, { "bass", "Bass", Unit::none, 5.0f }, { "presence", "Presence", Unit::none, 4.0f },
    { "model", "Model", Unit::choice, 0.0f, "1967 Lead, 1970|200 W, 1968|1978 Bass, 1970" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
};
void derive (const float*, float*) {}

const Part kParts[] = {
    // At the transformer, behind 1.8k for the driver, behind 25k for the second tube, behind 10k for the first
    V ("HT", "B1", 600.0), C ("PS.C1", "B1", "0", 187.5e-6).on (model, year70), C ("PS.C1b", "B1", "0", 175e-6).on (model, early), R ("PS.R1", "B1", "B2", 1800.0), C ("PS.C2", "B2", "0", 100e-6).on (model, year70), C ("PS.C2b", "B2", "0", 50e-6).on (model, early), R ("PS.RB", "B2", "0", 112e3),
    R ("PS.R2", "B2", "BF", 25e3), C ("PS.C3", "BF", "0", 50e-6).on (model, year70), C ("PS.C3b", "BF", "0", 32e-6).on (model, early), R ("PS.RB2", "BF", "0", 100e3), R ("PS.R3", "BF", "BV", 10e3), C ("PS.C4", "BV", "0", 50e-6).on (model, year70), C ("PS.C4b", "BV", "0", 32e-6).on (model, early),

    // The four jacks and the cable between them as in LaneLoudness.cpp
    R ("Rin", "in", "0", 1e6),
    R ("J1h", "in", "gt", 34e3).on (channel, highI), R ("J1l", "in", "gt", 68e3).on (channel, lowI | jumped), R ("J1g", "gt", "0", 68e3).on (channel, lowI), R ("J1o", "gt", "0", 34e3).on (channel, highII | lowII),
    R ("J2h", "in", "gn", 34e3).on (channel, highII), R ("J2l", "in", "gn", 68e3).on (channel, lowII), R ("J2g", "gn", "0", 68e3).on (channel, lowII), R ("J2o", "gn", "0", 34e3).on (channel, highI | lowI),
    R ("JC1", "gt", "gn", 104.312e3).on (channel, jumped), R ("JC2", "gt", "0", 3.068e6).on (channel, jumped), R ("JC3", "gn", "0", 1.534e6).on (channel, jumped),

    triode ("V1B", "12AX7", "pt", "gt", "kt").on (model, lead), triode ("V1B", "12AX7", "pt", "gt", "kn").on (model, oneCathode), triode ("V1A", "12AX7", "pn", "gn", "kn"), R ("V1B.Ra", "BV", "pt", 100e3), R ("V1A.Ra", "BV", "pn", 100e3),
    R ("V1B.Rk", "kt", "0", 2700.0), C ("V1B.Ck", "kt", "0", 0.68e-6), R ("V1A.Rk", "kn", "0", 820.0), C ("V1A.Ck", "kn", "0", 250e-6),
    C ("CT", "pt", "tt", 2.2e-9).on (model, lead), C ("CTb", "pt", "tt", 22e-9).on (model, oneCathode), pot ("VOL1", "0", "wt", "tt", 1e6, Law::audio15, volumeI), R ("MIX1", "wt", "g3", 470e3), C ("CMX", "wt", "g3", 500e-12).on (model, year70),
    C ("CN", "pn", "tn", 22e-9), pot ("VOL2", "0", "wn", "tn", 1e6, Law::audio15, volumeII), R ("MIX2", "wn", "g3", 470e3),

    // The second tube, with the feedback in its cathode, and the tone network at its plate
    triode ("V2A", "12AX7", "p3", "g3", "k3"), R ("V2A.Ra", "BF", "p3", 100e3), R ("V2A.Rk", "k3", "fb", 470.0).on (model, year70), C ("V2A.Ck", "k3", "fb", 25e-6).on (model, year70), R ("V2A.Rkb", "k3", "fb", 1500.0).on (model, early), C ("V2A.Ckb", "k3", "fb", 20e-9).on (model, early),
    R ("RT", "fb", "0", 470.0).on (model, year70), R ("RTb", "fb", "0", 390.0).on (model, early), R ("RFB", "spk", "fb", 47e3), pot ("PRES", "0", "pw", "fb", 5e3, Law::linear, presence), C ("CPR", "pw", "0", 0.68e-6),
    C ("TS.Ct", "p3", "th", 500e-12).on (model, lead), R ("TS.Rs", "p3", "tx", 33e3).on (model, lead), C ("TS.Ctb", "p3", "th", 250e-12).on (model, oneCathode), R ("TS.Rsb", "p3", "tx", 56e3).on (model, oneCathode), C ("TS.Cb", "tx", "tl", 22e-9), C ("TS.Cm", "tx", "mw", 22e-9),
    pot ("TS.T", "tl", "to", "th", 250e3, Law::linear, treble), rheostat ("TS.B", "tl", "tm", 1e6, Law::audio15, bass), pot ("TS.M", "0", "mw", "tm", 25e3, Law::linear, middle), master ("MASTER", "to", "to~"),

    // One half splits the phase, the ECC82 drives
    C ("CS", "to~", "g4", 22e-9), R ("V2B.Rg", "g4", "j4", 1e6), triode ("V2B", "12AX7", "p4", "g4", "k4"), R ("V2B.Ra", "BF", "p4", 100e3), R ("V2B.Rk", "k4", "j4", 2700.0).on (model, year70), R ("V2B.Rkb", "k4", "j4", 2200.0).on (model, early), R ("V2B.Rl", "j4", "0", 100e3),
    C ("C5", "p4", "ga", 47e-9), C ("C6", "j4", "gb", 47e-9), R ("V3A.Rg", "ga", "0", 270e3), R ("V3B.Rg", "gb", "0", 270e3), triode ("V3A", "12AU7", "pa", "ga", "kd"), triode ("V3B", "12AU7", "pb", "gb", "kd"), R ("V3.Rk", "kd", "0", 1500.0).on (model, year70), R ("V3.Rkb", "kd", "0", 2700.0).on (model, early),
    R ("V3A.Ra", "B2", "pa", 47e3).on (model, year70), R ("V3B.Ra", "B2", "pb", 47e3).on (model, year70), R ("V3A.Rab", "B2", "pa", 39e3).on (model, early), R ("V3B.Rab", "B2", "pb", 39e3).on (model, early),

    C ("OUT.C1", "pa", "OUT.d1", 47e-9).on (model, lead | early).charges ("OUT.V1", false), C ("OUT.C2", "pb", "OUT.d2", 47e-9).on (model, lead | early).charges ("OUT.V2", false), C ("OUT.C1b", "pa", "OUT.d1", 470e-9).on (model, low), C ("OUT.C2b", "pb", "OUT.d2", 470e-9).on (model, low),
    V ("OUT.VB", "bias", -70.0, -86.0).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 68e3), R ("OUT.Rg2", "OUT.d2", "bias", 68e3), R ("OUT.Rs1", "OUT.d1", "OUT.g1", 2800.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 2800.0),
    // The taps: 125 ohm for two screens, between the plate (43 parts) and the middle of the winding (57)
    gain ("UL1", "OUT.p1", "OUT.u1", 1.0), gain ("UL2", "OUT.p2", "OUT.u2", 1.0), R ("OUT.Ra1", "OUT.u1", "OUT.s1", 290.7), R ("OUT.Rb1", "B1", "OUT.s1", 219.3), R ("OUT.Ra2", "OUT.u2", "OUT.s2", 290.7), R ("OUT.Rb2", "B1", "OUT.s2", 219.3),
    pentode ("OUT.V1", "KT88", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "KT88", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B1", "OUT.p2", "spk", 5.59, 30.0, 0.010, 45.0), R ("RL", "spk", "0", 16.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == shown);

const LaneData kLane { { "amp.london-200", "London 200", "Marshall Major 200 W: 1967 Lead, 1978 Bass and the head of 1968",
    "Both channels with their four jacks, solved from three drawings, one for each place of Model: the 1967 Lead and the 1978 Bass of 1970 and the 200 W head of 1968. The tone network hangs on the plate of the second tube, whose cathode takes the feedback of the power section; a tube that only splits the phase, an ECC82 that drives, and four KT88 at 600 V whose screens follow the plates over taps of the output transformer. Low jacks take half of the signal, and I + II jumped is a cable from the low jack of I to the high one of II. Not on the drawings, and ours: where the taps sit, the output transformer, the resistance of the supply. Output for 16 ohm. Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 40.0 }, "spk", "to", 200.0, false, 4, -12.6, -6.3 },
    shown, derive, { model } };
} // namespace
const LaneData& london200() { return kLane; }
} // namespace mr::amp::lane
