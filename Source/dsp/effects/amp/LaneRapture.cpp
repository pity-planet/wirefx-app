// Bogner Ecstasy 101B, all of it. Known: the overdrive preamplifier (a trace that players made, with the corrections of the one who
// checked it: 34k in front of the first grid, two gain pots of 1M side by side, no capacitor over the 500k before the fourth stage, and
// since about 2004 2.7k with 220 nF over the third cathode); that the blue channel is the red one without its third stage, and that
// Plexi leaves two more stages out; the three positions of the Excursion in the feedback; every control and what it is said to do in the
// manual. Blue, red and Plexi share one first stage; green has a first tube of its own. Not published: the green channel, the volume pots, supply, bias and transformer. Those are ours and are marked "ours".
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, bass1, middle1, treble1, volume1, pre1, boost1, gain2, volume2, pre2, gain3, volume3, pre3, bass, middle, treble, boost2, structure, plexi,
       presA, excA, presB, excB, selB, half, style, classA, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, pick, bright, net, out };
constexpr unsigned gL = 1, gH = 2, bL = 4, bH = 8, rL = 16, rH = 32, px = 64, green = gL | gH, blue = bL | bH, red = rL | rH, drive = blue | red, dirty = drive | px;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 2.0f, "Green|Blue|Red" },
    { "gain1", "Gain 1", Unit::none, 6.0f }, { "bass1", "Bass 1", Unit::none, 4.5f }, { "middle1", "Middle 1", Unit::none, 5.0f }, { "treble1", "Treble 1", Unit::none, 5.5f },
    { "volume1", "Volume 1", Unit::none, 8.5f }, { "pre1", "Pre EQ 1", Unit::choice, 0.0f, "N|B1|B2" }, { "boost1", "Gain boost ch. 1", Unit::choice, 0.0f, "L|H" },
    { "gain2", "Gain 2", Unit::none, 5.0f }, { "volume2", "Volume 2", Unit::none, 5.0f }, { "pre2", "Pre EQ 2", Unit::choice, 1.0f, "N|B1|B2" },
    { "gain3", "Gain 3", Unit::none, 6.0f }, { "volume3", "Volume 3", Unit::none, 5.0f }, { "pre3", "Pre EQ 3", Unit::choice, 2.0f, "N|B1|B2" },
    { "bass", "Bass 2 & 3", Unit::none, 5.0f }, { "middle", "Middle 2 & 3", Unit::none, 5.0f }, { "treble", "Treble 2 & 3", Unit::none, 5.0f },
    { "boost2", "Gain boost ch. 2 & 3", Unit::choice, 0.0f, "L|H" }, { "structure", "Structure", Unit::choice, 1.0f, "L|H" }, { "plexi", "Plexi", Unit::choice, 0.0f, "Off|Ch 2|Ch 3" },
    { "presenceA", "Presence A", Unit::none, 5.0f }, { "excursionA", "Excursion A", Unit::choice, 1.0f, "T|M|L" },
    { "presenceB", "Presence B", Unit::none, 5.0f }, { "excursionB", "Excursion B", Unit::choice, 0.0f, "T|M|L" }, { "selectB", "Presence B select", Unit::choice, 0.0f, "Off|Ch 1|Ch 3" },
    { "half", "Output power", Unit::choice, 0.0f, "Full|Half" }, { "style", "Sound style", Unit::choice, 0.0f, "New|Old" }, { "class", "Power amp class", Unit::choice, 0.0f, "AB|A" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    // behind the front
    { "_way", "", Unit::choice, 5.0f, "gL|gH|bL|bH|rL|rH|px" }, { "_pick", "", Unit::choice, 1.0f, "2|3" }, { "_bright", "", Unit::choice, 2.0f, "N|B1|B2" },
    { "_net", "", Unit::choice, 1.0f, "AT|AM|AL|BT|BM|BL" }, { "_out", "", Unit::choice, 0.0f, "0|1|2|3|4|5|6|7" },
};

void derive (const float* f, float* inner)
{
    const auto is = [f] (int k) { return (int) (f[k] + 0.5f); };
    const int c = is (channel), p = is (plexi); const bool plex = c > 0 && p == c;
    inner[way - shown] = c == 0 ? (float) is (boost1) : plex ? 6.0f : (float) (2 * c + is (structure));
    inner[pick - shown] = c == 1 ? 0.0f : 1.0f;
    inner[bright - shown] = (float) is (c == 0 ? pre1 : c == 1 ? pre2 : pre3);
    const int s = is (selB); const bool second = (s == 1 && c == 0) || (s == 2 && c == 2);
    inner[net - shown] = (float) (second ? 3 + is (excB) : is (excA));
    inner[out - shown] = (float) (is (half) + 2 * is (style) + 4 * is (classA));
}

constexpr unsigned kFull = 0x55, kHalf = 0xAA, kPentode = 0x33, kTriode = 0xCC, kFixed = 0x0F, kSelf = 0xF0;      // of `out`
const Part kParts[] = {
    // ours: a silicon rectifier, 100 uF, a choke. The three preamp supplies are those of the trace.
    V ("HT", "B1", 470.0), C ("PS.C0", "B1", "0", 100e-6), L ("PS.L", "B1", "B2", 5.0, 100.0), C ("PS.C2", "B2", "0", 50e-6), R ("PS.RP", "B2", "BP", 10e3), C ("PS.CP", "BP", "0", 22e-6),
    V ("S1", "E1", 240.0), V ("S2", "E2", 256.0), V ("S3", "E3", 265.0),
    R ("R3", "in", "0", 1e6), R ("R2", "in", "g1", 34e3),

    // Green, ours down to the 1.5k with 22 uF at its first cathode: the common American clean circuit, tone network behind the first plate, bright
    // capacitors over the gain pot
    triode ("V1A", "12AX7", "ga.p", "g1", "ga.k").on (way, green), R ("ga.Ra", "E1", "ga.p", 100e3).on (way, green), R ("ga.Rk", "ga.k", "0", 1500.0).on (way, green), C ("ga.Ck", "ga.k", "0", 22e-6).on (way, green),
    C ("gt.Ct", "ga.p", "gt.h", 330e-12).on (way, green), R ("gt.Rs", "ga.p", "gt.x", 82e3).on (way, green), C ("gt.Cb", "gt.x", "gt.l", 68e-9).on (way, green), C ("gt.Cm", "gt.x", "gt.m", 33e-9).on (way, green),
    pot ("gt.T", "gt.l", "gt.o", "gt.h", 250e3, Law::linear, treble1).on (way, green), rheostat ("gt.B", "gt.l", "gt.m", 250e3, Law::audio15, bass1).on (way, green), rheostat ("gt.M", "gt.m", "0", 25e3, Law::linear, middle1).on (way, green),
    pot ("gG", "0", "gw", "gt.o", 1e6, Law::audio15, gain1).on (way, green), C ("gB1", "gt.o", "gw", 120e-12).on (way, green).on (bright, 2), C ("gB2", "gt.o", "gw", 470e-12).on (way, green).on (bright, 4),
    R ("gR", "gw", "gg", 100e3).on (way, green), R ("gQ", "gg", "0", 150e3).on (way, gL), R ("gQ1", "gg", "0", 470e3).on (way, gH),
    triode ("V2A", "12AX7", "gb.p", "gg", "gb.k").on (way, green), R ("gb.Ra", "E2", "gb.p", 100e3).on (way, green), R ("gb.Rk", "gb.k", "0", 1500.0).on (way, green), C ("gb.Ck", "gb.k", "0", 22e-6).on (way, gH),
    C ("gC", "gb.p", "gv", 47e-9).on (way, green), pot ("gV", "0", "out", "gv", 1e6, Law::audio15, volume1).on (way, green),

    // Blue, red and Plexi: the first stage and both gain pots at its plate
    triode ("V1", "12AX7", "a.p", "g1", "a.k").on (way, dirty), R ("a.Ra", "E1", "a.p", 100e3).on (way, dirty), R ("a.Rk", "a.k", "0", 820.0).on (way, dirty), C ("a.Ck", "a.k", "0", 0.68e-6).on (way, dirty),
    C ("C2", "a.p", "vt", 4.7e-9).on (way, dirty),
    pot ("G2", "0", "w2", "vt", 1e6, Law::audio15, gain2).on (way, dirty), pot ("G3", "0", "w3", "vt", 1e6, Law::audio15, gain3).on (way, dirty),
    R ("K2", "w2", "w", 1.0).on (way, dirty).on (pick, 1), R ("K3", "w3", "w", 1.0).on (way, dirty).on (pick, 2),
    C ("C3a", "vt", "w", 330e-12).on (way, dirty).on (bright, 2), C ("C3b", "vt", "w", 1e-9).on (way, dirty).on (bright, 4),         // B2 is the trace; B1 ours
    R ("R25", "w", "g2", 470e3).on (way, drive), C ("C14", "w", "g2", 470e-12).on (way, drive), R ("R7", "g2", "0", 500e3).on (way, drive), R ("R6", "g2", "0", 100e3).on (way, drive).on (boost2, 1),
    triode ("V2", "12AX7", "b.p", "g2", "b.k").on (way, drive), R ("b.Ra", "E2", "b.p", 100e3).on (way, drive), C ("b.Ca", "E2", "b.p", 1e-9).on (way, drive), R ("R9", "b.k", "0", 4750.0).on (way, drive), R ("R10", "b.k", "0", 4750.0).on (way, bH | rH), C ("C4", "b.k", "0", 2.2e-6).on (way, bH | rH),
    C ("C5", "b.p", "c5", 2.2e-9).on (way, drive),
    R ("R11", "c5", "n3", 500e3).on (way, red), R ("R12", "n3", "0", 500e3).on (way, red), R ("R15", "n3", "g3", 500e3).on (way, red), C ("C6", "n3", "g3", 470e-12).on (way, red),
    triode ("V3", "12AX7", "c.p", "g3", "c.k").on (way, red), R ("c.Ra", "E2", "c.p", 100e3).on (way, red), C ("c.Ca", "E2", "c.p", 470e-12).on (way, red), R ("R14", "c.k", "0", 10e3).on (way, red), R ("R14b", "c.k", "c.m", 2700.0).on (way, red), C ("C14b", "c.m", "0", 220e-9).on (way, red),
    C ("C7", "c.p", "c7", 22e-9).on (way, red), R ("R18", "c7", "g4", 500e3).on (way, red),
    R ("R11b", "c5", "g4", 500e3).on (way, blue),                                             // the relay leads past the third stage
    R ("R25p", "w", "g4", 470e3).on (way, px), C ("C14p", "w", "g4", 470e-12).on (way, px),        // and here past the second as well
    R ("R19", "g4", "0", 500e3).on (way, dirty),
    triode ("V4", "12AX7", "d.p", "g4", "d.k").on (way, dirty), R ("d.Ra", "E3", "d.p", 100e3).on (way, dirty), R ("R16", "d.k", "0", 1000.0).on (way, dirty),
    triode ("V5", "12AX7", "E3", "d.p", "e.k").on (way, dirty), R ("R20", "e.k", "0", 100e3).on (way, dirty),
    C ("C11", "e.k", "t.h", 470e-12).on (way, dirty), R ("R21", "e.k", "t.x", 33e3).on (way, dirty), C ("C12", "t.x", "t.l", 22e-9).on (way, dirty), C ("C13", "t.x", "t.w", 22e-9).on (way, dirty),
    pot ("R22", "t.l", "t.o", "t.h", 250e3, Law::linear, treble).on (way, dirty), rheostat ("R23", "t.l", "t.m", 1e6, Law::audio15, bass).on (way, dirty), pot ("R24", "0", "t.w", "t.m", 25e3, Law::linear, middle).on (way, dirty),
    pot ("P2", "0", "p2", "t.o", 1e6, Law::audio15, volume2).on (way, dirty), pot ("P3", "0", "p3", "t.o", 1e6, Law::audio15, volume3).on (way, dirty),
    R ("KV2", "p2", "out", 1.0).on (way, dirty).on (pick, 1), R ("KV3", "p3", "out", 1.0).on (way, dirty).on (pick, 2),

    // Phase inverter; presence at its foot, 100k of feedback, and in front of that the Excursion: nothing, 1M / 470 pF / 220k, or 1M / 470 pF
    C ("PI.Ci", "out", "PI.g1", 22e-9), R ("PI.Rg1", "PI.g1", "PI.j", 1e6), R ("PI.Rg2", "PI.g2", "PI.j", 1e6), R ("PI.Rk", "PI.k", "PI.j", 470.0), R ("PI.Rt", "PI.j", "fb", 10e3), C ("PI.C2", "PI.g2", "fb", 100e-9),
    triode ("PIA", "12AX7", "PI.a", "PI.g1", "PI.k"), triode ("PIB", "12AX7", "PI.b", "PI.g2", "PI.k"), R ("PI.Ra", "BP", "PI.a", 82e3), R ("PI.Rb", "BP", "PI.b", 100e3), C ("PI.Cab", "PI.a", "PI.b", 47e-12),
    R ("RTL", "fb", "0", 4700.0), C ("CPR", "fb", "pr", 100e-9),
    rheostat ("PRA", "pr", "0", 25e3, Law::linear, presA, true).on (net, 7), rheostat ("PRB", "pr", "0", 25e3, Law::linear, presB, true).on (net, 56),
    R ("EX.T", "spk", "ex", 1.0).on (net, 9), R ("EX.R", "spk", "ex", 1e6).on (net, 54), C ("EX.C", "spk", "ex", 470e-12).on (net, 54), R ("EX.M", "spk", "ex", 220e3).on (net, 18), R ("RFB", "ex", "fb", 100e3),

    // Four EL34, ours: two of them, triodes, or a resistor at the cathodes instead of the bias
    C ("OUT.C1", "PI.a", "OUT.d1", 22e-9).charges ("OUT.V1", false), C ("OUT.C2", "PI.b", "OUT.d2", 22e-9).charges ("OUT.V2", false),
    V ("OUT.VB", "bias", -45.0).on (out, kFixed).idle(), V ("OUT.VS", "bias", 0.0).on (out, kSelf).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rk1", "OUT.k", "0", 1.0).on (out, kFixed), R ("OUT.Rk2", "OUT.k", "0", 150.0).on (out, 0x50), R ("OUT.Rk3", "OUT.k", "0", 300.0).on (out, 0xA0), C ("OUT.Ck", "OUT.k", "0", 220e-6).on (out, kSelf),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 2800.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 2800.0),
    R ("OUT.Rc1", "B2", "OUT.s1", 500.0).on (out, kPentode), R ("OUT.Rc2", "B2", "OUT.s2", 500.0).on (out, kPentode), R ("OUT.Rt1", "OUT.p1", "OUT.s1", 500.0).on (out, kTriode), R ("OUT.Rt2", "OUT.p2", "OUT.s2", 500.0).on (out, kTriode),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "OUT.k", "OUT.s1", 2.0).on (out, kFull), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "OUT.k", "OUT.s2", 2.0).on (out, kFull),
    pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "OUT.k", "OUT.s1", 1.0).on (out, kHalf), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "OUT.k", "OUT.s2", 1.0).on (out, kHalf),
    transformer ("OT", "OUT.p1", "B1", "OUT.p2", "spk", 7.5, 25.0, 0.012, 60.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == out + 1);

const LaneData kLane { { "amp.rapture-three", "Rapture Three", "Bogner Ecstasy 101B",
    "All three channels, solved from parts lists. The overdrive preamplifier follows a trace by players with later corrections; the blue channel leaves out its third stage and Plexi two of them, as people who had the drawing describe it. Excursion is the network that they name. Not published, and ours: the green channel, for which the common American clean circuit stands, with a first tube of its own; the volume pots, the bright capacitors N and B1, supply, bias, transformer and how class A is made. The effects loop is taken as off, its Master Vol. and Mix are left out. Half power keeps the impedance switch where it is. Sag to Load are added.",
    Method::behavioural, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B1", 42.0 }, "spk", "out", 120.0, false, 4, -21.3, 0.0 },
    shown, derive, { way, out }, nullptr };
} // namespace
const LaneData& ecstatic() { return kLane; }
} // namespace mr::amp::lane
