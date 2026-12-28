// Mesa/Boogie Mark IV: Rhythm 1, Rhythm 2 and Lead with their own dials, the five-band equaliser, the reverb and the switches of the
// power section, from the makers' five sheets of 1992. What those leave open: the supply chain (its voltages are those of the Mark IIC+
// sheet; 60 uF for the third filter are ours, with less it motorboats at 80 Hz once everything stands at 10), bias, output transformer, the springs. The output pair on the inner taps of the transformer is put on the same taps as the
// other one.
//
// Its nearest relative by circuit is amp.cascade-two, the Mark IIC+: the Lead channel has nearly all of its parts at the same places, as in the
// two real amplifiers, and some values of that one were read from this drawing. Three channels with dials of their own, the masters that
// short the signal, the switched presence, reverb and power switches are only here.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, bright1, treble1, presence1, master1, gain2, fat2, treble2, presence2, shift2, master2, bassR, middleR, gain3, fat3, treble3, bass3, middle3, presence3, shift3, driveL, bright3, master3,
       output, eqOn, eq80, eq240, eq750, eq2200, eq6600, reverbDial, midGain, tubes, simul, tweed, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, out, fat, lamp, mids };
constexpr unsigned r1 = 1, r2 = 2, ld = 4, rhythm = r1 | r2;
constexpr unsigned both = 1, bothTriode = 2, outer = 4, outerTriode = 8;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 2.0f, "Rhythm 1|Rhythm 2|Lead" },
    { "gain1", "R1 Gain", Unit::none, 6.0f }, { "bright1", "R1 Pull Bright", Unit::choice, 0.0f, "Off|On" }, { "treble1", "R1 Treble", Unit::none, 6.5f }, { "presence1", "R1 Presence", Unit::none, 5.0f }, { "master1", "R1 Master", Unit::none, 5.0f },
    { "gain2", "R2 Gain", Unit::none, 7.5f }, { "fat2", "R2 Pull Fat", Unit::choice, 0.0f, "Off|On" }, { "treble2", "R2 Treble", Unit::none, 7.0f }, { "presence2", "R2 Presence", Unit::none, 5.0f }, { "shift2", "R2 Pull Shift", Unit::choice, 0.0f, "Off|On" }, { "master2", "R2 Master", Unit::none, 4.0f },
    { "bassR", "R1 + R2 Bass", Unit::none, 3.5f }, { "middleR", "R1 + R2 Mid", Unit::none, 5.0f },
    { "gain3", "Lead Gain", Unit::none, 7.0f }, { "fat3", "Lead Pull Fat", Unit::choice, 0.0f, "Off|On" }, { "treble3", "Lead Treble", Unit::none, 7.0f }, { "bass3", "Lead Bass", Unit::none, 2.5f }, { "middle3", "Lead Mid", Unit::none, 5.0f },
    { "presence3", "Lead Presence", Unit::none, 5.0f }, { "shift3", "Lead Pull Shift", Unit::choice, 0.0f, "Off|On" }, { "driveLead", "Lead Drive", Unit::none, 6.0f }, { "bright3", "Lead Pull Bright", Unit::choice, 0.0f, "Off|On" }, { "master3", "Lead Master", Unit::none, 3.5f },
    { "output", "Output Level", Unit::none, 4.5f },
    { "eqOn", "Graphic EQ", Unit::choice, 0.0f, "Off|On" }, { "eq80", "80 Hz", Unit::none, 5.0f }, { "eq240", "240 Hz", Unit::none, 5.0f }, { "eq750", "750 Hz", Unit::none, 5.0f }, { "eq2200", "2200 Hz", Unit::none, 5.0f }, { "eq6600", "6600 Hz", Unit::none, 5.0f },
    { "reverb", "Reverb", Unit::none, 0.0f }, { "midGain", "Mid Gain", Unit::choice, 1.0f, "Off|On" }, { "tubes", "Outer valves", Unit::choice, 0.0f, "Pentode|Triode" }, { "simul", "Power section", Unit::choice, 0.0f, "Simul-Class|Class A" }, { "tweed", "Power", Unit::choice, 0.0f, "Full|Tweed" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 2.0f, "1|2|L" }, { "_out", "", Unit::choice, 0.0f, "SP|ST|AP|AT" }, { "_fat", "", Unit::choice, 0.0f, "0|1" }, { "_lamp", "", Unit::choice, 0.0f, "0|1|2|3" }, { "_mids", "", Unit::choice, 1.0f, "0|1" },
};
void derive (const float* f, float* inner)
{
    const int c = (int) (f[channel] + 0.5f);
    inner[way - shown] = (float) c; inner[out - shown] = f[tubes] + 2.0f * f[simul];
    inner[fat - shown] = c == 1 ? f[fat2] : c == 2 ? f[fat3] : 0.0f;
    inner[lamp - shown] = c == 0 ? f[bright1] : c == 1 ? f[shift2] : f[bright3] + 2.0f * f[shift3];
    inner[mids - shown] = c == 0 ? 0.0f : f[midGain];
}

// A 12AT7 through a transformer with 22k behind it, three springs, a 12AT7 with 150k.
const Tank kTank { "m1", "rvs", reverbDial, 220.0 / 690.0, 110.0, { "12AT7", 471.0, 22e3 + 1000.0, 40e3, 820.0 }, 1900.0, { { 0.0291, 4700.0 }, { 0.0359, 4400.0 }, { 0.0412, 4550.0 } }, 3, 2.7, 0.9, 0.7, 0.0003, { "12AT7", 435.0, 150e3, 75e3, 330.0 } };

const Part kParts[] = {
    V ("HT", "BA", 478.0).on (tweed, 1), V ("HT", "BA", 400.0).on (tweed, 2), C ("PS.C0", "BA", "0", 110e-6), L ("PS.L", "BA", "BB", 4.0, 100.0), C ("PS.CB", "BB", "0", 30e-6), R ("PS.RC", "BB", "BC", 7760.0), C ("PS.CC", "BC", "0", 60e-6), R ("PS.RD", "BC", "BD", 4210.0), C ("PS.CD", "BD", "0", 30e-6),
    R ("R391", "in", "0", 1e6), R ("Rw", "in", "g1", 1.0),
    triode ("V1A", "12AX7", "a.p", "g1", "a.k"), R ("R201", "BD", "a.p", 150e3), R ("R251", "a.k", "0", 1500.0), C ("C321", "a.k", "0", 0.47e-6), C ("C331", "a.k", "a.m", 2.2e-6), R ("R222", "a.m", "0", 22e3).on (way, r1 | ld), R ("LDR7", "a.m", "0", 200.0).on (way, r2),

    // Two tone networks with the same capacitors, one for the rhythm channels and one for Lead, stand here in one place with the dials of
    // the channel that is played; the load of the other one on the plate is left out. Rhythm 2 has a treble pot of its own over 68k
    C ("C12", "a.p", "t.h", 250e-12), C ("C32", "a.p", "t.f", 750e-12), R ("R352", "t.f", "t.h", 10e6), R ("LDR3", "t.f", "t.h", 200.0).on (fat, 2), R ("R212", "a.p", "t.x", 100e3), C ("C241", "t.x", "t.l", 100e-9), C ("C231", "t.x", "t.m", 47e-9),
    pot ("R1T", "t.l", "t.1", "t.h", 250e3, Law::linear, treble1).on (way, rhythm), rheostat ("RB", "t.l", "t.m", 250e3, Law::audio15, bassR).on (way, rhythm), rheostat ("RM", "t.m", "0", 10e3, Law::linear, middleR).on (way, rhythm),
    pot ("LT", "t.l", "t.1", "t.h", 250e3, Law::linear, treble3).on (way, ld), rheostat ("LB", "t.l", "t.m", 250e3, Law::audio15, bass3).on (way, ld), rheostat ("LM", "t.m", "0", 10e3, Law::linear, middle3).on (way, ld),
    pot ("R2T", "t.b", "t.2", "t.h", 250e3, Law::linear, treble2).on (way, r2), R ("R68", "t.b", "t.l", 68e3).on (way, r2),
    pot ("R1G", "0", "g2", "t.1", 1e6, Law::audio15, gain1).on (way, r1), C ("C120", "t.1", "g2", 120e-12).on (way, r1).on (lamp, 2), R ("R264", "g2", "0", 470e3).on (way, r1), pot ("LG", "0", "g2", "t.1", 1e6, Law::audio15, gain3).on (way, ld),
    R ("R1Gx", "t.1", "0", 1e6).on (way, r2), pot ("R2G", "0", "g2", "t.2", 1e6, Law::audio15, gain2).on (way, r2),

    triode ("V1B", "12AX7", "b.p", "g2", "b.k"), R ("R213", "BD", "b.p", 100e3), R ("R252", "b.k", "0", 1500.0), C ("C343", "b.k", "0", 15e-6),
    C ("C233", "b.p", "n1", 47e-9), R ("R214", "n1", "0", 100e3), R ("R102", "n1", "g3", 3.3e6), C ("C2", "n1", "g3", 20e-12), C ("C1", "g3", "0", 47e-12), R ("RY2", "n1", "g3", 1.0).on (way, r2), R ("R362", "g3", "0", 680e3).on (way, r1 | ld),
    triode ("V2A", "12AX7", "c.p", "g3", "c.k"), R ("R215", "BC", "c.p", 100e3), R ("R253", "c.k", "0", 1500.0), C ("C344", "c.k", "c.m", 15e-6), R ("R223", "c.m", "0", 22e3).on (way, r1 | ld), R ("RY2b", "c.m", "0", 1.0).on (way, r2), C ("C332", "c.k", "0", 2.2e-6).on (mids, 2),

    // The two lead stages stand in a loop from behind the second stage back to the grid of the third
    R ("R361", "n1", "dt", 680e3).on (way, ld), pot ("DRV", "0", "g4", "dt", 1e6, Law::audio15, driveL).on (way, ld), R ("R261", "g4", "0", 470e3).on (way, ld), C ("C3", "g4", "0", 120e-12).on (way, ld),
    triode ("V3A", "12AX7", "d.p", "g4", "d.k").on (way, ld), R ("R282", "BC", "d.p", 82e3).on (way, ld), R ("R255", "d.k", "0", 1500.0).on (way, ld), C ("C333", "d.k", "0", 2.2e-6).on (way, ld), C ("C222", "d.p", "d1", 20e-9).on (way, ld), R ("R275", "d1", "g5", 270e3).on (way, ld), R ("R105", "g5", "0", 68e3).on (way, ld), C ("C4", "g5", "0", 1e-9).on (way, ld),
    triode ("V3B", "12AX7", "e.p", "g5", "e.k").on (way, ld), R ("R276", "BC", "e.p", 270e3).on (way, ld), C ("C23", "BC", "e.p", 500e-12).on (way, ld), R ("R234", "e.k", "0", 3300.0).on (way, ld), C ("C311", "e.k", "e.m", 0.22e-6).on (way, ld), R ("R225", "e.m", "0", 22e3).on (way, ld), R ("LDB", "e.m", "0", 1.0).on (way, ld).on (lamp, 10),
    C ("C236", "e.p", "e1", 47e-9).on (way, ld), R ("R323", "e1", "g3", 220e3).on (way, ld), C ("C14", "e1", "g3", 250e-12).on (way, ld), R ("R216", "g3", "0", 100e3).on (way, ld), C ("C21", "g3", "0", 500e-12).on (way, ld),

    // Masters that short the signal: two in front of 150k, that of Rhythm 1 behind it and without the 4.7k
    C ("C234", "c.p", "m0", 47e-9), R ("R372", "m0", "m1", 47e3), rheostat ("LDM", "m1", "0", 100e3, Law::audio15, master3).on (way, ld), rheostat ("R2M", "m1", "0", 100e3, Law::audio15, master2).on (way, r2),
    R ("R203", "m1", "m2", 150e3), rheostat ("R1M", "m2", "0", 100e3, Law::audio15, master1).on (way, r1), R ("R241", "m2", "0", 4700.0).on (way, r2 | ld), R ("R233", "m2", "g6", 3300.0), R ("R371", "g6", "0", 47e3),
    V ("RV.S", "rvs", 180.0), R ("RV.Rp", "rvs", "rv1", 14e3), C ("C213", "rv1", "rv2", 5e-9), pot ("RVL", "0", "rv2", "g6", 100e3, Law::audio15, reverbDial, false),
    triode ("V2B", "12AX7", "f.p", "g6", "f.k"), R ("R103", "BC", "f.p", 120e3), R ("R311", "f.k", "0", 1000.0), C ("C345", "f.k", "0", 15e-6), C ("C235", "f.p", "o0", 47e-9), R ("R224", "o0", "o1", 22e3), rheostat ("OUTL", "o1", "0", 250e3, Law::audio15, output),

    // Equaliser: a follower and an amplifier with the coils between its two inputs. Its switch lifts the coils off ground on
    // the original, which leaves two flat transistors; here the way leads past them then
    C ("C51", "o1", "q0", 10e-9), R ("R392", "q0", "0", 320e3),
    gain ("Q1b", "q0", "p1", 1.0).on (eqOn, 1), C ("C411b", "p1", "p2", 100e-9).on (eqOn, 1), R ("R227b", "p2", "p3", 22e3).on (eqOn, 1), R ("R217c", "p3", "0", 1e6).on (eqOn, 1), C ("C52b", "p3", "PI.g1", 100e-9).on (eqOn, 1),
    gain ("Q1", "q0", "q1", 1.0).on (eqOn, 2), R ("R235", "q1", "q.p", 3300.0).on (eqOn, 2), R ("R238", "q.m", "q.o", 3300.0).on (eqOn, 2), opamp ("Q2", "q.p", "q.m", "q.o", -11.0, 18.0).on (eqOn, 2),
    pot ("E1", "q.m", "q.1w", "q.p", 50e3, Law::linear, eq80, true).on (eqOn, 2), R ("E1r", "q.1w", "q.1r", 470.0).on (eqOn, 2), C ("E1c", "q.1r", "q.1c", 3.3e-6).on (eqOn, 2), L ("E1l", "q.1c", "q.g", 1.0, 100.0).on (eqOn, 2),
    pot ("E2", "q.m", "q.2w", "q.p", 50e3, Law::linear, eq240, true).on (eqOn, 2), R ("E2r", "q.2w", "q.2r", 470.0).on (eqOn, 2), C ("E2c", "q.2r", "q.2c", 0.47e-6).on (eqOn, 2), L ("E2l", "q.2c", "q.g", 0.39, 100.0).on (eqOn, 2),
    pot ("E3", "q.m", "q.3w", "q.p", 50e3, Law::linear, eq750, true).on (eqOn, 2), R ("E3r", "q.3w", "q.3r", 470.0).on (eqOn, 2), C ("E3c", "q.3r", "q.3c", 0.22e-6).on (eqOn, 2), L ("E3l", "q.3c", "q.g", 0.22, 60.0).on (eqOn, 2),
    pot ("E4", "q.m", "q.4w", "q.p", 50e3, Law::linear, eq2200, true).on (eqOn, 2), R ("E4r", "q.4w", "q.4r", 1000.0).on (eqOn, 2), C ("E4c", "q.4r", "q.4c", 0.15e-6).on (eqOn, 2), L ("E4l", "q.4c", "q.g", 0.068, 40.0).on (eqOn, 2),
    pot ("E5", "q.m", "q.5w", "q.p", 50e3, Law::linear, eq6600, true).on (eqOn, 2), R ("E5r", "q.5w", "q.5r", 1000.0).on (eqOn, 2), C ("E5c", "q.5r", "q.5c", 0.033e-6).on (eqOn, 2), L ("E5l", "q.5c", "q.g", 0.033, 30.0).on (eqOn, 2),
    R ("LDR16", "q.g", "0", 20.0).on (eqOn, 2),
    C ("C411", "q.o", "s0", 100e-9).on (eqOn, 2), R ("R227", "s0", "s1", 22e3).on (eqOn, 2), R ("R217", "s1", "0", 1e6).on (eqOn, 2), C ("C52", "s1", "PI.g1", 100e-9).on (eqOn, 2),

    // Phase inverter with its long feedback path; the presence dials stand in it, each lifted by a small capacitor when Shift is pulled
    R ("R217b", "PI.g1", "PI.j", 100e3), R ("R150", "PI.g2", "PI.j", 150e3), R ("R343", "PI.k", "PI.j", 470.0), R ("R226", "PI.j", "fb", 22e3), C ("C245", "PI.g2", "fb", 100e-9),
    triode ("V5B", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V5A", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R281", "BC", "PI.a", 82e3), R ("R101", "BC", "PI.b", 91e3), C ("C13", "PI.a", "PI.b", 250e-12),
    R ("R231", "fb", "f1", 3300.0), C ("C251", "fb", "f1", 47e-9), R ("R254", "f1", "0", 1500.0), R ("R104", "f2", "fb", 56e3), C ("C211", "f2", "fb", 5e-9), R ("R232", "f3", "f2", 3300.0), C ("C22", "f3", "f2", 500e-12),
    R ("LDR22", "f4", "f3", 200.0).on (way, r1), R ("LDR21", "f4", "f3", 200.0).on (way, r2).on (lamp, 1), C ("C680", "f4", "f3", 680e-12).on (way, r2).on (lamp, 2), R ("LDR20", "f4", "f3", 200.0).on (way, ld).on (lamp, 3), C ("C001", "f4", "f3", 1e-9).on (way, ld).on (lamp, 12),
    rheostat ("PR1", "f5", "f4", 250e3, Law::linear, presence1).on (way, r1), rheostat ("PR2", "f5", "f4", 250e3, Law::linear, presence2).on (way, r2), rheostat ("PR3", "f5", "f4", 250e3, Law::linear, presence3).on (way, ld), C ("CFB", "spk", "f5", 100e-9),

    // Two pairs of 6L6. The outer one can be strapped as triodes; Class A lifts the cathodes of the other. One pair as pentodes and one as
    // triodes at the same plates: taken as both with screens that see half the swing
    C ("OUT.C1", "PI.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("OUT.C2", "PI.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -52.0).on (tweed, 1).idle(), V ("OUT.VB", "bias", -43.0).on (tweed, 2).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 1100.0).on (out, both | bothTriode), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 1100.0).on (out, both | bothTriode), R ("OUT.Rh1", "OUT.d1", "OUT.g1", 2200.0).on (out, outer | outerTriode), R ("OUT.Rh2", "OUT.d2", "OUT.g2", 2200.0).on (out, outer | outerTriode),
    R ("OUT.Rc1", "BB", "OUT.s1", 700.0).on (out, both), R ("OUT.Rc2", "BB", "OUT.s2", 700.0).on (out, both), R ("OUT.Rp1", "BB", "OUT.s1", 3170.0).on (out, outer), R ("OUT.Rp2", "BB", "OUT.s2", 3170.0).on (out, outer), R ("OUT.Rt1", "OUT.p1", "OUT.s1", 2700.0).on (out, outerTriode), R ("OUT.Rt2", "OUT.p2", "OUT.s2", 2700.0).on (out, outerTriode),
    R ("OUT.Rj1", "BB", "OUT.s1", 1400.0).on (out, bothTriode), R ("OUT.Rj2", "BB", "OUT.s2", 1400.0).on (out, bothTriode), R ("OUT.Ri1", "OUT.p1", "OUT.s1", 1400.0).on (out, bothTriode), R ("OUT.Ri2", "OUT.p2", "OUT.s2", 1400.0).on (out, bothTriode),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (out, both | bothTriode), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (out, both | bothTriode),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 1.0).on (out, outer | outerTriode), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 1.0).on (out, outer | outerTriode),
    transformer ("OT", "OUT.p1", "BA", "OUT.p2", "spk", 7.906, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == mids + 1);

const LaneData kLane { { "amp.cascade-four-three", "Cascade Four Three", "Mesa/Boogie Mark IV",
    "All three channels with their own dials, the graphic equaliser, the reverb and the power switches, solved from the makers' drawing. Supply voltages come from the Mark IIC+ sheet; bias, transformer, the drop in Tweed and the springs (three wires, a model of their waves) are ours. The inner pair of output tubes sits on the taps of the outer one, all four are 6L6, and a mixture of triodes and pentodes is taken as tubes half way between. The transistors of the equaliser are one amplifier with their limits. Both loops are taken as empty, the Record and Direct outputs are left out. Sag to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "BA", 47.2 }, "spk", "PI.g1", 85.0, false, 4, -22.3, -10.4 },
    shown, derive, { way, out, tweed }, &kTank };
} // namespace
const LaneData& cascades() { return kLane; }
} // namespace mr::amp::lane
