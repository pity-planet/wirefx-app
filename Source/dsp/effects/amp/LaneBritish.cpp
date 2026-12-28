// Orange Rockerverb 100 MkIII: clean and dirty channel, the valve reverb and the attenuator. The makers' own drawing of the first
// Rockerverb is public (preamplifiers, loop, reverb, phase splitter, supply chain, and the 50 W power board); one of the MkIII is not.
// Known of the MkIII: the same six preamp tubes, a clean channel with bass and treble only as on the first one, four EL34, full or half
// power that takes 100 V from the plates, two or four output tubes, an attenuator behind the masters with a footswitch.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, gain, bass, middle, treble, volume, bassC, trebleC, volumeC, reverbDial, attenuator, attenuate, half, valves, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, out, pad };
constexpr unsigned clean = 1, dirty = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Clean|Dirty" },
    { "gain", "Gain (dirty)", Unit::none, 5.0f }, { "bass", "Bass (dirty)", Unit::none, 5.0f }, { "middle", "Middle (dirty)", Unit::none, 5.0f }, { "treble", "Treble (dirty)", Unit::none, 5.0f }, { "volume", "Volume (dirty)", Unit::none, 6.5f },
    { "bassClean", "Bass (clean)", Unit::none, 5.0f }, { "trebleClean", "Treble (clean)", Unit::none, 5.0f }, { "volumeClean", "Volume (clean)", Unit::none, 6.0f },
    { "reverb", "Reverb", Unit::none, 2.0f }, { "attenuator", "Attenuator", Unit::none, 5.0f }, { "attenuate", "Attenuator switch", Unit::choice, 0.0f, "Off|On" },
    { "half", "Output power", Unit::choice, 0.0f, "Full|Half" }, { "valves", "Output valves", Unit::choice, 0.0f, "Four|Two" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "clean|dirty" }, { "_out", "", Unit::choice, 0.0f, "44|24|42|22" }, { "_pad", "", Unit::none, 10.0f },
};
void derive (const float* f, float* inner)
{
    inner[way - shown] = f[channel]; inner[out - shown] = f[half] + 2.0f * f[valves]; inner[pad - shown] = f[attenuate] > 0.5f ? f[attenuator] : 10.0f;
}

const Tank kTank { "lo", "rvs", reverbDial, 0.5, 60.0, { "12AT7", 440.0, 15000.0 + 1300.0, 30e3, 1500.0 }, 1600.0, { { 0.0332, 4300.0 }, { 0.0403, 4000.0 } }, 2, 2.4, 1.0, 0.65, 0.00052, { "12AT7", 430.0, 56e3, 47e3, 1500.0 } };

const Part kParts[] = {
    V ("HT", "A", 470.0).on (out, 5), V ("HT", "A", 370.0).on (out, 10), C ("PS.C5", "A", "0", 100e-6), L ("PS.L", "A", "B", 5.0, 100.0), C ("PS.C4", "B", "0", 100e-6),
    R ("PS.R1", "B", "C", 4700.0), C ("PS.C15", "C", "0", 47e-6), R ("PS.R33", "C", "D", 4700.0), C ("PS.C16", "D", "0", 47e-6), R ("PS.R34", "D", "E", 4700.0), C ("PS.C21", "E", "0", 22e-6), R ("PS.R41", "E", "F", 10e3), C ("PS.C20", "F", "0", 22e-6),
    C ("C24", "in", "i", 220e-9), R ("R42", "i", "0", 1e6),

    // Dirty: gain pots in front of the second and of the third stage on one shaft, the fourth stage works straight into the tone network
    R ("R47", "i", "gA", 68e3).on (way, dirty), triode ("V9A", "12AX7", "a.p", "gA", "a.k").on (way, dirty), R ("R37", "F", "a.p", 100e3).on (way, dirty), R ("R46", "a.k", "0", 1500.0).on (way, dirty), C ("C27", "a.k", "0", 10e-6).on (way, dirty),
    C ("C31", "a.p", "a1", 1e-9).on (way, dirty), R ("R53", "a1", "a2", 220e3).on (way, dirty), R ("R60", "a2", "0", 220e3).on (way, dirty), C ("C42", "a2", "0", 470e-12).on (way, dirty),
    pot ("RV4B", "a4", "a3", "a2", 1e6, Law::audio15, gain).on (way, dirty), R ("R59", "a4", "0", 47.0).on (way, dirty), C ("C36", "a2", "a3", 100e-12).on (way, dirty),
    triode ("V9B", "12AX7", "b.p", "a3", "b.k").on (way, dirty), R ("R38", "F", "b.p", 100e3).on (way, dirty), C ("C18", "F", "b.p", 100e-12).on (way, dirty), R ("R48", "b.k", "0", 1000.0).on (way, dirty), C ("C28", "b.k", "0", 10e-6).on (way, dirty),
    C ("C23", "b.p", "b1", 2.2e-9).on (way, dirty), R ("R54", "b1", "b2", 220e3).on (way, dirty), R ("R61", "b2", "0", 470e3).on (way, dirty), pot ("RV4A", "0", "b3", "b2", 1e6, Law::audio15, gain).on (way, dirty),
    triode ("V8A", "12AX7", "c.p", "b3", "c.k").on (way, dirty), R ("R39", "E", "c.p", 100e3).on (way, dirty), C ("C19", "E", "c.p", 100e-12).on (way, dirty), R ("R49", "c.k", "0", 2200.0).on (way, dirty), C ("C29", "c.k", "0", 10e-6).on (way, dirty),
    C ("C32", "c.p", "c1", 4.7e-9).on (way, dirty), R ("R51", "c1", "c2", 470e3).on (way, dirty), R ("R52", "c2", "0", 220e3).on (way, dirty),
    triode ("V8B", "12AX7", "d.p", "c2", "d.k").on (way, dirty), R ("R40", "E", "d.p", 100e3).on (way, dirty), R ("R50", "d.k", "0", 1500.0).on (way, dirty),
    C ("C37", "d.p", "t.h", 560e-12).on (way, dirty), R ("R62", "d.p", "t.x", 39e3).on (way, dirty), C ("C40", "t.x", "t.l", 22e-9).on (way, dirty), C ("C41", "t.x", "t.w", 22e-9).on (way, dirty),
    pot ("RV7", "t.l", "t.o", "t.h", 250e3, Law::linear, treble).on (way, dirty), rheostat ("RV5", "t.l", "t.m", 500e3, Law::audio15, bass).on (way, dirty), pot ("RV6", "0", "t.w", "t.m", 25e3, Law::linear, middle).on (way, dirty),
    pot ("RV8", "0", "t.v", "t.o", 500e3, Law::audio15, volume).on (way, dirty), R ("R5", "t.v", "mx", 470e3).on (way, dirty), R ("R4g", "mx", "0", 220e3).on (way, dirty),

    // Clean: the volume between two stages, no master, tone behind the second one with 6.8k where a middle pot would be
    R ("R44", "i", "gB", 68e3).on (way, clean), triode ("V10A", "12AX7", "e.p", "gB", "e.k").on (way, clean), R ("R35", "F", "e.p", 100e3).on (way, clean), R ("R43", "e.k", "0", 1500.0).on (way, clean), C ("C25", "e.k", "0", 22e-6).on (way, clean),
    C ("C30", "e.p", "e1", 1e-9).on (way, clean), R ("R56", "e1", "e2", 220e3).on (way, clean), R ("R55", "e2", "0", 220e3).on (way, clean), pot ("RV1", "0", "e3", "e2", 500e3, Law::audio15, volumeC).on (way, clean), C ("C34", "e2", "e3", 150e-12).on (way, clean),
    triode ("V10B", "12AX7", "f.p", "e3", "f.k").on (way, clean), R ("R36", "F", "f.p", 100e3).on (way, clean), R ("R45", "f.k", "0", 1500.0).on (way, clean), C ("C26", "f.k", "0", 22e-6).on (way, clean),
    C ("C35", "f.p", "u.h", 56e-12).on (way, clean), R ("R58", "f.p", "u.x", 100e3).on (way, clean), C ("C38", "u.x", "u.l", 22e-9).on (way, clean), C ("C39", "u.x", "u.m", 22e-9).on (way, clean),
    pot ("RV3", "u.l", "u.o", "u.h", 250e3, Law::linear, trebleC).on (way, clean), rheostat ("RV2", "u.l", "u.m", 250e3, Law::audio15, bassC).on (way, clean), R ("R57", "u.m", "0", 6800.0).on (way, clean),
    R ("R4", "u.o", "mx", 220e3).on (way, clean), R ("R5g", "mx", "0", 470e3).on (way, clean),

    // The loop, with nothing in it: a follower, a divider and a stage that makes up for it
    C ("C4", "mx", "lg", 220e-9), R ("R16", "lg", "lb", 1e6), R ("R17", "D", "lb", 220e3), R ("R14", "lb", "0", 33e3), C ("C11", "lb", "0", 10e-6), triode ("V7A", "12AT7", "D", "lg", "lk"), R ("R15", "lk", "0", 22e3),
    C ("C5", "lk", "l1", 220e-9), R ("R6", "l1", "l2", 150e3), R ("R13", "l2", "0", 68e3), C ("C1", "l2", "l3", 220e-9), R ("R20", "l3", "0", 1e6), R ("R7", "l3", "lh", 68e3),
    triode ("V7B", "12AT7", "lp", "lh", "lq"), R ("R18", "D", "lp", 56e3), R ("R19", "lq", "0", 1500.0), C ("C6", "lp", "lo", 220e-9), R ("R23", "lo", "0", 440e3),

    // Behind the springs: the plate of the ECC81 through its own resistance, the pot, and where dry and wet meet
    V ("RV.S", "rvs", 180.0), R ("RV.Rp", "rvs", "rv1", 11e3), C ("C14", "rv1", "rv2", 22e-9), pot ("RV9", "0", "rv3", "rv2", 250e3, Law::audio15, reverbDial), R ("R64", "rv3", "pm", 220e3), R ("R63", "pm", "0", 1e6), R ("R9", "lo", "pm", 1e6),

    C ("C3", "pm", "PI.g1", 47e-9), R ("R26", "PI.g1", "PI.j", 1e6), R ("R29", "PI.g2", "PI.j", 1e6), R ("R28", "PI.k", "PI.j", 680.0), R ("R30", "PI.j", "fb", 15e3), R ("R31", "fb", "0", 100.0), C ("C8", "PI.g2", "fb", 100e-9),
    triode ("V5A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V5B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R27", "C", "PI.a", 82e3), R ("R32", "C", "PI.b", 100e3), R ("R10", "spk", "fb", 4700.0),

    // Power section with the values of the 50 W board and four EL34. The attenuator is ours: a pot across the two grids' lines
    C ("OUT.C1", "PI.a", "OUT.d1", 100e-9).charges ("OUT.V1", false), C ("OUT.C2", "PI.b", "OUT.d2", 100e-9).charges ("OUT.V2", false), R ("AT.R", "OUT.d1", "at", 6800.0), rheostat ("AT.P", "at", "OUT.d2", 2e6, Law::audio5, pad),
    V ("OUT.VB", "bias", -45.0).on (out, 5).idle(), V ("OUT.VB", "bias", -34.0).on (out, 10).idle(), R ("OUT.R13", "OUT.d1", "bias", 220e3), R ("OUT.R14", "OUT.d2", "bias", 220e3),
    R ("OUT.R9", "OUT.d1", "OUT.g1", 750.0).on (out, 3), R ("OUT.R15", "OUT.d2", "OUT.g2", 750.0).on (out, 3), R ("OUT.R9h", "OUT.d1", "OUT.g1", 1500.0).on (out, 12), R ("OUT.R15h", "OUT.d2", "OUT.g2", 1500.0).on (out, 12),
    R ("OUT.R10", "B", "OUT.s1", 500.0).on (out, 3), R ("OUT.R16", "B", "OUT.s2", 500.0).on (out, 3), R ("OUT.R10h", "B", "OUT.s1", 1000.0).on (out, 12), R ("OUT.R16h", "B", "OUT.s2", 1000.0).on (out, 12),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (out, 3), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (out, 3),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 1.0).on (out, 12), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 1.0).on (out, 12),
    transformer ("OT", "OUT.p1", "A", "OUT.p2", "spk", 7.289, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == pad + 1);

const LaneData kLane { { "amp.thick-british-two", "Thick British Two", "Orange Rockerverb 100 MkIII",
    "Clean and dirty channel, valve reverb and attenuator, solved from parts lists. The values are those of the makers' drawing of the first Rockerverb, whose layout the MkIII goes back to; its own drawing is not public, so revoiced parts are not known. Four EL34, the lower plate voltage and the two-valve setting follow what is published of the 100 W head; supply, bias, transformer and the attenuator, taken as a pot between the lines of the output grids, are ours. The springs are a model of waves on two wires, their drive and recovery tubes are computed; the makers do not name the tank. The loop is empty. Attenuator at 10 or switched off: full power. Sag to Load are added.",
    Method::behavioural, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "A", 42.0 }, "spk", "pm", 100.0, false, 4, -11.5, 11.0 },
    shown, derive, { way, out }, &kTank };
} // namespace
const LaneData& british() { return kLane; }
} // namespace mr::amp::lane
