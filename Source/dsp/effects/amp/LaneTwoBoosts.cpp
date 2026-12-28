// Sadowsky Outboard Bass Preamp / DI (SBP-1; the same electronics as in the basses and in the SBP-2): Volume, Treble, Bass, both tone controls boost only.
// From the board as players have traced it (two drawings of 2013 and 2014 and one circuit diagram that agree) and from the makers' manual, pages 1 to 4:
// 18 dB at 40 Hz and at 4 kHz, 12 kohm at the jack, 870k to 1 Mohm at the input, 0.1 % at 1 kHz, 9 V.
//
// Two field effect transistors, 2N5457, on nine volts, and between them the oldest tone network of Fender with everything ten times smaller and the
// capacitors ten times larger: 10k, 2.5 nF, 1 uF, 0.47 uF, two pots of 25k, and 750 ohm where a Middle control would be. With both dials at 0 only these 750 ohm are left and
// the response is flat, 23 dB down; that is why the dials can only lift, by up to as much as the network takes away. No operational amplifier and no feedback: how
// much it bends a note grows with the note and with the lift, and the second stage meets its nine volts first, sooner upwards than downwards. The bias of both gates comes from one divider.
//
// Ours: the transistors (3 mA, -2 V; they scatter widely), the place and size of the Volume (A100K behind the output; one of the drawings has it in front, but then the input would
// not have the 870k of the manual), a pickup of 10k in front, 1M behind. The two 12 V Zeners across the output never see 12 V and are left out; so are Mute, tuner output and ground lift.
#include "LaneAmp.h"

namespace mr::amp::lane
{
namespace
{
enum { volume, treble, bass, level, shown };
const Knob kKnobs[] = {
    { "volume", "Volume", Unit::none, 10.0f }, { "treble", "Treble", Unit::none, 2.0f }, { "bass", "Bass", Unit::none, 2.5f }, { "level", "Level", Unit::decibel, 0.0f },
};
constexpr double kAmps = 3.0e-3, kShut = -2.0;                               // 2N5457: 1 to 5 mA, -0.5 to -6 V
const Part kParts[] = {
    V ("Battery", "V", 9.0), R ("R1", "V", "bb", 100e3), R ("R2", "bb", "0", 10e3), C ("C1", "bb", "0", 100e-6),
    R ("Rpickup", "in", "j", 10e3), C ("C2", "j", "g1", 100e-9), R ("R3", "bb", "g1", 1e6),
    jfet ("Q1", "d1", "g1", "s1", kAmps, kShut), R ("R4", "V", "d1", 10e3), R ("R5", "s1", "0", 5e3), C ("C3", "s1", "0", 50e-6),
    C ("C4", "d1", "t1", 2.5e-9), R ("R6", "d1", "x", 10e3), C ("C5", "x", "t2", 1e-6), C ("C6", "x", "t3", 470e-9),
    pot ("Treble", "t2", "w", "t1", 25e3, Law::audio10, treble), rheostat ("Bass", "t2", "t3", 25e3, Law::audio10, bass), R ("R7", "t3", "0", 750.0),
    C ("C7", "w", "g2", 100e-9), R ("R8", "bb", "g2", 1e6), C ("C8", "g2", "0", 300e-12),
    jfet ("Q2", "d2", "g2", "s2", kAmps, kShut), R ("R9", "V", "d2", 10e3), R ("R10", "s2", "0", 5e3), C ("C9", "s2", "0", 50e-6),
    C ("C10", "d2", "o1", 5e-6), R ("R11", "o1", "o2", 1e3), R ("R12", "o2", "0", 100e3), pot ("Volume", "0", "out", "o2", 100e3, Law::audio10, volume), R ("Rload", "out", "0", 1e6),
};

constexpr LaneData whole()
{
    return { { "amp.two-boosts", "Two Boosts", "Sadowsky Outboard Bass Preamp DI",
        "The preamplifier of the basses in a box, solved from the board as players have traced it: two field effect transistors on nine volts with a passive tone network between them that can only lift. Bass and Treble are flat at 0 and give up to 18 dB at 40 Hz and at 4 kHz, as the manual says; Volume belongs at 10. Hot strings and much Bass together bring the second transistor to the end of its nine volts, as in the original. Ours: the currents of the transistors, the place of the Volume behind them, a pickup of 10k in front. The balanced output has the same sound and is not chosen separately; Mute, tuner output and ground lift are left out. Level is added.",
        Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), {}, "out", "out", 1.0, true, 4, -7.1, -7.1 }, shown };
}
const LaneData kLane = whole();
} // namespace
const LaneData& twoBoosts() { return kLane; }
} // namespace mr::amp::lane
