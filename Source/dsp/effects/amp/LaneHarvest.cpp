// Demeter VTBP-201S tube bass preamplifier: two inputs, Volume with Bright, Treble, Middle, Bass with its two turnovers, Presence with its two, and
// both kinds of output, the jack and the studio output behind a Jensen transformer, taken behind or in front of the tone controls.
//
// No drawing of it is public. What is: the order of the stages, from a review of an opened one (Sound on Stage, August 1997), and the makers' own list: two double triodes, four
// stages: V1A in front of a passive ladder of the Fender kind, V1B a cathode follower that feeds the effects loop, V2A with Volume in front of it and the Presence around
// it, V2B a second follower for the jacks and the transformer; high voltage regulated by one transistor, about 340 V in front of it; 1M and 124k at the inputs, half the voltage at
// the lower one; Treble 6 dB both ways at 4 kHz, Middle 6 dB at 500 Hz, Bass 9 dB at 60 or 120 Hz, each with the others in the middle; Presence up to 12 dB from 2 or from 4 kHz, 6 dB per
// octave and active; Bright up to 6 dB per octave from 2 kHz, most of it in the middle of the Volume. Studio output: Jensen JT-DB-E, 12 to 1, 22 dBu at 20 Hz.
//
// The values are ours, 47k of a power amplifier behind the jack among them, chosen so that these figures come out, and it is solved as a circuit with them. What makes it itself: the ladder is as even as such a one
// gets, within 4 dB from 40 Hz to 15 kHz in the middle (a blackface one has 100k and a hole at 400 Hz), and its Bass moves by an octave with a capacitor at the Middle; a follower stands behind it, so that Volume neither loads it nor hangs on it; Presence is the
// cathode of V2A, 5.3k that a dial bypasses above 2 or 4 kHz: without its capacitor a 12AX7 with 100k has just 12 dB less gain. So Presence takes the feedback away and the treble gets rougher with it, not only
// louder. Both outputs are followers: they push harder than they pull. The transformer takes the lows as they come up to 22 dBu, then its core gives way below 40 Hz.
#include "LaneAmp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { input, volume, bright, treble, middle, bass, bassEq, presence, presenceEq, output, level, shown };
constexpr unsigned high = 1, low = 2, on = 2, sixty = 1, more = 2, jack = 1, studio = 2, flat = 4;

const Knob kKnobs[] = {
    { "input", "Input", Unit::choice, 0.0f, "High|Low" }, { "volume", "Volume", Unit::none, 5.0f }, { "bright", "Bright", Unit::choice, 0.0f, "Off|On" }, { "treble", "Treble", Unit::none, 5.0f }, { "middle", "Middle", Unit::none, 5.0f }, { "bass", "Bass", Unit::none, 5.0f }, { "bassEq", "Bass EQ", Unit::choice, 0.0f, "60 Hz|120 Hz" },
    { "presence", "Presence", Unit::none, 0.0f }, { "presenceEq", "Presence EQ", Unit::choice, 0.0f, "2 kHz|4 kHz" }, { "output", "Output", Unit::choice, 0.0f, "Main|Studio, EQ|Studio, flat" }, { "level", "Level", Unit::decibel, 0.0f },
};
const Part kParts[] = {
    V ("Regulator", "H", 300.0),
    R ("Rpickup", "in", "j", 10e3), R ("Jhigh", "j", "g1", 1.0).on (input, high), R ("R1", "j", "g1", 62e3).on (input, low), R ("R2", "g1", "0", 62e3).on (input, low), R ("R3", "g1", "0", 1e6),
    triode ("V1A", "12AX7", "p1", "g1", "k1"), R ("R4", "H", "p1", 100e3), R ("R5", "k1", "0", 1500.0), C ("C1", "k1", "0", 22e-6),
    C ("C2", "p1", "t1", 1.2e-9), R ("R6", "p1", "x", 68e3), C ("C3", "x", "t2", 33e-9), C ("C5", "x", "t3", 22e-9).on (bassEq, sixty), C ("C4", "x", "t3", 6.8e-9).on (bassEq, more), R ("R17", "t4", "0", 330.0),
    pot ("Treble", "t2", "w", "t1", 100e3, Law::audio30, treble), rheostat ("Bass", "t2", "t3", 250e3, Law::audio10, bass), rheostat ("Middle", "t3", "t4", 50e3, Law::audio20, middle),
    C ("C6", "w", "g2", 22e-9), R ("R7", "g2", "k2b", 1e6), triode ("V1B", "12AX7", "H", "g2", "k2"), R ("R8", "k2", "k2b", 1500.0), R ("R9", "k2b", "0", 47e3),
    C ("C7", "k2", "v1", 1e-6), pot ("Volume", "0", "g3", "v1", 250e3, Law::audio10, volume), C ("C8", "v1", "g3", 330e-12).on (bright, on),
    triode ("V2A", "12AX7", "p3", "g3", "k3"), R ("R10", "H", "p3", 100e3), R ("R11", "k3", "0", 6800.0),
    pot ("Presence", "0", "pw", "k3", 25e3, Law::reverse15, presence), C ("C9", "pw", "0", 15e-9).on (presenceEq, 1), C ("C10", "pw", "0", 7.5e-9).on (presenceEq, 2),
    C ("C13", "p3", "g4", 22e-9), R ("R15", "g4", "k4b", 1e6), triode ("V2B", "12AX7", "H", "g4", "k4"), R ("R16", "k4", "k4b", 1500.0), R ("R12", "k4b", "0", 47e3), C ("C11", "k4", "m", 2.2e-6), R ("R13", "m", "0", 220e3),
    R ("S1", "m", "out", 1.0).on (output, jack), R ("Rload", "out", "0", 47e3),
    C ("C12", "p1", "f", 1e-6).on (output, flat), R ("S2", "m", "tp", 1.0).on (output, studio), R ("S3", "f", "tp", 1.0).on (output, flat),
    transformerSingle ("OT", "tp", "tn", "s", 12.0, 1500.0, 0.4, 2400.0), R ("R14", "tn", "0", 1.0), R ("Rmic", "s", "0", 1500.0), gain ("Trim", "s", "sg", 12.0), R ("S4", "sg", "out", 1.0).on (output, studio | flat),
};

constexpr LaneData whole()
{
    LaneData d { { "amp.harvest-bass", "Harvest Bass", "Demeter VTBP-201S tube bass preamp",
        "A model of our own from what is published, solved as a circuit: no drawing of the original is. Known are the order of the four stages, the inputs, the reach of every dial and the transformer of the studio output; the values that make them come out are ours. High and Low input, Volume with Bright, Treble and Middle 6 dB both ways, Bass 9 dB with its turnover at 60 or 120 Hz, Presence up to 12 dB from 2 or 4 kHz, which takes the feedback away from the third stage and so makes the treble rougher too. Output chooses the jack, or the studio output behind its transformer, behind the tone controls or in front of them; what the transformer steps down is given back. Left out: Mute, tuner output and the effects loop, nothing is plugged into it. Level is added.",
        Method::behavioural, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), {}, "out", "out", 6.25, true, 4, -8.5, -8.5 }, shown };
    d.core = 0.0115; return d;
}
const LaneData kLane = whole();
} // namespace
const LaneData& harvestBass() { return kLane; }
} // namespace mr::amp::lane
