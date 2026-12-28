// EVH 5150III, the 100 W head: channels One (green), Two (blue) and Three (red), each with its own six dials, from the makers' service
// drawings of 2006 (0070922000 rev. B, main board, and 0070916000 rev. B, supply board). Red has its own tubes from the jack on. Green and
// blue share theirs: relays move the grid of the second one between two gain networks at the first plate, put 68k to ground in front of the
// third for green, and take the signal from one of two tone networks behind the same follower. Relays on the supply board change the
// feedback too: 150k in green, 120k in the others, each with 6.8 nF, and a presence dial for each. Filters, droppers, screen resistors and
// voltages are those of the drawing. The drawing also gives levels at seven points of every
// channel; Tests/LaneSweepTest.cpp holds the model against them. Ours: the data of the output transformer, the resistance of the supply, and the bias of the 6L6GC
// model, which is set so that each tube draws the 20 mA that the drawing asks for; the grid voltage printed there is -59.7 V.
#include "LaneAmp.h"

#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, low1, mid1, high1, volume1, presence1, gain2, low2, mid2, high2, volume2, presence2, gain3, low3, mid3, high3, volume3, presence3, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, turn1, turn2, turn3, loud1, loud2, loud3 };
constexpr unsigned one = 1, two = 2, three_ = 4, both = one | two;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 2.0f, "One (green)|Two (blue)|Three (red)" },
    { "gain1", "One Gain", Unit::none, 6.0f }, { "low1", "One Low", Unit::none, 5.0f }, { "mid1", "One Mid", Unit::none, 5.0f }, { "high1", "One High", Unit::none, 5.0f }, { "volume1", "One Volume", Unit::none, 6.0f }, { "presence1", "One Presence", Unit::none, 4.0f },
    { "gain2", "Two Gain", Unit::none, 5.0f }, { "low2", "Two Low", Unit::none, 5.0f }, { "mid2", "Two Mid", Unit::none, 5.0f }, { "high2", "Two High", Unit::none, 5.0f }, { "volume2", "Two Volume", Unit::none, 4.5f }, { "presence2", "Two Presence", Unit::none, 4.0f },
    { "gain3", "Three Gain", Unit::none, 5.0f }, { "low3", "Three Low", Unit::none, 5.0f }, { "mid3", "Three Mid", Unit::none, 5.0f }, { "high3", "Three High", Unit::none, 5.0f }, { "volume3", "Three Volume", Unit::none, 4.5f }, { "presence3", "Three Presence", Unit::none, 4.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 2.0f, "1|2|3" }, { "_turn1", "", Unit::none, 5.0f }, { "_turn2", "", Unit::none, 5.0f }, { "_turn3", "", Unit::none, 5.0f }, { "_loud1", "", Unit::none, 5.0f }, { "_loud2", "", Unit::none, 5.0f }, { "_loud3", "", Unit::none, 5.0f },
};
// The drawing gives levels with a gain at 9 o'clock, a fifth of its way. There a pot marked 30A lets 3.5 % through and one marked 5A 1.6 %,
// less than two straight lines through its middle say. Below the middle the dials follow these points.
float below (float x, double power) { return x < 5.0f ? (float) (5.0 * std::pow (x / 5.0, power)) : x; }
void derive (const float* f, float* inner)
{
    inner[0] = f[channel]; inner[turn1 - shown] = below (f[gain1], 2.345); inner[turn2 - shown] = below (f[gain2], 2.345); inner[turn3 - shown] = below (f[gain3], 1.264);
    inner[loud1 - shown] = below (f[volume1], 2.345); inner[loud2 - shown] = below (f[volume2], 2.345); inner[loud3 - shown] = below (f[volume3], 2.345);
}

const Part kParts[] = {
    // Two 150 uF in series at each of the first two places, two 10k side by side between the later ones
    V ("HT", "B", 485.0), C ("PS.C17", "B", "0", 75e-6), R ("PS.R19", "B", "Z", 390.0), C ("PS.C15", "Z", "0", 75e-6), R ("PS.R14", "Z", "Y", 5e3), C ("PS.C39", "Y", "0", 47e-6), R ("PS.R96", "Y", "X", 5e3), C ("PS.C40", "X", "0", 47e-6), R ("PS.R95", "X", "W", 10e3), C ("PS.C36", "W", "0", 22e-6),
    // the tubes of the channels that are not played still draw their current
    R ("PS.W3", "W", "0", 108e3).on (way, three_), R ("PS.X3", "X", "0", 151e3).on (way, three_), R ("PS.W12", "W", "0", 176e3).on (way, both), R ("PS.X12", "X", "0", 100e3).on (way, both),
    R ("Rin", "in", "0", 1e6),

    // Three: six gain stages, the third one cold, the sixth with feedback from plate to grid, then a follower. R47 and R48 are one resistor
    // here; the 39 pF between them would speak at 400 kHz. The four
    // resistors of a million megohms carry nothing: they tell the solver which stages to take together, which costs a quarter less time
    R ("R47", "in", "g1", 78e3).on (way, three_),
    triode ("V1A", "12AX7", "a.p", "g1", "a.k").on (way, three_), R ("R82", "W", "a.p", 220e3).on (way, three_), R ("R33", "a.k", "0", 1800.0).on (way, three_), C ("C17", "a.k", "0", 1e-6).on (way, three_), C ("C33", "W", "a.x", 830e-12).on (way, three_), R ("R81", "a.x", "a.p", 68e3).on (way, three_),
    C ("C16", "a.p", "a.t", 470e-12).on (way, three_), R ("R28", "a.t", "0", 1e6).on (way, three_), pot ("R11", "0", "a.w", "a.t", 1e6, Law::audio5, turn3).on (way, three_), C ("C15", "a.t", "a.w", 1e-9).on (way, three_), R ("R29", "a.w", "0", 1e6).on (way, three_),
    R ("R61", "a.w", "a.z", 470e3).on (way, three_), clamp ("Z1", "a.z", "0", 16.0).on (way, three_), R ("R62", "a.z", "g4", 10e3).on (way, three_),
    triode ("V4A", "12AX7", "b.p", "g4", "b.k").on (way, three_), R ("R87", "W", "b.p", 100e3).on (way, three_), R ("R39", "b.k", "0", 1800.0).on (way, three_), C ("C19", "b.k", "0", 1e-6).on (way, three_),
    C ("C32", "b.p", "b.c", 1e-9).on (way, three_), R ("R64", "b.c", "g5", 470e3).on (way, three_), R ("R63", "g5", "0", 820e3).on (way, three_),
    triode ("V4B", "12AX7", "c.p", "g5", "c.k").on (way, three_), R ("R78", "W", "c.p", 100e3).on (way, three_), C ("C26", "W", "c.p", 1e-9).on (way, three_), R ("R65", "c.k", "0", 18e3).on (way, three_),
    C ("C27", "c.p", "c.c", 22e-9).on (way, three_), R ("R66", "c.c", "0", 330e3).on (way, three_), R ("R67", "c.c", "g6", 220e3).on (way, three_),
    triode ("V5A", "12AX7", "d.p", "g6", "d.k").on (way, three_), R ("R86", "X", "d.p", 220e3).on (way, three_), R ("R41", "d.k", "0", 1800.0).on (way, three_), C ("C20", "d.k", "0", 1e-6).on (way, three_),
    C ("C38", "d.p", "d.c", 22e-9).on (way, three_), R ("R69", "d.c", "g7", 1e6).on (way, three_), R ("R68", "g7", "0", 100e3).on (way, three_),
    triode ("V5B", "12AX7", "e.p", "g7", "e.k").on (way, three_), R ("R79", "X", "e.p", 220e3).on (way, three_), R ("R70", "e.k", "0", 2200.0).on (way, three_),
    C ("C28", "e.p", "e.c", 22e-9).on (way, three_), R ("R71", "e.c", "g8", 1e6).on (way, three_), R ("R73", "g8", "0", 1e6).on (way, three_),
    triode ("V6A", "12AX7", "f.p", "g8", "f.k").on (way, three_), R ("R89", "X", "f.p", 100e3).on (way, three_), R ("R42", "f.k", "0", 2200.0).on (way, three_), C ("C37", "f.p", "f.c", 22e-9).on (way, three_), R ("R72", "f.c", "g8", 1e6).on (way, three_),
    R ("R74", "f.p", "g9", 560e3).on (way, three_), R ("R75", "g9", "f.n", 220e3).on (way, three_), R ("R76", "f.n", "0", 330e3).on (way, three_), C ("C31", "f.n", "0", 220e-9).on (way, three_), R ("f.tie", "f.n", "f.p", 1e12), R ("d.tie", "d.p", "e.p", 1e12), R ("e.tie", "e.p", "f.p", 1e12), R ("b.tie", "b.p", "c.p", 1e12),
    triode ("V6B", "12AX7", "X", "g9", "h.k").on (way, three_), R ("R44", "h.k", "0", 100e3).on (way, three_),
    R ("R43", "h.k", "r.in", 43e3).on (way, three_), R ("R19", "r.in", "r.n", 33e3).on (way, three_), C ("C5", "r.n", "0", 10e-9).on (way, three_),
    C ("C9", "r.in", "r.h", 470e-12).on (way, three_), R ("R20", "r.in", "r.x", 47e3).on (way, three_), C ("C3", "r.x", "r.l", 22e-9).on (way, three_), C ("C4", "r.x", "r.w", 22e-9).on (way, three_),
    pot ("R14", "r.l", "r.o", "r.h", 250e3, Law::linear, high3).on (way, three_), rheostat ("R12", "r.l", "r.m", 1e6, Law::audio5, low3).on (way, three_), pot ("R13", "0", "r.w", "r.m", 25e3, Law::linear, mid3).on (way, three_), pot ("R15", "0", "r.v", "r.o", 1e6, Law::audio30, loud3).on (way, three_),

    // One and Two: both gain networks hang on the first plate all the time. Their nodes bear the names of those of Three that do the same, so
    // that the solver keeps one place for both
    R ("R50", "in", "g1", 10e3).on (way, both), triode ("V1B", "12AX7", "a.p", "g1", "a.k").on (way, both), R ("R34", "W", "a.p", 100e3).on (way, both), R ("R51", "a.k", "0", 1500.0).on (way, both), C ("C29", "a.k", "0", 1e-6).on (way, both),
    C ("C13", "a.p", "k.a", 750e-12).on (way, both), R ("R25", "k.a", "a.t", 180e3).on (way, both), R ("R26", "a.t", "0", 150e3).on (way, both), pot ("R6", "0", "k.2", "a.t", 250e3, Law::audio30, turn2).on (way, both),
    C ("C6", "a.p", "k.b", 4.7e-9).on (way, both), C ("C11", "k.b", "k.d", 220e-12).on (way, both), R ("R22", "k.d", "k.u", 220e3).on (way, both), R ("R24", "k.b", "k.u", 330e3).on (way, both), R ("R23", "k.u", "0", 33e3).on (way, both), pot ("R1", "0", "k.1", "k.u", 250e3, Law::audio30, turn1).on (way, both),
    R ("K2.1", "k.1", "a.w", 1.0).on (way, one), R ("K2.2", "k.2", "a.w", 1.0).on (way, two), R ("R52", "a.w", "0", 1e6).on (way, both), C ("C23", "a.w", "g4", 100e-9).on (way, both), R ("R53", "g4", "0", 1e6).on (way, both),
    triode ("V2A", "12AX7", "b.p", "g4", "b.k").on (way, both), R ("R83", "W", "b.p", 100e3).on (way, both), R ("R36", "b.k", "0", 1500.0).on (way, both), C ("C18", "b.k", "0", 22e-6).on (way, both),
    C ("C35", "b.p", "b.c", 10e-9).on (way, both), R ("R35", "b.c", "0", 330e3).on (way, two), R ("R80", "b.c", "g5", 390e3).on (way, both), R ("R55", "g5", "0", 68e3).on (way, one), R ("R56", "g5", "0", 180e3).on (way, both),
    triode ("V2B", "12AX7", "c.p", "g5", "c.k").on (way, both), R ("R77", "W", "c.p", 100e3).on (way, both), C ("C24", "W", "c.p", 270e-12).on (way, both), R ("R54", "c.k", "0", 1500.0).on (way, both),
    C ("C25", "c.p", "c.c", 3.3e-9).on (way, both), R ("R84", "c.c", "g8", 390e3).on (way, both), R ("R57", "g8", "0", 180e3).on (way, both),
    triode ("V3A", "12AX7", "f.p", "g8", "f.k").on (way, both), R ("R85", "X", "f.p", 100e3).on (way, both), R ("R37", "f.k", "0", 1500.0).on (way, both),
    R ("R59", "f.p", "g9", 430e3).on (way, both), R ("R58", "g9", "f.n", 150e3).on (way, both), R ("R60", "f.n", "0", 430e3).on (way, both), C ("C30", "f.n", "0", 220e-9).on (way, both),
    triode ("V3B", "12AX7", "X", "g9", "h.k").on (way, both), R ("R45", "h.k", "0", 100e3).on (way, both),
    // the tone network of green works straight at the follower, that of blue behind 43k and a shelf. The one that is not played is left out:
    // the follower would not feel it
    C ("C7", "h.k", "r.h", 250e-12).on (way, one), R ("R16", "h.k", "r.x", 100e3).on (way, one), C ("C12", "r.x", "r.l", 100e-9).on (way, one), C ("C1", "r.x", "r.w", 22e-9).on (way, one),
    pot ("R4", "r.l", "r.o", "r.h", 250e3, Law::linear, high1).on (way, one), rheostat ("R2", "r.l", "r.m", 250e3, Law::audio15, low1).on (way, one), pot ("R3", "0", "r.w", "r.m", 25e3, Law::linear, mid1).on (way, one), pot ("R5", "0", "r.v", "r.o", 1e6, Law::audio30, loud1).on (way, one),
    R ("R38", "h.k", "r.in", 43e3).on (way, two), R ("R17", "r.in", "r.n", 43e3).on (way, two), C ("C10", "r.n", "0", 10e-9).on (way, two),
    C ("C8", "r.in", "r.h", 470e-12).on (way, two), R ("R18", "r.in", "r.x", 47e3).on (way, two), C ("C14", "r.x", "r.l", 100e-9).on (way, two), C ("C2", "r.x", "r.w", 22e-9).on (way, two),
    pot ("R9", "r.l", "r.o", "r.h", 250e3, Law::linear, high2).on (way, two), rheostat ("R7", "r.l", "r.m", 250e3, Law::audio15, low2).on (way, two), pot ("R8", "0", "r.w", "r.m", 25e3, Law::linear, mid2).on (way, two), pot ("R10", "0", "r.v", "r.o", 1e6, Law::audio30, loud2).on (way, two),

    // The loop, with nothing in it: divider, follower, recovery
    R ("R21", "r.v", "0", 10e6), R ("R157", "r.v", "x1", 680e3), R ("R156", "x1", "0", 330e3), C ("C61", "x1", "x2", 10e-9), R ("R154", "x2", "x3", 10e3), R ("R155", "x2", "xj", 1e6), triode ("V7A", "12AX7", "X", "x3", "xk"), R ("R139", "xk", "xj", 1500.0), C ("C54", "xk", "xj", 22e-6), R ("R140", "xj", "0", 100e3),
    C ("C53", "xk", "y1", 680e-9), R ("R160", "y1", "0", 100e3), R ("R153", "y1", "0", 220e3), R ("R158", "y1", "y2", 10e3), triode ("V7B", "12AX7", "yp", "y2", "yk"), R ("R185", "X", "yp", 68e3), R ("R152", "yk", "0", 3300.0), C ("C60", "yk", "0", 3.3e-9),

    // Phase inverter, feedback and presence
    C ("C64", "yp", "p1", 22e-9), R ("R150", "p1", "PI.g1", 100e3), R ("R151", "p1", "PI.j", 1e6), R ("R149", "PI.g2", "PI.j", 1e6), R ("R148", "PI.k", "PI.j", 470.0), R ("R147", "PI.j", "fb", 10e3), C ("C63", "PI.g2", "fb", 47e-9), R ("R138", "fb", "0", 4700.0),
    triode ("V8A", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("V8B", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("R133", "Y", "PI.a", 82e3), R ("R184", "Y", "PI.b", 100e3), C ("C71", "PI.a", "PI.b", 47e-12),
    R ("PR.R8", "fb", "f1", 39e3), C ("PR.C8", "f1", "f2", 220e-6), R ("PR.R9", "f2", "0", 10e6), R ("PR.R4", "f2", "spk", 150e3).on (way, one), R ("PR.R5", "f2", "spk", 120e3).on (way, two | three_), C ("PR.C2", "f2", "spk", 6.8e-9),
    C ("PR.C1", "fb", "pr", 136e-9), R ("PR.R7", "pr", "0", 1e6), rheostat ("PR.R1", "pr", "0", 10e3, Law::audio20, presence1, true).on (way, one), rheostat ("PR.R2", "pr", "0", 10e3, Law::audio20, presence2, true).on (way, two), rheostat ("PR.R3", "pr", "0", 10e3, Law::audio20, presence3, true).on (way, three_),

    C ("C52", "PI.a", "OUT.d1", 47e-9).charges ("OUT.V1", false), C ("C47", "PI.b", "OUT.d2", 47e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -59.7, -51.5).idle(), R ("R111", "OUT.d1", "bias", 220e3), R ("R110", "OUT.d2", "bias", 220e3),
    R ("R143", "OUT.d1", "OUT.g1", 750.0), R ("R146", "OUT.d2", "OUT.g2", 750.0), R ("R134", "Z", "OUT.s1", 50.0), R ("R137", "Z", "OUT.s2", 50.0),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0),
    transformer ("OT", "OUT.p1", "B", "OUT.p2", "spk", 9.048, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == loud3 + 1);

const LaneData kLane { { "amp.striped-three", "Striped Three", "EVH 5150III 100 W head",
    "Channels One, Two and Three with their own six dials, the loop's tubes and the 6L6 power section, solved from the makers' service drawings. Which gain network, tone network, feedback resistor and presence dial are in circuit follows the relays drawn there. Not on the drawing, and ours: the data of the output transformer and the resistance of the supply. The output tubes are set to the 20 mA each that the drawing asks for, with the grid voltage that the tube model needs for it. The loop is empty, the Preamp Out is left out; the feedback is taken from the 8 ohm tap. Half power belongs to the combo and is not here. Sag to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 47.0 }, "spk", "yp", 100.0, false, 4, -19.5, 0.6 },
    shown, derive, { way }, nullptr };
} // namespace
const LaneData& striped() { return kLane; }
} // namespace mr::amp::lane
