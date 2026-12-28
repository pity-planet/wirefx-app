// Alembic F-2B, stereo tube preamplifier in one rack unit: both of its channels, both jacks of each, and what its makers say can be done with the
// two: one, the other, both on the mono output, or one into the other. From the makers' own drawing "F-2B Stereo Preamp, starting with serial
// number 143" with every value on it, and from their data sheet: input sensitivity, largest swing, impedances, and four curves of the tone controls.
//
// How near it is to a blackface front end: as near as its history says. Up to the grid of the second triode each channel is the normal channel of
// Fender's AB763 circuit, part for part: 100k and 1.5k, 250 pF, 100k, 0.1 and 0.047 uF, 250k, 250k and 10k, 1M with 120 pF across it. What is not:
//
//   * Jack 1 goes straight to the grid. A Fender has two times 68k there. Jack 2 is the pad: 6 dB less, 136k.
//   * 50 uF at each cathode in place of 25.
//   * Behind the second plate there is nothing: 0.1 uF, 1M and the jack. No mixing resistors, no phase inverter, no transformer. What is heard is the plate of a
//     12AX7 with 40k behind it, and it swings 150 V from peak to peak before it clips.
//     So it matters what it is plugged into: a line input of 10k takes 12 dB and the lows below 50 Hz. The data sheet has 8 mV for 1 V, and only there is it near that (6 mV). Plugged into (ours) chooses.
//   * The four triodes hang on one point behind 1.5k that has no capacitor of its own (the last one stands in front of the 1.5k), so that each stage hears the
//     others through it. It is solved that way: X is a node of the circuit, not a supply.
//     Not with A into B: there it is held still, or four stages with every dial at 10 howl through it, as they may in the original.
//   * A into B: four stages in a row, with both tone networks among them. The data sheet proposes it for distortion.
//
// Ours: the high voltage (the drawing prints none; 265 V behind the doubler gives the swing of the data sheet), 10k of a pickup in front of the jack,
// and that the first capacitor holds still. Ripple and hum are left out.
#include "LaneAmp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { route, jackA, brightA, volumeA, bassA, middleA, trebleA, jackB, brightB, volumeB, bassB, middleB, trebleB, into, level, shown, way = shown, ja, ba, jb, bb };
constexpr unsigned onlyA = 1, onlyB = 2, both = 4, cascade = 8, withA = onlyA | both | cascade, withB = onlyB | both | cascade, one = 1, two = 2, on = 2;

const Knob kKnobs[] = {
    { "route", "Channels", Unit::choice, 0.0f, "A|B|A and B, mono output|A into B" },
    { "jackA", "A Input", Unit::choice, 0.0f, "1|2 (-6 dB)" }, { "brightA", "A Bright", Unit::choice, 0.0f, "Off|On" }, { "volumeA", "A Volume", Unit::none, 5.0f }, { "bassA", "A Bass", Unit::none, 3.0f }, { "middleA", "A Middle", Unit::none, 7.0f }, { "trebleA", "A Treble", Unit::none, 4.0f },
    { "jackB", "B Input", Unit::choice, 0.0f, "1|2 (-6 dB)" }, { "brightB", "B Bright", Unit::choice, 0.0f, "Off|On" }, { "volumeB", "B Volume", Unit::none, 5.0f }, { "bassB", "B Bass", Unit::none, 3.0f }, { "middleB", "B Middle", Unit::none, 7.0f }, { "trebleB", "B Treble", Unit::none, 4.0f },
    { "into", "Plugged into", Unit::choice, 0.0f, "Instrument input, 1M|Line input, 10k" }, { "level", "Level", Unit::decibel, 0.0f },
    { "_way", "", Unit::choice, 0.0f, "1|2|3|4" }, { "_ja", "", Unit::choice, 0.0f, "1|2" }, { "_ba", "", Unit::choice, 0.0f, "1|2" }, { "_jb", "", Unit::choice, 0.0f, "1|2" }, { "_bb", "", Unit::choice, 0.0f, "1|2" },
};
void derive (const float* f, float* inner)
{
    const int r = std::clamp ((int) std::lround (f[route]), 0, 3); const bool a = r != 1, b = r != 0;
    inner[0] = (float) r; inner[1] = a ? f[jackA] : 0.0f; inner[2] = a ? f[brightA] : 0.0f; inner[3] = b ? f[jackB] : 0.0f; inner[4] = b ? f[brightB] : 0.0f;
}

const Part kParts[] = {
    V ("C17", "B", 265.0), R ("R31", "B", "M", 1500.0), C ("C18", "M", "0", 20e-6), R ("R32", "M", "X", 1500.0), R ("R33", "X", "0", 470e3), gain ("Hold", "B", "Xh", 0.95), R ("Hold.on", "Xh", "X", 1.0).on (way, cascade),
    R ("Rpickup", "in", "j", 10e3), R ("J1", "j", "a.j", 1.0).on (way, withA), R ("J3", "j", "b.j", 1.0).on (way, onlyB | both),

    R ("J2", "a.j", "a.g", 1.0).on (way, withA).on (ja, one), R ("R1", "a.j", "a.g", 68e3).on (way, withA).on (ja, two), R ("R2", "a.g", "0", 68e3).on (way, withA).on (ja, two), R ("R5", "a.g", "0", 1e6),
    triode ("V1A", "12AX7", "a.p", "a.g", "a.k").on (way, withA), R ("R7", "X", "a.p", 100e3).on (way, withA), R ("R8", "a.k", "0", 1500.0).on (way, withA), C ("C1", "a.k", "0", 50e-6).on (way, withA),
    C ("C3", "a.p", "a.t", 250e-12).on (way, withA), R ("R11", "a.p", "a.s", 100e3).on (way, withA), C ("C4", "a.s", "a.b", 0.1e-6).on (way, withA), C ("C5", "a.s", "a.m", 0.047e-6).on (way, withA),
    pot ("R13", "a.b", "a.w", "a.t", 250e3, Law::audio10, trebleA).on (way, withA), rheostat ("R14", "a.b", "a.m", 250e3, Law::audio10, bassA).on (way, withA), rheostat ("R15", "a.m", "0", 10e3, Law::audio10, middleA).on (way, withA),
    pot ("R19", "0", "a.v", "a.w", 1e6, Law::audio10, volumeA).on (way, withA), C ("C9", "a.w", "a.v", 120e-12).on (way, withA).on (ba, on),
    triode ("V1B", "12AX7", "a.q", "a.v", "a.c").on (way, withA), R ("R21", "X", "a.q", 100e3).on (way, withA), R ("R22", "a.c", "0", 1500.0).on (way, withA), C ("C11", "a.c", "0", 50e-6).on (way, withA),
    C ("C13", "a.q", "a.o", 0.1e-6).on (way, withA), R ("R25", "a.o", "0", 1e6).on (way, withA), R ("A.idle", "X", "0", 135e3).on (way, onlyB),       // the tube that is not played draws its current all the same

    R ("cord", "a.o", "b.j", 1.0).on (way, cascade), R ("J4", "b.j", "b.g", 1.0).on (way, withB).on (jb, one), R ("R3", "b.j", "b.g", 68e3).on (way, withB).on (jb, two), R ("R4", "b.g", "0", 68e3).on (way, withB).on (jb, two), R ("R6", "b.g", "0", 1e6),
    triode ("V2A", "12AX7", "b.p", "b.g", "b.k").on (way, withB), R ("R9", "X", "b.p", 100e3).on (way, withB), R ("R10", "b.k", "0", 1500.0).on (way, withB), C ("C2", "b.k", "0", 50e-6).on (way, withB),
    C ("C6", "b.p", "b.t", 250e-12).on (way, withB), R ("R12", "b.p", "b.s", 100e3).on (way, withB), C ("C7", "b.s", "b.b", 0.1e-6).on (way, withB), C ("C8", "b.s", "b.m", 0.047e-6).on (way, withB),
    pot ("R16", "b.b", "b.w", "b.t", 250e3, Law::audio10, trebleB).on (way, withB), rheostat ("R17", "b.b", "b.m", 250e3, Law::audio10, bassB).on (way, withB), rheostat ("R18", "b.m", "0", 10e3, Law::audio10, middleB).on (way, withB),
    pot ("R20", "0", "b.v", "b.w", 1e6, Law::audio10, volumeB).on (way, withB), C ("C10", "b.w", "b.v", 120e-12).on (way, withB).on (bb, on),
    triode ("V2B", "12AX7", "b.q", "b.v", "b.c").on (way, withB), R ("R23", "X", "b.q", 100e3).on (way, withB), R ("R24", "b.c", "0", 1500.0).on (way, withB), C ("C12", "b.c", "0", 50e-6).on (way, withB),
    C ("C14", "b.q", "b.o", 0.1e-6).on (way, withB), R ("R26", "b.o", "0", 1e6).on (way, withB), R ("B.idle", "X", "0", 135e3).on (way, onlyA),

    R ("J5", "a.o", "out", 1.0).on (way, onlyA), R ("J7", "b.o", "out", 1.0).on (way, onlyB | cascade), R ("R27", "a.o", "out", 47e3).on (way, both), R ("R28", "b.o", "out", 47e3).on (way, both), R ("Rload", "out", "0", 1e6), R ("Rline", "out", "0", 10.1e3).on (into, two),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == bb + 1);

constexpr LaneData whole()
{
    return { { "amp.still-house", "Still House", "Alembic F-2B stereo tube preamp",
        "Both channels of the rack preamplifier, solved from the makers' own drawing (from serial number 143 on): two triodes and the tone network of a blackface Fender in each, jack 1 straight at the grid, jack 2 with 6 dB less, the Bright switch, and the plate of the second tube straight at the output. Channels chooses A, B, both together on the mono output, or A into B, which the data sheet proposes for distortion. The four triodes share one resistor of the supply, as drawn; with A into B it is held still. Checked against the data sheet: 6 mV for 1 V at a line input where it says 8, 150 V of swing, and three of its four curves of the tone controls within 3 dB; in the one with everything at 10 the hole lies lower than printed, 280 and not 440 Hz. There is no flat position, as the makers say. Ours: the high voltage (not printed), a pickup of 10k in front. The output is the bare plate with 40k behind it, so Plugged into (added) matters: a line input of 10k takes 12 dB and some of the lows. The two outputs as two sides of a stereo signal are left out. Level is added.",
        Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), {}, "out", "out", 6.25, true, 4, -10.3, -10.3 },
        shown, derive, { way } };
}
const LaneData kLane = whole();
} // namespace
const LaneData& stillHouse() { return kLane; }
} // namespace mr::amp::lane
