// Marshall 1959 and 1987, the lead heads with 100 and 50 W, both channels with their two jacks each. The two are one preamplifier in front of
// two power sections, so they are one block with a switch for the model, and each place of it is a drawing of its own:
//
//   1959, about 1967          "100 Watt Amplifier, Type #2, c. 1967", by hand, with voltages (460, 375, 300 and 270 V)
//   1959, July 1970           importer's drawing 70-6-11, four EL34
//   1959 Mark II for America  importer's drawing 70-6-11 with four 6550
//   1987, July 1970           importer's drawing 70-19-11, two EL34, checked against a redrawn sheet of 1997
//   1987 Mark II for America  importer's drawing 70-23-11, two 6550
//
// 1967: one cathode for both channels, 22 nF and nothing else in the high treble channel, so that both are alike, 56k and 250 pF in front of the tone network,
// 0.1 uF in front of the output tubes, feedback from the 16 ohm tap through 27k, small filters. 1970: a cathode for each channel, 2.2 nF
// and 5 nF in the high treble channel, 33k and 500 pF, 22 nF in front of the output tubes, 20k behind the output section, 47k from the
// 8 ohm tap (4 ohm in the 1959 Mark II), 5.6k in front of every grid of the 1959 and nothing there in the 1987. Mark II: 6550 with small
// resistors at their grids, and other presence controls. Names and order of the controls from the manual of the 1987's reissue, front panel
// functions, pages 6 and 7, which also have the cable between the channels.
//
// The jacks are there as they are wired: the high one feeds the grid through both 68k side by side, the low one through one of them while
// the other one stands to ground. A cable from the low jack of channel I to the high one of channel II carries what is left behind two 68k.
// The 50 W head plays one cabinet of 16 ohm, the 100 W head two of them at 8: one and the same ratio of the transformer.
// Ours: every voltage of 1970, all grid voltages, the output transformers, the choke (20 H are printed in 1967), the resistance behind the
// rectifier. The feedback resistors of 1970 have a second value in brackets on the drawings, which is not used.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, volumeII, volumeI, treble, middle, bass, presence, model, masterVolume, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown };
constexpr unsigned highI = 1, lowI = 2, highII = 4, lowII = 8, jumped = 16;
constexpr unsigned early = 1, super70 = 2, superUs = 4, lead70 = 8, leadUs = 16, late = super70 | superUs | lead70 | leadUs, hundred = early | super70 | superUs, fifty = lead70 | leadUs, el34 = early | super70 | lead70, us6550 = superUs | leadUs;

const Knob kKnobs[] = {
    { "channel", "Input", Unit::choice, 0.0f, "I High|I Low|II High|II Low|I + II jumped" },
    { "volumeII", "Normal Loudness 2", Unit::none, 5.5f }, { "volumeI", "High Treble Loudness 1", Unit::none, 5.5f }, { "treble", "Treble", Unit::none, 6.0f }, { "middle", "Middle", Unit::none, 6.0f }, { "bass", "Bass", Unit::none, 4.0f }, { "presence", "Presence", Unit::none, 4.0f },
    { "model", "Model", Unit::choice, 1.0f, "1959, 100 W, 1967|1959, 100 W, 1970|1959 Mark II, USA|1987, 50 W, 1970|1987 Mark II, USA" },
    { "masterVolume", "Master", Unit::none, 10.0f }, { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
};
void derive (const float*, float*) {}
const double kSourceOhms[] = { 42.0, 42.0, 42.0, 72.0, 72.0 };

const Part kParts[] = {
    // The filters: at the rectifier, behind the choke, at the phase inverter, at the second and at the first tube
    V ("HT", "B1", 460.0).on (model, hundred), V ("HT.50", "B1", 445.0).on (model, fifty), L ("PS.CH", "B1", "B2", 5.0, 100.0),
    C ("PS.C1", "B1", "0", 32e-6).on (model, early), C ("PS.C1b", "B1", "0", 50e-6).on (model, super70 | superUs), C ("PS.C1c", "B1", "0", 100e-6).on (model, fifty),
    C ("PS.C2", "B2", "0", 16e-6).on (model, early), C ("PS.C2b", "B2", "0", 50e-6).on (model, late), R ("PS.RB", "B2", "0", 112e3).on (model, super70 | superUs),
    R ("PS.R1", "B2", "BP", 8200.0).on (model, early), R ("PS.R1b", "B2", "BP", 20e3).on (model, late), C ("PS.C3", "BP", "0", 32e-6).on (model, early), C ("PS.C3b", "BP", "0", 100e-6).on (model, super70 | superUs), C ("PS.C3c", "BP", "0", 50e-6).on (model, fifty),
    R ("PS.R2", "BP", "BF", 10e3), C ("PS.C4", "BF", "0", 32e-6).on (model, early), C ("PS.C4b", "BF", "0", 50e-6).on (model, late), R ("PS.R3", "BF", "BV", 10e3), C ("PS.C5", "BV", "0", 32e-6).on (model, early), C ("PS.C5b", "BV", "0", 50e-6).on (model, late),

    // The four jacks. An open one stands on ground
    R ("Rin", "in", "0", 1e6),
    R ("J1h", "in", "gt", 34e3).on (channel, highI), R ("J1l", "in", "gt", 68e3).on (channel, lowI | jumped), R ("J1g", "gt", "0", 68e3).on (channel, lowI), R ("J1o", "gt", "0", 34e3).on (channel, highII | lowII),
    R ("J2h", "in", "gn", 34e3).on (channel, highII), R ("J2l", "in", "gn", 68e3).on (channel, lowII), R ("J2g", "gn", "0", 68e3).on (channel, lowII), R ("J2o", "gn", "0", 34e3).on (channel, highI | lowI),
    // the cable: 68k, 1M to ground, 34k, written as the triangle that does the same without a node of its own
    R ("JC1", "gt", "gn", 104.312e3).on (channel, jumped), R ("JC2", "gt", "0", 3.068e6).on (channel, jumped), R ("JC3", "gn", "0", 1.534e6).on (channel, jumped),

    // Both channels on one cathode in 1967, each on its own in 1970
    triode ("V1B", "12AX7", "pt", "gt", "kn").on (model, early), triode ("V1B", "12AX7", "pt", "gt", "kt").on (model, late), triode ("V1A", "12AX7", "pn", "gn", "kn"), R ("V1B.Ra", "BV", "pt", 100e3), R ("V1A.Ra", "BV", "pn", 100e3),
    R ("V1B.Rk", "kt", "0", 2700.0), C ("V1B.Ck", "kt", "0", 0.68e-6), R ("V1A.Rk", "kn", "0", 820.0), C ("V1A.Ck", "kn", "0", 250e-6).on (model, hundred), C ("V1A.Ckb", "kn", "0", 320e-6).on (model, fifty),
    C ("CT", "pt", "tt", 22e-9).on (model, early), C ("CTb", "pt", "tt", 2.2e-9).on (model, late), pot ("VOL1", "0", "wt", "tt", 1e6, Law::audio15, volumeI), C ("CBR", "tt", "wt", 5e-9).on (model, late), R ("MIX1", "wt", "g3", 470e3), C ("CMX", "wt", "g3", 500e-12).on (model, late),
    C ("CN", "pn", "tn", 22e-9), pot ("VOL2", "0", "wn", "tn", 1e6, Law::audio15, volumeII), R ("MIX2", "wn", "g3", 470e3),

    triode ("V2A", "12AX7", "p3", "g3", "k3"), R ("V2A.Ra", "BF", "p3", 100e3), R ("V2A.Rk", "k3", "0", 820.0).on (model, el34 | leadUs), R ("V2A.Rkb", "k3", "0", 1000.0).on (model, superUs), C ("V2A.Ck", "k3", "0", 0.68e-6).on (model, super70 | fifty), triode ("V2B", "12AX7", "BF", "p3", "kf"), R ("V2B.Rk", "kf", "0", 100e3),
    C ("TS.Ct", "kf", "th", 250e-12).on (model, early), R ("TS.Rs", "kf", "tx", 56e3).on (model, early), C ("TS.Ctb", "kf", "th", 500e-12).on (model, late), R ("TS.Rsb", "kf", "tx", 33e3).on (model, late), C ("TS.Cb", "tx", "tl", 22e-9), C ("TS.Cm", "tx", "mw", 22e-9),
    pot ("TS.T", "tl", "to", "th", 250e3, Law::linear, treble), rheostat ("TS.B", "tl", "tm", 1e6, Law::audio15, bass), pot ("TS.M", "0", "mw", "tm", 25e3, Law::linear, middle),

    C ("V3.Ci", "to~", "V3.g1", 22e-9), R ("V3.Rg1", "V3.g1", "V3.j", 1e6), R ("V3.Rg2", "V3.g2", "V3.j", 1e6), R ("V3.Rk", "V3.k", "V3.j", 470.0), R ("V3.Rt", "V3.j", "fb", 10e3), C ("V3.C2", "V3.g2", "fb", 100e-9),
    triode ("V3A", "12AX7", "V3.a", "V3.g1", "V3.k"), triode ("V3B", "12AX7", "V3.b", "V3.g2", "V3.k"), R ("V3.Ra", "BP", "V3.a", 82e3), R ("V3.Rb", "BP", "V3.b", 100e3), C ("V3.Cab", "V3.a", "V3.b", 47e-12),

    // Feedback: the tap as the loudspeaker at 8 (1959) or 16 ohm (1987) sees it
    gain ("TAP.h", "spk", "tap", 1.41421).on (model, early), gain ("TAP.s", "spk", "tap", 1.0).on (model, super70), gain ("TAP.l", "spk", "tap", 0.70711).on (model, superUs | fifty), R ("RFB", "tap", "fb", 27e3).on (model, early), R ("RFBb", "tap", "fb", 47e3).on (model, late),
    pot ("PRES", "0", "pw", "fb", 5e3, Law::linear, presence).on (model, el34 | superUs), C ("CPR", "pw", "0", 100e-9).on (model, el34), C ("CPR.S", "pw", "0", 0.68e-6).on (model, us6550), R ("PRES.S", "pw", "0", 4700.0).on (model, superUs),
    R ("PRES.F", "fb", "0", 4700.0).on (model, leadUs), rheostat ("PRES.U", "fb", "pw", 5e3, Law::linear, presence, true).on (model, leadUs),

    // Two capacitors at one place share their memory, so it is enough that the first one is charged by the grids
    C ("OUT.C1", "V3.a", "OUT.d1", 100e-9).on (model, early).charges ("OUT.V1", false), C ("OUT.C2", "V3.b", "OUT.d2", 100e-9).on (model, early).charges ("OUT.V2", false), C ("OUT.C1b", "V3.a", "OUT.d1", 22e-9).on (model, late), C ("OUT.C2b", "V3.b", "OUT.d2", 22e-9).on (model, late),
    V ("OUT.VB", "bias", -44.0).on (model, early | super70).idle(), V ("OUT.VBl", "bias", -42.0).on (model, lead70).idle(), V ("OUT.VBu", "bias", -53.0).on (model, us6550).idle(),
    R ("OUT.Rg1", "OUT.d1", "bias", 220e3).on (model, el34), R ("OUT.Rg2", "OUT.d2", "bias", 220e3).on (model, el34), R ("OUT.Rg1s", "OUT.d1", "bias", 82e3).on (model, superUs), R ("OUT.Rg2s", "OUT.d2", "bias", 82e3).on (model, superUs), R ("OUT.Rg1u", "OUT.d1", "bias", 150e3).on (model, leadUs), R ("OUT.Rg2u", "OUT.d2", "bias", 150e3).on (model, leadUs),
    // Two tubes a side stand for one another: half of what each has in front of grid and screen
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 900.0).on (model, early), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 900.0).on (model, early), R ("OUT.Rs1b", "OUT.d1", "OUT.g1", 2800.0).on (model, super70 | superUs), R ("OUT.Rs2b", "OUT.d2", "OUT.g2", 2800.0).on (model, super70 | superUs), R ("OUT.Rs1o", "OUT.d1", "OUT.g1", 1.0).on (model, fifty), R ("OUT.Rs2o", "OUT.d2", "OUT.g2", 1.0).on (model, fifty),
    R ("OUT.Rc1", "B2", "OUT.s1", 500.0).on (model, hundred), R ("OUT.Rc2", "B2", "OUT.s2", 500.0).on (model, hundred), R ("OUT.Rc1l", "B2", "OUT.s1", 5.0).on (model, lead70), R ("OUT.Rc2l", "B2", "OUT.s2", 5.0).on (model, lead70), R ("OUT.Rc1u", "B2", "OUT.s1", 1000.0).on (model, leadUs), R ("OUT.Rc2u", "B2", "OUT.s2", 1000.0).on (model, leadUs),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (model, early | super70), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (model, early | super70), pentode ("OUT.V1", "6550", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (model, superUs), pentode ("OUT.V2", "6550", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (model, superUs),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1").on (model, lead70), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2").on (model, lead70), pentode ("OUT.V1", "6550", "OUT.p1", "OUT.g1", "0", "OUT.s1").on (model, leadUs), pentode ("OUT.V2", "6550", "OUT.p2", "OUT.g2", "0", "OUT.s2").on (model, leadUs),
    // 3.4k from plate to plate for two tubes and 16 ohm, 1.7k for four and 8. The second cabinet of the 1959 is written down here, the first one comes from the frame
    transformer ("OT", "OUT.p1", "B1", "OUT.p2", "spk", 7.289, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 16.0).on (load, 3), R ("RL.2", "spk", "0", 16.0).on (load, 2).on (model, hundred),
    R ("S2.Re", "spk", "e0", 12.8).on (load, 1).on (model, hundred), L ("S2.Le", "e0", "e1", 1.2e-3, 0.0), R ("S2.Rl", "e0", "e1", 32.0), R ("S2.Rm", "e1", "0", 96.0), C ("S2.Cm", "e1", "0", 92.1e-6), L ("S2.Lm", "e1", "0", 33.95e-3, 0.0),
    master ("MASTER", "to", "to~"),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == shown);

const LaneData kLane { { "amp.london-lead", "London Lead", "Marshall 1959 and 1987 Super Lead, 100 W and 50 W, both channels",
    "Both channels with their four jacks, solved from five drawings, one for each place of Model: the 1959 of about 1967 with its printed voltages, the 1959 and the 1987 of July 1970 with EL34, and the Mark II of both for America with 6550. In the drawing of 1967 both channels are alike and share a cathode, with larger coupling capacitors in front of the output tubes; 1970 has the bright channel with little bass, and more gain in the middle. Low jacks take half of the signal, and I + II jumped is a cable from the low jack of I to the high one of II. The 1959 plays two cabinets at 8 ohm, the 1987 one at 16. No voltages are printed for 1970: the supplies, all grid voltages, the output transformers, the choke and the resistance of the supply are ours. Master to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 42.0, 42.0, model, kSourceOhms }, "spk", "to", 50.0, false, 4, -19.5, -15.8 },
    shown, derive, { model } };
} // namespace
const LaneData& londonLead() { return kLane; }
} // namespace mr::amp::lane
