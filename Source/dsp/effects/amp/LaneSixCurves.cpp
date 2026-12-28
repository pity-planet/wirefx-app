// Avalon U5, the high-voltage class A direct box: Boost in eleven steps, the bank of six Tone curves with its switch, and High cut. From the makers' manual of 2002, all four pages:
// +2 to +32 dB in steps of 3 dB, 3 Mohm, +24 dBu at most into it and +28 dBu out of it, 0.05 % at +10 dB, 2 Hz to 500 kHz, High cut 3 dB down at 1.8 kHz, and a drawing of each of the six
// curves (page 3). The page of the makers on the net gives 8 kHz for the High cut of the present one: both are here.
//
// No drawing of the circuit is public. From players who opened one: rails of plus and minus 32 V, every stage built like a small class A power amplifier with one transistor in front
// and a servo that keeps the steady voltage away, the passive bank between the first stage and the second.
//
// What makes it itself is therefore solved in that order: a stage whose gain is a switched resistor and which ends at its rails; behind it one of six passive networks, each with the
// parts that draw the curve of the manual (RC ladders for 1 and 3, a twin T for the hole of 2, a coil for the narrow dip of 4, one capacitor for 5 and 6; within 1 dB of the drawing where it can be read); then
// the balanced output with 28 dBu. So Boost can be driven into the first stage or into the last, and the bank stands between them: at +32 dB a hot bass clips in front of the hole of curve 2, not
// behind it. Ours: the parts, the order of the high cut (in front of the last stage), that the lower rail is met a little sooner than the upper one (one transistor in front), a pickup of 10k.
// Below the rails it is straight: the 0.05 % of the manual are not modelled.
// The loudspeaker input, Active to thru and the headphone output lead to other places and are left out.
#include "LaneAmp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { boost, tone, curve, highCut, level, shown, way = shown };
constexpr unsigned past = 1, first = 2, second = 4, third = 8, fourth = 16, fifth = 32, sixth = 64, open = 1, low = 2, high = 4;

const Knob kKnobs[] = {
    { "boost", "Boost", Unit::choice, 2.0f, "+2 dB|+5 dB|+8 dB|+11 dB|+14 dB|+17 dB|+20 dB|+23 dB|+26 dB|+29 dB|+32 dB" },
    { "tone", "Tone switch", Unit::choice, 1.0f, "Off|On" }, { "curve", "Tone", Unit::choice, 2.0f, "1|2|3|4|5|6" }, { "highCut", "High cut", Unit::choice, 0.0f, "Off|1.8 kHz (manual)|8 kHz (later)" },
    { "level", "Level", Unit::decibel, 0.0f },
    { "_way", "", Unit::choice, 3.0f, "0|1|2|3|4|5|6" },
};
void derive (const float* f, float* inner) { inner[0] = f[tone] > 0.5f ? 1.0f + (float) std::clamp ((int) std::lround (f[curve]), 0, 5) : 0.0f; }

// 47k over the foot: 0 to 30 dB in the first stage, 2 dB more in the last
constexpr double kFeet[] { 0.0, 47e3 / 0.4125, 47e3 / 0.9953, 47e3 / 1.8184, 47e3 / 2.9811, 47e3 / 4.6234, 47e3 / 6.9433, 47e3 / 10.220, 47e3 / 14.849, 47e3 / 21.387, 47e3 / 30.623 };
#define FOOT(n) R ("Foot" #n, "n1", "0", kFeet[n]).on (boost, 1u << n)

const Part kParts[] = {
    R ("Rpickup", "in", "j", 10e3), C ("C1", "j", "g", 100e-9), R ("R1", "g", "0", 3e6), opamp ("A1", "g", "n1", "a", -29.0, 30.0), R ("R2", "a", "n1", 47e3), C ("C2", "a", "n1", 6.8e-12),
    FOOT (1), FOOT (2), FOOT (3), FOOT (4), FOOT (5), FOOT (6), FOOT (7), FOOT (8), FOOT (9), FOOT (10),

    R ("Past", "a", "f", 100.0).on (way, past),
    R ("1.R1", "a", "p", 27e3).on (way, first), C ("1.C1", "a", "p", 1.5e-9).on (way, first), R ("1.R2", "p", "q", 15e3).on (way, first), C ("1.C2", "q", "0", 56e-9).on (way, first), C ("1.C3", "p", "f", 10e-9).on (way, first),
    R ("2.R1", "a", "q", 15e3).on (way, second), R ("2.R2", "q", "p", 15e3).on (way, second), C ("2.C1", "q", "0", 8.2e-9).on (way, second), C ("2.C2", "a", "r", 27e-9).on (way, second), C ("2.C3", "r", "p", 27e-9).on (way, second), R ("2.R3", "r", "0", 2700.0).on (way, second), C ("2.C4", "p", "f", 27e-9).on (way, second),
    R ("3.R1", "a", "p", 4700.0).on (way, third), C ("3.C1", "a", "p", 6.8e-9).on (way, third), R ("3.R2", "p", "q", 5600.0).on (way, third), C ("3.C2", "q", "0", 100e-9).on (way, third), C ("3.C3", "p", "f", 12e-9).on (way, third),
    R ("4.R1", "a", "p", 10e3).on (way, fourth), R ("4.R2", "p", "q", 8200.0).on (way, fourth), C ("4.C2", "q", "r", 3.3e-9).on (way, fourth), L ("4.L", "r", "0", 0.33, 150.0).on (way, fourth), C ("4.C3", "p", "f", 10e-9).on (way, fourth),
    C ("5.C", "a", "f", 680e-12).on (way, fifth | sixth), C ("6.C", "h", "0", 1.4e-9).on (way, sixth),
    R ("R3", "f", "0", 1e6),

    gain ("A2", "f", "b", 1.0), R ("R4", "b", "h", 10e3), C ("C3", "h", "0", 8.8e-9).on (highCut, low), C ("C4", "h", "0", 2e-9).on (highCut, high), C ("C5", "h", "0", 30e-12),
    opamp ("A3", "h", "n3", "o", -26.6, 27.6), R ("R5", "o", "n3", 10e3), R ("R6", "n3", "0", 38.6e3), R ("R7", "o", "out", 100.0), R ("Rload", "out", "0", 10e3),
};
#undef FOOT

constexpr LaneData whole()
{
    return { { "amp.six-curves", "Six Curves", "Avalon U5 direct box",
        "The high-voltage direct box, built from its manual: Boost from +2 to +32 dB in steps of 3 dB, the six Tone curves as its page 3 draws them, each a passive network of its own between the first stage and the last, their switch, and High cut at 1.8 kHz as in the manual or at 8 kHz as on the present page of the makers. The first stage ends at its rails near 30 V, the balanced output at 28 dBu. No drawing of the circuit is public: the order of the stages comes from players who opened one, the parts are ours, and below its rails it is straight (the manual has 0.05 % at +10 dB). The page prints the curves small, so they are read to about 1 dB. The loudspeaker input, Active to thru, the headphones and ground lift are left out. Level is added.",
        Method::behavioural, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), {}, "out", "out", 6.25, true, 4, 8.9, 8.9 }, shown, derive };
}
const LaneData kLane = whole();
} // namespace
const LaneData& sixCurves() { return kLane; }
} // namespace mr::amp::lane
