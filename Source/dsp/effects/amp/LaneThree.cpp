// Mesa/Boogie Dual Rectifier Solo Head with three channels, from the makers' preliminary drawing of 2001: block diagram, supplies,
// three preamplifier sheets and the power section. The later handwriting on them says which relay is on in which mode. Voltages at the
// nodes are those printed. Bold and tube against Spongy and silicon, and the data of the transformers are ours. So are two filters: 120 uF
// behind the choke and 60 uF behind the 2.7k instead of 30 uF each. With those of the drawing the model motorboats at 60 Hz once bass and
// every volume stand at 10.
//
// Its nearest relative by circuit is the makers' own two-channel head, amp.twin-rectifier-100: in channels 2 and 3 most parts stand at the
// same places there, as they do in the two real amplifiers. Channel 1, the loop with Output and Solo and the presence that moves are only here.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { channel, gain1, treble1, middle1, bass1, presence1, master1, mode1, gain2, treble2, middle2, bass2, presence2, master2, mode2, gain3, treble3, middle3, bass3, presence3, master3, mode3,
       output, solo, soloOn, loop, send, rect, bottles, variac, head, powerAmp, sag, ripple, hum, bias, biasShift, level, load, shown, way = shown, hot, high, lift };
constexpr unsigned clean = 1, pushed = 2, raw2 = 4, vin2 = 8, mod2 = 16, raw3 = 32, vin3 = 64, mod3 = 128, one = clean | pushed, two = raw2 | vin2 | mod2, red = raw3 | vin3 | mod3, high23 = two | red, mod = mod2 | mod3, raw = raw2 | raw3, four = 15, six = 240;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 2.0f, "1 Green|2 Orange|3 Red" },
    { "gain1", "Ch 1 Gain", Unit::none, 5.0f }, { "treble1", "Ch 1 Treble", Unit::none, 5.5f }, { "middle1", "Ch 1 Mid", Unit::none, 5.0f }, { "bass1", "Ch 1 Bass", Unit::none, 4.0f }, { "presence1", "Ch 1 Presence", Unit::none, 5.0f }, { "master1", "Ch 1 Master", Unit::none, 7.0f }, { "mode1", "Ch 1 Mode", Unit::choice, 0.0f, "Clean|Pushed" },
    { "gain2", "Ch 2 Gain", Unit::none, 5.0f }, { "treble2", "Ch 2 Treble", Unit::none, 6.0f }, { "middle2", "Ch 2 Mid", Unit::none, 5.0f }, { "bass2", "Ch 2 Bass", Unit::none, 4.0f }, { "presence2", "Ch 2 Presence", Unit::none, 5.0f }, { "master2", "Ch 2 Master", Unit::none, 4.0f }, { "mode2", "Ch 2 Mode", Unit::choice, 1.0f, "Raw|Vintage|Modern" },
    { "gain3", "Ch 3 Gain", Unit::none, 6.0f }, { "treble3", "Ch 3 Treble", Unit::none, 6.0f }, { "middle3", "Ch 3 Mid", Unit::none, 4.5f }, { "bass3", "Ch 3 Bass", Unit::none, 3.5f }, { "presence3", "Ch 3 Presence", Unit::none, 5.0f }, { "master3", "Ch 3 Master", Unit::none, 4.0f }, { "mode3", "Ch 3 Mode", Unit::choice, 2.0f, "Raw|Vintage|Modern" },
    { "output", "Output", Unit::none, 5.0f }, { "solo", "Solo", Unit::none, 5.0f }, { "soloOn", "Solo switch", Unit::choice, 0.0f, "Off|On" }, { "loop", "FX loop, Output and Solo", Unit::choice, 1.0f, "Bypass|Active" }, { "send", "Send Level", Unit::none, 6.0f },
    { "rect", "Rectifier", Unit::choice, 1.0f, "Vacuum tube|Silicon diode" }, { "tubes", "Bias select", Unit::choice, 0.0f, "6L6|EL34" }, { "variac", "Power", Unit::choice, 0.0f, "Bold|Spongy" }, { "head", "Head", Unit::choice, 0.0f, "Dual Rectifier, 100 W|Triple Rectifier, 150 W" },
    { "powerAmp", "Power Amp", Unit::onOff, 1.0f }, { "sag", "Sag", Unit::none, 5.0f }, { "ripple", "Ripple", Unit::none, 5.0f }, { "hum", "Hum", Unit::none, 0.0f },
    { "bias", "Bias", Unit::none, 5.0f }, { "biasShift", "Bias Shift", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f }, { "load", "Load", Unit::choice, 0.0f, "Loudspeaker|Resistor" },
    { "_way", "", Unit::choice, 7.0f, "1|2|3|4|5|6|7|8" }, { "_hot", "", Unit::choice, 1.0f, "0|1" }, { "_high", "", Unit::choice, 1.0f, "TB|DB|TS|DS|3TB|3DB|3TS|3DS" }, { "_lift", "", Unit::none, 0.0f },
};
void derive (const float* f, float* inner)
{
    const int c = (int) (f[channel] + 0.5f);
    inner[way - shown] = c == 0 ? f[mode1] : c == 1 ? 2.0f + f[mode2] : 5.0f + f[mode3];
    inner[hot - shown] = c > 0 ? 1.0f : 0.0f; inner[high - shown] = f[rect] + 2.0f * f[variac] + 4.0f * f[head];
    inner[lift - shown] = f[soloOn] > 0.5f ? f[solo] : 0.0f;
}

const Part kParts[] = {
    V ("HT", "A", 440.0).on (high, 1 | 16), V ("HT", "A", 476.0).on (high, 2 | 32), V ("HT", "A", 392.0).on (high, 4 | 64), V ("HT", "A", 424.0).on (high, 8 | 128),
    C ("PS.CA", "A", "0", 110e-6), L ("PS.L", "A", "B", 4.0, 100.0), C ("PS.CB", "B", "0", 120e-6), R ("PS.R27", "B", "C", 2700.0), C ("PS.CC", "C", "0", 60e-6), R ("PS.R15", "C", "D", 15e3), C ("PS.CD", "D", "0", 20e-6), R ("PS.R22", "C", "E", 22e3), C ("PS.CE", "E", "0", 20e-6),
    R ("Rin", "in", "0", 1e6), R ("Rw", "in", "g1", 1.0),
    triode ("V1a", "12AX7", "a.p", "g1", "a.k"), R ("a.Ra", "E", "a.p", 220e3), R ("a.Rk", "a.k", "0", 1800.0), C ("a.Ck", "a.k", "a.m", 1e-6), R ("a.Rm", "a.m", "0", 100.0),

    // Channel 1: tone network at the first plate, gain behind it. Pushed doubles up the treble capacitor and takes the 3.3M away
    C ("t.C1", "a.p", "0", 1e-9).on (way, one), C ("t.Ct", "a.p", "t.h", 250e-12).on (way, one), C ("t.C2", "t.p", "t.h", 2e-9).on (way, one), R ("t.R10", "a.p", "t.p", 10e6).on (way, clean), R ("RY5a", "a.p", "t.p", 100.0).on (way, pushed), R ("t.Rs", "a.p", "t.x", 150e3).on (way, one),
    C ("t.Cb", "t.x", "t.l", 100e-9).on (way, one), C ("t.Cm", "t.x", "t.m", 47e-9).on (way, one), pot ("t.T", "t.l", "t.o", "t.h", 250e3, Law::audio15, treble1).on (way, one), rheostat ("t.B", "t.l", "t.m", 250e3, Law::audio15, bass1).on (way, one), rheostat ("t.M", "t.m", "0", 25e3, Law::audio15, middle1).on (way, one),
    pot ("G1", "0", "w", "t.o", 1e6, Law::audio15, gain1).on (way, one), C ("G1c", "t.o", "w", 120e-12).on (way, one), R ("J175", "w", "g2", 125.0).on (way, one),

    // Channels 2 and 3: 2.2M with 82 pF, and in Vintage and Modern 680k with 2 nF beside it
    C ("a.C", "a.p", "s", 20e-9).on (way, high23), R ("s.R", "s", "0", 2.2e6).on (way, high23), R ("s.R2", "s", "gt", 2.2e6).on (way, high23), C ("s.C2", "s", "gt", 82e-12).on (way, high23), R ("s.R6", "s", "gt", 680e3).on (way, high23 & ~raw), C ("s.C6", "s", "gt", 2e-9).on (way, high23 & ~raw),
    pot ("G2", "0", "w", "gt", 250e3, Law::audio15, gain2).on (way, two), pot ("G3", "0", "w", "gt", 250e3, Law::audio15, gain3).on (way, red), C ("G2c", "gt", "w", 1e-9).on (way, high23), R ("R475", "w", "g2", 475e3).on (way, high23),
    C ("g2.C", "g2", "0", 20e-12), triode ("V2a", "12AX7", "b.p", "g2", "b.k"), R ("b.Ra", "D", "b.p", 100e3), R ("b.Rk", "b.k", "0", 1800.0), C ("b.Ck", "b.k", "b.m", 1e-6), R ("b.Rm", "b.m", "0", 100.0), C ("b.C15", "b.k", "0", 15e-6).on (way, one),

    // Channel 1 goes on through one more stage
    C ("c.C", "b.p", "c1", 47e-9).on (way, one), R ("c.R33", "c1", "g3", 3.3e6).on (way, one), C ("c.C39", "c1", "g3", 39e-12).on (way, one), C ("c.C2", "c2", "g3", 2e-9).on (way, one), R ("c.R20", "c2", "0", 20e6).on (way, clean), R ("RY5b", "c1", "c2", 100.0).on (way, pushed), R ("c.R3", "g3", "0", 330e3).on (way, one), C ("c.C47", "g3", "0", 47e-12).on (way, one),
    triode ("V1b", "12AX7", "c.p", "g3", "c.k").on (way, one), R ("c.Ra", "D", "c.p", 100e3).on (way, one), R ("c.Rk", "c.k", "0", 1500.0).on (way, one), C ("c.Co", "c.p", "c3", 47e-9).on (way, one), R ("c.R22", "c3", "c4", 220e3).on (way, one),
    R ("RY5c", "c4", "m1", 100.0).on (way, clean), R ("c.R15", "c4", "m1", 1.5e6).on (way, pushed), R ("c.R33b", "c4", "c5", 330e3).on (way, pushed), C ("c.C47b", "c5", "m1", 47e-12).on (way, pushed),
    C ("P1c", "m1", "p1", 2e-9).on (way, one), rheostat ("P1", "p1", "0", 250e3, Law::linear, presence1).on (way, one), C ("m1.C", "m1", "0", 250e-12).on (way, one), pot ("M1", "0", "oa", "m1", 1e6, Law::audio15, master1).on (way, one),

    // Channels 2 and 3 through a cold stage, a warm one and a follower into the tone network
    C ("d.C", "b.p", "d1", 20e-9).on (way, high23), R ("d.R", "d1", "g4", 475e3).on (way, high23), R ("d.R1", "g4", "0", 1e6).on (way, high23), triode ("V2b", "12AX7", "d.p", "g4", "d.k").on (way, high23), R ("d.Ra", "D", "d.p", 100e3).on (way, high23), C ("d.Ca", "D", "d.p", 1e-9).on (way, high23), R ("d.Rk", "d.k", "0", 39e3).on (way, high23),
    C ("e.C", "d.p", "e1", 20e-9).on (way, high23), R ("e.R3", "e1", "0", 330e3).on (way, high23), R ("e.R2", "e1", "g5", 220e3).on (way, high23), triode ("V3a", "12AX7", "e.p", "g5", "e.k").on (way, high23), R ("e.Ra", "C", "e.p", 220e3).on (way, high23), R ("e.Rk", "e.k", "0", 1800.0).on (way, high23), C ("e.Ck", "e.k", "e.m", 1e-6).on (way, high23), R ("e.Rm", "e.m", "0", 100.0).on (way, high23),
    triode ("V3b", "12AX7", "C", "e.p", "f.k").on (way, high23), R ("f.Rk", "f.k", "0", 100e3).on (way, high23),
    C ("v.Ct", "f.k", "v.h", 500e-12).on (way, high23), C ("v.C18", "f.k", "v.h", 180e-12).on (way, mod3), R ("v.Rs", "f.k", "v.x", 47e3).on (way, high23), C ("v.Cb", "v.x", "v.l", 20e-9).on (way, high23), C ("v.Cm", "v.x", "v.w", 20e-9).on (way, high23),
    pot ("T2", "v.l", "v.o", "v.h", 250e3, Law::linear, treble2).on (way, two), rheostat ("B2", "v.l", "v.m", 1e6, Law::audio15, bass2).on (way, two), pot ("D2", "0", "v.w", "v.m", 25e3, Law::linear, middle2).on (way, two),
    pot ("T3", "v.l", "v.o", "v.h", 250e3, Law::linear, treble3).on (way, red), rheostat ("B3", "v.l", "v.m", 1e6, Law::audio15, bass3).on (way, red), pot ("D3", "0", "v.w", "v.m", 25e3, Law::linear, middle3).on (way, red),
    // Presence: a drain for the treble here (channel 2 in Raw, channel 3 in Modern), otherwise at the feedback
    R ("q.R2", "v.o", "q1", 33e3).on (way, two), R ("q.R3", "v.o", "q1", 22e3).on (way, red), C ("q.C", "q1", "q2", 3e-9).on (way, high23), R ("q.g", "q2", "0", 1.0).on (way, vin2 | mod2 | raw3 | vin3),
    rheostat ("P2r", "q2", "0", 25e3, Law::linear, presence2).on (way, raw2), rheostat ("P3m", "q2", "0", 100e3, Law::linear, presence3).on (way, mod3),
    pot ("M2", "0", "ob", "v.o", 1e6, Law::audio15, master2).on (way, two), pot ("M3", "0", "ob", "v.o", 1e6, Law::audio15, master3).on (way, red), C ("m3.C", "ob", "0", 10e-12).on (way, red),

    // The loop, with nothing in it: follower, Send Level, a stage, Output with Solo at its foot. The relays reach from each master to the
    // coupling capacitor behind them, so that the stages that are not played cost nothing
    C ("h.C1", "oa", "h1", 100e-9).on (loop, 2).on (way, one), C ("h.C2", "ob", "h1", 100e-9).on (loop, 2).on (way, high23), R ("h.R1", "C", "h1", 2.2e6).on (loop, 2), R ("h.R2", "h1", "0", 2.2e6).on (loop, 2), triode ("V4a", "12AX7", "C", "h1", "h.k").on (loop, 2), R ("h.Rk", "h.k", "0", 100e3).on (loop, 2), C ("h.Co", "h.k", "h2", 220e-9).on (loop, 2), pot ("SL", "0", "h3", "h2", 25e3, Law::audio15, send).on (loop, 2), R ("h.R47", "h3", "0", 47e3).on (loop, 2),
    triode ("V4b", "12AX7", "i.p", "h3", "i.k").on (loop, 2), R ("i.Ra", "C", "i.p", 120e3).on (loop, 2), R ("i.Rk", "i.k", "0", 2200.0).on (loop, 2), C ("i.Ck", "i.k", "0", 15e-6).on (loop, 2), C ("i.Co", "i.p", "i1", 47e-9).on (loop, 2),
    pot ("OL", "i2", "o2", "i1", 250e3, Law::audio15, output).on (loop, 2), R ("i.R33", "i1", "i3", 330e3).on (loop, 2), C ("i.C47", "i3", "o2", 47e-12).on (loop, 2), rheostat ("SO", "i2", "0", 250e3, Law::audio15, lift).on (loop, 2),

    // Phase inverter and feedback. In Modern the feedback is off
    C ("V5.Ci", "o2", "V5.g1", 20e-9).on (loop, 2), C ("V5.Ci1", "oa", "V5.g1", 20e-9).on (loop, 1).on (way, one), C ("V5.Ci2", "ob", "V5.g1", 20e-9).on (loop, 1).on (way, high23), R ("V5.Rg1", "V5.g1", "V5.j", 1e6), R ("V5.Rg2", "V5.g2", "V5.j", 1e6), R ("V5.Rk", "V5.k", "V5.j", 470.0), R ("V5.Rt", "V5.j", "fb", 10e3), R ("V5.R47", "fb", "0", 4700.0), C ("V5.C2", "V5.g2", "fb", 100e-9),
    triode ("V5b", "12AX7", "V5.a", "V5.g1", "V5.k"), triode ("V5a", "12AX7", "V5.b", "V5.g2", "V5.k"), R ("V5.Ra", "C", "V5.a", 82e3), R ("V5.Rb", "C", "V5.b", 91e3), C ("V5.Cab", "V5.a", "V5.b", 75e-12), C ("V5.Ca", "V5.a", "C", 120e-12), C ("V5.Cb", "V5.b", "C", 120e-12),
    C ("PR.C", "fb", "pr", 100e-9), rheostat ("P2f", "pr", "0", 25e3, Law::linear, presence2, true).on (way, vin2 | mod2), rheostat ("P3f", "pr", "0", 100e3, Law::linear, presence3, true).on (way, raw3 | vin3),
    C ("CNF", "spk", "nf", 100e-9), R ("RNF", "nf", "fb", 47e3).on (way, 255u & ~mod),
    C ("OUT.C1", "V5.a", "OUT.d1", 47e-9).charges ("OUT.V1", false), C ("OUT.C2", "V5.b", "OUT.d2", 47e-9).charges ("OUT.V2", false), V ("OUT.VB", "bias", -52.0).on (bottles, 1).idle(), V ("OUT.VB", "bias", -39.0).on (bottles, 2).idle(), R ("OUT.Rg1", "OUT.d1", "bias", 220e3), R ("OUT.Rg2", "OUT.d2", "bias", 220e3),
    R ("OUT.Rs1", "OUT.d1", "OUT.g1", 750.0), R ("OUT.Rs2", "OUT.d2", "OUT.g2", 750.0), R ("OUT.Rc1", "B", "OUT.s1", 500.0), R ("OUT.Rc2", "B", "OUT.s2", 500.0),
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (bottles, 1).on (high, four), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (bottles, 1).on (high, four), pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 2.0).on (bottles, 2).on (high, four), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 2.0).on (bottles, 2).on (high, four),
    // Triple Rectifier: three tubes a side. Each has resistors of its own, so a side has a third less of them than with two
    pentode ("OUT.V1", "6L6GC", "OUT.p1", "OUT.g1", "0", "OUT.s1", 3.0).on (bottles, 1).on (high, six), pentode ("OUT.V2", "6L6GC", "OUT.p2", "OUT.g2", "0", "OUT.s2", 3.0).on (bottles, 1).on (high, six), pentode ("OUT.V1", "EL34", "OUT.p1", "OUT.g1", "0", "OUT.s1", 3.0).on (bottles, 2).on (high, six), pentode ("OUT.V2", "EL34", "OUT.p2", "OUT.g2", "0", "OUT.s2", 3.0).on (bottles, 2).on (high, six),
    R ("OUT.Rs1t", "OUT.d1", "OUT.g1", 1500.0).on (high, six), R ("OUT.Rs2t", "OUT.d2", "OUT.g2", 1500.0).on (high, six), R ("OUT.Rc1t", "B", "OUT.s1", 1000.0).on (high, six), R ("OUT.Rc2t", "B", "OUT.s2", 1000.0).on (high, six),
    transformer ("OT", "OUT.p1", "A", "OUT.p2", "spk", 7.906, 25.0, 0.008, 40.0), R ("RL", "spk", "0", 8.0),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == lift + 1);

// Resistance of the supply for 100 and for 150 W. The rectifier tubes show in the voltage at rest; their own resistance was meant to be 140 ohm but
// never reached the sound, because the supply was measured before the switch was set, and saved rigs keep what they had
const double kBehind[8] { 42.0, 42.0, 42.0, 42.0, 28.0, 28.0, 28.0, 28.0 };
const LaneData kLane { { "amp.three-lane-100", "Three Lane 100", "Mesa/Boogie Dual Rectifier Solo Head, three channels, and Triple Rectifier",
    "Three channels with their own dials and modes, both rectifiers, Bold and Spongy, bias select, Output and Solo, solved from the makers' preliminary drawing. Where presence sits in each mode follows the notes on that drawing: in channel 2 Modern it is left at the open feedback and does little. The drawing gives no voltages for the tube rectifier and Spongy, and no data of the transformers: those are ours, and two supply filters are larger than drawn, which keeps the model from motorboating with everything at 10. Output, Solo and Send Level work while the loop is active, as on the head; the loop itself is empty, and its Mix Level is left out. The Head switch makes a Triple Rectifier of it: the same preamplifier in front of six output tubes instead of four, and three rectifier tubes instead of two; the output transformer keeps its ratio, which is ours in both. Channels 2 and 3 are close to the two-channel head, as the real ones are. Sag to Load are added.",
    Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "A", 42.0, 42.0, high, kBehind }, "spk", "V5.g1", 100.0, false, 4, -22.4, -9.4 },
    shown, derive, { hot, high, bottles, loop }, nullptr };
} // namespace
const LaneData& three() { return kLane; }
} // namespace mr::amp::lane
