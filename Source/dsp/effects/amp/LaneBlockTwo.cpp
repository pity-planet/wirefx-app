// Peavey 6505+ (the EVH 5150 II until 2005, the same boards), whole: Rhythm with Bright and Crunch, Lead, an equaliser, presence and resonance for each, the
// tubes of the loop and the power section of four 6L6GC. From the makers' drawings: preamplifier P9700041 (16 February 2001) with its parts list,
// power board of the same year; the names of the controls and what they do from the handbook of the 5150 II, pages 4 to 7 (page 6: Rhythm from 0 to 4 for clean
// tones, Lead from 5 to 10; page 7: Bright 6 dB at 2 kHz, Presence 10 dB at 2 kHz, Resonance 10 dB at the resonance of the cabinet, 120 W).
//
// Its lead channel is that of the first 5150 (amp.block-letter-120) with other capacitors at two places, as in the real amplifiers. What this one has of its own:
//
//   * Rhythm has a tube to itself, V6, and leaves the lead stages out. 6.8 nF stand across the first dial. Clean, 22k and 6.8k with 68 nF hold the signal down
//     behind 470k; Crunch takes both away and puts 2.2 nF in their place, and grounds 33k and 82k with 33 nF in front of the tone network, so that it is not louder.
//   * Bright does not add treble: without it 22k and 3.3 nF take it away.
//   * Two tone networks with parts of their own, 33k and 570 pF with 25k in Rhythm, 47k and 470 pF with 50k beside 47k in Lead.
//   * A relay moves the feedback between two presence and two resonance dials.
//   * With Lead on, 68k and 820 pF hang on the first plate while Crunch is out. That is drawn so, and it is heard: the switch of the other channel makes Lead brighter.
// Ours: the high voltage (480 V; the drawings print none), the output transformer, the resistance of the supply. The transistor that mutes while the relays
// switch and the diodes beside it do nothing to the sound and are left out.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, pre1, bright, crunch, low1, mid1, high1, post1, pre2, low2, mid2, high2, post2, resonance1, presence1, resonance2, presence2, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, sharp, wild };
constexpr unsigned rhythm = 1, lead = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 1.0f, "Rhythm|Lead" },
    { "gain1", "Rhythm Pre Gain", Unit::none, 5.0f }, { "bright", "Bright", Unit::choice, 0.0f, "Off|On" }, { "crunch", "Crunch", Unit::choice, 0.0f, "Off|On" }, { "low1", "Rhythm Low", Unit::none, 5.0f }, { "mid1", "Rhythm Mid", Unit::none, 5.0f }, { "high1", "Rhythm High", Unit::none, 5.0f }, { "post1", "Rhythm Post Gain", Unit::none, 6.0f },
    { "gain2", "Lead Pre Gain", Unit::none, 5.0f }, { "low2", "Lead Low", Unit::none, 5.0f }, { "mid2", "Lead Mid", Unit::none, 4.5f }, { "high2", "Lead High", Unit::none, 5.0f }, { "post2", "Lead Post Gain", Unit::none, 4.0f },
    { "resonance1", "Rhythm Resonance", Unit::none, 4.0f }, { "presence1", "Rhythm Presence", Unit::none, 5.0f }, { "resonance2", "Lead Resonance", Unit::none, 5.0f }, { "presence2", "Lead Presence", Unit::none, 5.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 1.0f, "R|L" }, { "_sharp", "", Unit::choice, 0.0f, "0|1" }, { "_wild", "", Unit::choice, 0.0f, "0|1" },
};
void derive (const float* f, float* inner) { const bool l = f[channel] > 0.5f; inner[0] = l ? 1.0f : 0.0f; inner[1] = l ? 0.0f : f[bright]; inner[2] = f[crunch]; }

const Part kParts[] = {
    // Two 330 uF one above the other, 400 ohm in place of a choke, two 100 uF; two 22k side by side between the later ones
    V ("HT", "B", 480.0), C ("PS.C34.C38", "B", "0", 165e-6), R ("PS.R210", "B", "S", 400.0), C ("PS.C35.C39", "S", "0", 50e-6), R ("PS.R59", "S", "V3+", 4000.0), C ("PS.C36", "V3+", "0", 47e-6), R ("PS.R60.R173", "V3+", "V2+", 11e3), C ("PS.C37", "V2+", "0", 22e-6), R ("PS.R61", "V2+", "V1+", 10e3), C ("PS.C33", "V1+", "0", 22e-6),
    R ("PS.V6", "V1+", "0", 172e3).on (way, lead), R ("PS.V1B", "V1+", "0", 218e3).on (way, rhythm), R ("PS.V5", "V2+", "0", 122e3).on (way, rhythm),      // the stages that are not played draw their current
    C ("C15", "in", "j1", 100e-9), R ("R25", "j1", "0", 1e6), R ("R22.R27", "j1", "g1", 78e3),

    triode ("V1A", "12AX7", "a.p", "g1", "a.k"), R ("R2", "V1+", "a.p", 210e3), R ("R12", "a.k", "0", 1820.0), C ("C3", "a.k", "0", 1e-6), C ("C6", "a.p", "s", 22e-9), R ("R176", "s", "0", 1e6),

    // Rhythm. The lead dial, whose slider a relay grounds, still hangs on the plate over 470 pF
    C ("C17i", "s", "li", 470e-12).on (way, rhythm), R ("VR6i", "li", "0", 250e3).on (way, rhythm),
    R ("R19", "s", "r2", 470e3).on (way, rhythm).on (wild, 1), C ("C51", "s", "r2", 470e-12).on (way, rhythm).on (wild, 1), C ("C13", "s", "r2", 2.2e-9).on (way, rhythm).on (wild, 2), R ("R174", "r2", "0", 22e3).on (way, rhythm).on (wild, 1), R ("R23", "r2", "r3", 6800.0).on (way, rhythm).on (wild, 1), C ("C63", "r3", "0", 68e-9).on (way, rhythm).on (wild, 1),
    pot ("VR1", "0", "w", "r2", 1e6, Law::audio5, pre1).on (way, rhythm), C ("C27", "r2", "w", 6.8e-9).on (way, rhythm), R ("R152", "w", "g2", 470e3).on (way, rhythm), C ("C151", "w", "g2", 470e-12).on (way, rhythm), R ("R154", "g2", "0", 470e3).on (way, rhythm),
    triode ("V6A", "12AX7", "b.p", "g2", "b.k").on (way, rhythm), R ("R150", "V1+", "b.p", 220e3).on (way, rhythm), R ("R158", "b.k", "0", 2200.0).on (way, rhythm), C ("C157", "b.k", "0", 330e-9).on (way, rhythm), C ("C165", "b.p", "b.c", 22e-9).on (way, rhythm), R ("R164", "b.c", "g3", 470e3).on (way, rhythm), R ("R172", "g3", "0", 220e3).on (way, rhythm),
    triode ("V6B", "12AX7", "c.p", "g3", "c.k").on (way, rhythm), R ("R170", "V1+", "c.p", 220e3).on (way, rhythm), R ("R155", "c.k", "0", 2200.0).on (way, rhythm), C ("C166", "c.k", "0", 2.2e-6).on (way, rhythm),
    R ("R171", "c.p", "e0", 100e3).on (way, rhythm), C ("C153", "e0", "e1", 330e-9).on (way, rhythm), R ("R75", "e1", "e3", 22e3).on (way, rhythm), C ("C10", "e3", "e4", 3.3e-9).on (way, rhythm), R ("R159", "e4", "0", 1e6).on (way, rhythm), R ("S1C", "e4", "0", 1.0).on (way, rhythm).on (sharp, 1),
    R ("R153", "e1", "q", 18e3).on (way, rhythm), R ("R156", "q", "0", 10e3).on (way, rhythm), R ("R163", "q", "0", 33e3).on (way, rhythm).on (wild, 2), R ("R157", "q", "e5", 82e3).on (way, rhythm).on (wild, 2), C ("C155", "e5", "0", 33e-9).on (way, rhythm).on (wild, 2),
    C ("C150.C152", "q", "th", 570e-12).on (way, rhythm), R ("R151", "q", "tx", 33e3).on (way, rhythm), C ("C154", "tx", "tl", 22e-9).on (way, rhythm), C ("C156", "tx", "tw", 22e-9).on (way, rhythm),
    pot ("VR4", "tl", "to", "th", 250e3, Law::linear, high1).on (way, rhythm), rheostat ("VR2", "tl", "tm", 1e6, Law::audio5, low1).on (way, rhythm), pot ("VR3", "0", "tw", "tm", 25e3, Law::audio15, mid1).on (way, rhythm), pot ("VR5", "0", "x", "to", 1e6, Law::audio15, post1).on (way, rhythm),

    // Lead
    R ("R19l", "s", "0", 480e3).on (way, lead).on (wild, 1), R ("R175", "s", "l0", 68e3).on (way, lead).on (wild, 1), C ("C167", "l0", "0", 820e-12).on (way, lead).on (wild, 1),
    C ("C17", "s", "l1", 470e-12).on (way, lead), R ("R41", "l1", "0", 1e6).on (way, lead), pot ("VR6", "0", "w", "l1", 1e6, Law::audio5, pre2).on (way, lead), C ("C19", "l1", "w", 1e-9).on (way, lead), R ("R40", "l1", "w", 1e6).on (way, lead), R ("R82", "w", "g2", 470e3).on (way, lead),
    triode ("V1B", "12AX7", "b.p", "g2", "b.k").on (way, lead), R ("R3", "V1+", "b.p", 100e3).on (way, lead), R ("R17", "b.k", "0", 1820.0).on (way, lead), C ("C4", "b.k", "0", 1e-6).on (way, lead), C ("C2", "b.p", "b.c", 1e-9).on (way, lead), R ("R6", "b.c", "g3", 470e3).on (way, lead), R ("R9", "g3", "0", 1e6).on (way, lead),
    triode ("V2A", "12AX7", "c.p", "g3", "c.k").on (way, lead), R ("R1", "V1+", "c.p", 100e3).on (way, lead), R ("R15", "c.k", "0", 39e3).on (way, lead), C ("C1", "c.p", "c.c", 22e-9).on (way, lead), C ("C48", "c.c", "0", 1e-9).on (way, lead), R ("R11", "c.c", "0", 330e3).on (way, lead), R ("R7", "c.c", "g4", 220e3).on (way, lead),
    triode ("V2B", "12AX7", "d.p", "g4", "d.k").on (way, lead), R ("R4", "V2+", "d.p", 220e3).on (way, lead), R ("R13", "d.k", "0", 1820.0).on (way, lead), C ("C5", "d.k", "0", 1e-6).on (way, lead), C ("C57", "d.p", "d.c", 22e-9).on (way, lead), R ("R32", "d.c", "g5", 1e6).on (way, lead), R ("R101", "g5", "0", 100e3).on (way, lead),
    triode ("V5B", "12AX7", "e.p", "g5", "e.k").on (way, lead), R ("R96", "V2+", "e.p", 220e3).on (way, lead), R ("R102", "e.k", "0", 2200.0).on (way, lead), R ("R87", "e.p", "e.c", 1e6).on (way, lead), C ("C56", "e.c", "g6", 22e-9).on (way, lead), R ("R91", "g6", "0", 1e6).on (way, lead),
    triode ("V5A", "12AX7", "f.p", "g6", "f.k").on (way, lead), R ("R86", "V2+", "f.p", 100e3).on (way, lead), R ("R93", "f.k", "0", 2200.0).on (way, lead), C ("C58", "f.p", "o", 22e-9).on (way, lead), R ("R88", "o", "g6", 1e6).on (way, lead), R ("R89", "o", "q", 470e3).on (way, lead),
    R ("R24", "q", "0", 47e3).on (way, lead), C ("C59", "q", "e5", 10e-9).on (way, lead), R ("R94", "e5", "0", 33e3).on (way, lead),
    C ("C14", "q", "th", 470e-12).on (way, lead), R ("R28", "q", "tx", 47e3).on (way, lead), C ("C18", "tx", "tl", 22e-9).on (way, lead), C ("C21", "tx", "tw", 22e-9).on (way, lead),
    pot ("VR9", "tl", "to", "th", 250e3, Law::linear, high2).on (way, lead), rheostat ("VR7", "tl", "tm", 1e6, Law::audio5, low2).on (way, lead), pot ("VR8", "0", "tw", "tm", 50e3, Law::linear, mid2).on (way, lead), R ("R95", "tm", "0", 47e3).on (way, lead), R ("R162", "to", "0", 1e6).on (way, lead), pot ("VR10", "0", "x", "to", 1e6, Law::audio15, post2).on (way, lead),
    R ("d.tie", "d.p", "e.p", 1e12).on (way, lead), R ("e.tie", "e.p", "f.p", 1e12).on (way, lead), R ("c.tie", "c.p", "d.p", 1e12).on (way, lead),      // these carry nothing: they tell the solver which stages to take together

    // The loop, with nothing in it
    R ("R81", "x", "0", 2.2e6), C ("C52", "x", "g7", 22e-9), R ("R79", "g7", "kj", 1e6), triode ("V3B", "12AX7", "V2+", "g7", "k7"), R ("R80", "k7", "kj", 1000.0), R ("R16", "kj", "0", 100e3), C ("C53", "k7", "s1", 330e-9), R ("R103", "s1", "0", 100e3), C ("C65", "s1", "s2", 330e-9), R ("R33.R85", "s2", "0", 68.75e3),
    C ("C11", "s2", "g8", 47e-9), R ("R26", "g8", "0", 1e6), triode ("V3A", "12AX7", "h.p", "g8", "h.k"), R ("R5", "V2+", "h.p", 68e3), R ("R14", "h.k", "0", 3300.0), C ("C158", "h.k", "0", 4.7e-9),

    C ("C49", "h.p", "y", 22e-9), R ("R48", "y", "PI.g1", 100e3), R ("R50", "y", "PI.j", 1e6), R ("R53", "PI.g2", "PI.j", 1e6), R ("R52", "PI.k", "PI.j", 470.0), R ("R51", "PI.j", "fb", 10e3), C ("C31", "PI.g2", "fb", 47e-9), R ("R57", "fb", "0", 4700.0),
    triode ("V4B", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V4A", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R46", "V3+", "PI.a", 82e3), R ("R58", "V3+", "PI.b", 100e3),
    C ("C30", "fb", "f1", 22e-6), C ("C8.C62", "f1", "pr", 133e-9), rheostat ("VR12", "pr", "0", 10e3, Law::reverse15, presence1, true).on (way, rhythm), rheostat ("VR15", "pr", "0", 10e3, Law::reverse15, presence2, true).on (way, lead),
    C ("C12.C60", "f2", "f1", 6.8e-9), rheostat ("VR11", "f2", "f1", 1e6, Law::audio5, resonance1).on (way, rhythm), rheostat ("VR14", "f2", "f1", 1e6, Law::audio5, resonance2).on (way, lead), R ("R56", "spk", "f2", 39e3),

    C ("C29", "PI.a", "OUT.d1", 47e-9).charges ("OUT.V1", false), C ("C28", "PI.b", "OUT.d2", 47e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -51.0).idle(), R ("R55", "OUT.d1", "bias", 220e3), R ("R54", "OUT.d2", "bias", 220e3), C ("C202", "OUT.d1", "0", 100e-12), C ("C201", "OUT.d2", "0", 100e-12),
    R ("R206", "OUT.d1", "OUT.g1", 1100.0), R ("R202", "OUT.d2", "OUT.g2", 1100.0), R ("R207", "S", "OUT.s1", 50.0), R ("R203", "S", "OUT.s2", 50.0),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("T2", "OUT.p1", "B", "OUT.p2", "spk", 7.906, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == wild + 1);

const LaneData kLane { { "amp.block-letter-two", "Block Letter Two", "Peavey 6505+ (EVH 5150 II)",
    "Rhythm with Bright and Crunch and Lead, each with its own equaliser, Post, Presence and Resonance, the tubes of the loop and the 6L6 power section, solved from the makers' drawings of 2001 and their parts list. Rhythm has a tube of its own here; Lead is close to that of the first 5150, as in the real amplifiers. What the relays move follows the drawing, down to a load on the first tube that makes Lead a little darker while Crunch is out. Not on the drawings, and ours: the high voltage (480 V), the output transformer and the resistance of the supply. The loop is empty, the feedback is taken from the 8 ohm tap. The 6505+ head and the EVH 5150 II are one circuit; the 6505+ combo is another amplifier. Power Amp to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 35.3 }, "spk", "h.p", 120.0, false, 4, -14.0, 3.6 },
    shown, derive, { way }, nullptr };
} // namespace
const LaneData& blockTwo() { return kLane; }
} // namespace mr::amp::lane
