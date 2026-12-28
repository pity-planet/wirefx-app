// Marshall JMP-1, the valve preamplifier with a memory: OD1, OD2, Clean 1 and Clean 2, Bass Shift, the active tone controls with Presence, and both of its
// outputs, the straight one and the one with the makers' loudspeaker filter. From the makers' service drawings JMP1-61-04 issue 10 (2001): sheets 1
// (channels), 2 (supply), 3 (active tone) and 4 (output); ranges and names from the handbook of 2003, pages 3, 4, 6 and 7.
//
// Two tubes in a chain of operational amplifiers. What makes the four voices:
//
//   * The first amplifier. Overdrive: 6.5 times above 482 Hz, and with Bass Shift, 68 nF more at its foot, above 118 Hz. Clean 1: 3.1 times above 179 Hz;
//     Clean 2 puts 15k beside the 27k there: 6.8 times above 500 Hz.
//   * Overdrive: 196 times up to 7 kHz against plus and minus 15 V, then a bridge of rectifiers with a fifth diode through its middle straight at the grid of VB2A,
//     which has no capacitor at its cathode and 220k in its plate; a follower; 330k, and behind them an electronic switch that lives on plus and minus 5.6 V
//     and cannot let more pass. In OD1 all of it goes on over a plain divider, in OD2 through a tone network with fixed resistors, a Marshall one
//     whose dials stand still: 33k, 470 pF, twice 22 nF, 100k and 100k, 36k, 1.4k.
//   * Clean: two stages, and between them a fixed network of another make: 100k, 220 pF, 100 nF, 47 nF, 82k (Bass Shift: 17k) over 6.8k.
//   * Behind both: low pass at 156 Hz, band pass at 778 Hz, high pass at 2.3 kHz, and for the Presence the difference of two high passes, each of which is
//     taken off in front of an amplifier or added behind it. Then 5.7 times and less above 3.4 kHz for overdrive, 3.2 times for clean.
//   * The loudspeaker filter: a bump at 126 Hz from a coil made of an amplifier, treble lifted from 1.3 kHz, a high pass at 105 Hz, and five poles from 4 to 5 kHz.
// Ours: the high voltage behind the rectifier (320 V; the drawing prints none, its capacitors stand 350), the steps of the electronic volume controls
// (1.9 dB for a step of twenty, nothing at 0) and of the tone controls (a straight track of 10k), the curves of the diodes, what the protection of the
// electronic switch lets through (6.2 V). The effects mix is left out: nothing is plugged into the loop. The memory is that of the app.
#include "LaneAmp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
enum { channel, volume, gainDial, bass, middle, treble, presence, bassShift, output, outputLevel, level, shown, way = shown };
constexpr unsigned od1 = 1, od2 = 2, cl1 = 4, cl2 = 8, od = od1 | od2, cl = cl1 | cl2, in = 2, straight = 1, filtered = 2;

const Knob kKnobs[] = {
    { "channel", "Channel", Unit::choice, 0.0f, "OD1|OD2|Clean 1|Clean 2" }, { "volume", "Volume", Unit::none, 16.0f }, { "gain", "Gain", Unit::none, 11.0f },
    { "bass", "Bass", Unit::none, 1.0f }, { "middle", "Middle", Unit::none, 1.0f }, { "treble", "Treble", Unit::none, 3.0f }, { "presence", "Presence", Unit::none, 2.0f }, { "bassShift", "Bass Shift", Unit::choice, 0.0f, "Off|On" },
    { "output", "Output", Unit::choice, 0.0f, "Master|Speaker emulated" }, { "outputLevel", "Output Level", Unit::none, 5.0f }, { "level", "Level", Unit::decibel, 0.0f },
    { "_way", "", Unit::choice, 0.0f, "1|2|3|4" },
};
const float kRanges[shown][2] { {}, { 0.0f, 20.0f }, { 0.0f, 20.0f }, { -6.0f, 6.0f }, { -6.0f, 6.0f }, { -6.0f, 6.0f }, { -6.0f, 6.0f }, {}, {}, {}, {} };
void derive (const float* f, float* inner) { inner[0] = (float) std::clamp ((int) std::lround (f[channel]), 0, 3); }

constexpr double kRail = 13.5, kRectIs = 7.0e-9, kRectN = 5.42;              // of the amplifiers; three silicon rectifiers in a row
const Part kParts[] = {
    V ("HT", "B", 320.0), C ("PS.C15", "B", "0", 10e-6), R ("PS.R37", "B", "M", 5600.0), C ("PS.C14", "M", "0", 10e-6), R ("PS.R64", "M", "H", 47e3), C ("PS.C57", "H", "0", 10e-6),
    R ("PS.VB1", "H", "0", 113e3).on (way, od), R ("PS.VB2", "H", "0", 145e3).on (way, cl),            // the tube that is not played draws its current all the same
    R ("Rin", "in", "0", 10e6), R ("R187", "in", "i1", 10e3), C ("C120", "i1", "0", 100e-12), C ("C121", "i1", "i2", 100e-9), R ("R188", "i2", "0", 1e6),

    opamp ("IC34", "i2", "an", "a", -kRail, kRail), R ("R190", "a", "an", 82e3).on (way, od), C ("C122", "a", "an", 470e-12).on (way, od), R ("R189", "an", "ac", 15e3).on (way, od), C ("C119", "ac", "0", 22e-9).on (way, od), C ("C116", "ac", "0", 68e-9).on (way, od).on (bassShift, in),
    R ("R191", "a", "an", 56e3).on (way, cl), C ("C123", "a", "an", 100e-12).on (way, cl), R ("R192", "an", "ac", 27e3).on (way, cl), R ("R193", "an", "ac", 15e3).on (way, cl2), C ("C124", "ac", "0", 33e-9).on (way, cl),
    pot ("IC24B", "0", "g", "a", 50e3, Law::audio10, gainDial), gain ("IC19A", "g", "dr", 1.0),

    // Overdrive
    C ("C84", "dr", "b1", 47e-9).on (way, od), R ("R141", "b1", "0", 68e3).on (way, od), R ("R143", "b1", "bn", 5100.0).on (way, od), opamp ("IC19B", "0", "bn", "b", -kRail, kRail).on (way, od), R ("R142", "b", "bn", 1e6).on (way, od), C ("C85", "b", "bn", 22e-12).on (way, od),
    R ("R144", "b", "d0", 5600.0).on (way, od), C ("C86", "d0", "d", 220e-9).on (way, od), diode ("BR3+", "d", "0", kRectIs, kRectN).on (way, od), diode ("BR3-", "0", "d", kRectIs, kRectN).on (way, od), R ("R125", "d", "0", 1e6).on (way, od),
    triode ("VB2A", "12AX7", "e.p", "d", "e.k").on (way, od), R ("R126", "H", "e.p", 220e3).on (way, od), R ("R124", "e.k", "0", 2200.0).on (way, od), triode ("VB2B", "12AX7", "H", "e.p", "c.p").on (way, od), R ("R127", "c.p", "0", 100e3).on (way, od),
    C ("C51", "c.p", "h0", 47e-9).on (way, od), R ("R92", "h0", "h", 330e3).on (way, od), R ("R91", "h", "0", 680e3).on (way, od), clamp ("IC12", "h", "0", 6.2).on (way, od),
    R ("R122", "h", "ti", 680e3).on (way, od1), R ("R121", "ti", "0", 82e3).on (way, od1),
    C ("C55", "h", "w1", 470e-12).on (way, od2), R ("R99", "w1", "wt", 100e3).on (way, od2), R ("R100", "h", "w2", 33e3).on (way, od2), C ("C54", "w2", "w3", 22e-9).on (way, od2), C ("C53", "w2", "w4", 22e-9).on (way, od2), R ("R98", "w3", "wt", 100e3).on (way, od2), R ("R97", "w3", "w4", 36e3).on (way, od2), R ("R95", "w4", "0", 1406.6).on (way, od2),
    R ("R119", "wt", "ti", 220e3).on (way, od2), R ("R120", "ti", "0", 330e3).on (way, od2),

    // Clean
    C ("C64", "dr", "b1", 220e-9).on (way, cl), R ("R123", "b1", "d", 1e3).on (way, cl), R ("R65", "d", "0", 680e3).on (way, cl), triode ("VB1A", "12AX7", "e.p", "d", "e.k").on (way, cl), R ("R63", "H", "e.p", 100e3).on (way, cl), R ("R223", "e.k", "e.c", 1500.0).on (way, cl), R ("R66", "e.c", "0", 1500.0).on (way, cl), C ("C27", "e.c", "0", 2.2e-6).on (way, cl),
    R ("R81", "e.p", "w2", 100e3).on (way, cl), C ("C35", "e.p", "w1", 220e-12).on (way, cl), R ("R79", "w1", "wt", 132e3).on (way, cl), C ("C34", "w2", "w3", 100e-9).on (way, cl), C ("C33", "w2", "w4", 47e-9).on (way, cl), R ("R78", "w3", "wt", 82e3).on (way, cl), R ("R77", "w3", "w4", 82e3).on (way, cl), R ("R76", "w3", "w4", 22e3).on (way, cl).on (bassShift, in), R ("R75", "w4", "0", 6800.0).on (way, cl),
    R ("R101", "wt", "h", 680e3).on (way, cl), C ("C56", "wt", "h", 100e-12).on (way, cl), R ("R84", "h", "0", 1e6).on (way, cl), triode ("VB1B", "12AX7", "c.p", "h", "c.k").on (way, cl), R ("R82", "H", "c.p", 100e3).on (way, cl), R ("R83", "c.k", "0", 2700.0).on (way, cl), C ("C36", "c.k", "0", 2.2e-6).on (way, cl),
    C ("C52", "c.p", "h0", 47e-9).on (way, cl), R ("R94", "h0", "ti", 680e3).on (way, cl), R ("R93", "ti", "0", 82e3).on (way, cl),

    // The active tone controls: each filter is fed from the first amplifier, and its track goes from the input of that one (cut) to that of the second (boost)
    gain ("IC18", "ti", "s", 1.0), R ("R150", "s", "n1", 10e3), opamp ("IC22A", "0", "n1", "o", -kRail, kRail), R ("R152", "o", "n1", 10e3), C ("C94", "o", "n1", 47e-12), R ("R151", "o", "n2", 10e3), opamp ("IC22B", "0", "n2", "at", -kRail, kRail), R ("R173", "at", "n2", 10e3),
    C ("C104", "o", "x1", 220e-9), R ("R176", "x1", "0", 47e3), R ("R175", "x1", "x2", 4700.0), R ("R174", "x2", "x3", 10e3), C ("C102", "x3", "0", 100e-9), C ("C103", "x2", "xb", 220e-9), gain ("IC22C", "x3", "xb", 1.0), C ("C105", "xb", "x4", 2.2e-6), R ("R177", "x4", "xw", 2700.0), pot ("IC31B", "n1", "xw", "n2", 10e3, Law::linear, bass),
    R ("R157", "o", "y1", 10e3), C ("C96", "y1", "0", 47e-9), C ("C95", "y1", "y2", 10e-9), R ("R155", "y2", "0", 22e3), R ("R156", "y1", "ym", 6800.0), gain ("IC22D", "y2", "ym", 2.0), R ("R158", "ym", "yw", 6800.0), pot ("IC31A", "n1", "yw", "n2", 10e3, Law::linear, middle),
    C ("C98", "o", "t1", 10e-9), C ("C99", "t1", "t2", 4.7e-9), R ("R165", "t2", "0", 10e3), R ("R182", "t1", "tt", 10e3), gain ("IC23C", "t2", "tt", 1.0), R ("R181", "tt", "tw", 6800.0), pot ("IC32A", "n1", "tw", "n2", 10e3, Law::linear, treble),
    // The two amplifiers of the Presence give what is at the first capacitor less twice what is behind the others: written as that, they are cheaper
    C ("C106", "o", "p1", 4.7e-9), R ("R163", "p1", "p4", 10e3), C ("C107", "p1", "p2", 4.7e-9), R ("R159", "p2", "0", 10e3), C ("C97", "p2", "p3", 4.7e-9), R ("R160", "p3", "0", 10e3), R ("R162", "p3", "p5", 10e3), R ("R161", "p5", "0", 10e3), gain ("IC23A", "p5", "p4", 1.0), gain ("IC23B.a", "p1", "pa", 2.0), gain ("IC23B.b", "p5", "pb", -4.0), R ("R178a", "pa", "pw", 13.6e3), R ("R178b", "pb", "pw", 13.6e3), pot ("IC32B", "n1", "pw", "n2", 10e3, Law::linear, presence),

    C ("C80", "at", "v1", 100e-9), R ("R140", "v1", "0", 100e3), opamp ("IC17", "v1", "vn", "vo", -kRail, kRail), R ("R137", "vo", "vn", 47e3).on (way, od), C ("C78", "vo", "vn", 1e-9).on (way, od), R ("R136", "vn", "vc", 10e3).on (way, od), C ("C77", "vc", "0", 2.2e-6).on (way, od),
    R ("R138", "vo", "vn", 33e3).on (way, cl), C ("C79", "vo", "vn", 100e-12).on (way, cl), R ("R139", "vn", "vc", 15e3).on (way, cl), C ("C81", "vc", "0", 10e-6).on (way, cl), pot ("IC24A", "0", "v2", "vo", 50e3, Law::audio10, volume), gain ("IC33A", "v2", "mx", -0.712),

    pot ("RV1", "0", "lv", "mx", 10e3, Law::linear, outputLevel), opamp ("IC2A", "lv", "ln", "mo", -kRail, kRail).on (output, straight), R ("R22", "mo", "ln", 10e3).on (output, straight), C ("C9", "mo", "ln", 470e-12).on (output, straight), R ("R21", "ln", "0", 4700.0).on (output, straight), R ("R19", "mo", "out", 470.0).on (output, straight), R ("Rload", "out", "0", 47e3),
    C ("C60", "mx", "z0", 220e-9).on (output, filtered), R ("R113", "z0", "0", 47e3).on (output, filtered), opamp ("IC11A", "z0", "zn", "z1", -kRail, kRail).on (output, filtered), R ("R115", "z1", "zn", 56e3).on (output, filtered), C ("C61", "z1", "zn", 100e-12).on (output, filtered), C ("C68", "zn", "z2", 2.2e-9).on (output, filtered), R ("R114", "z2", "0", 56e3).on (output, filtered),
    C ("C69", "zn", "z3", 10e-9).on (output, filtered), R ("R129", "z3", "z4", 27e3).on (output, filtered), R ("R128", "z4", "0", 27e3).on (output, filtered), C ("C67", "z4", "z5", 220e-9).on (output, filtered), gain ("IC11B", "z3", "z5", 1.0).on (output, filtered),
    C ("C46", "z1", "z6", 47e-9).on (output, filtered), C ("C47", "z6", "z7", 47e-9).on (output, filtered), R ("R88", "z7", "0", 47e3).on (output, filtered), R ("R87", "z6", "z8", 22e3).on (output, filtered), gain ("IC9B", "z7", "z8", 1.0).on (output, filtered),
    R ("R69", "z8", "za", 22e3).on (output, filtered), R ("R70", "za", "zb", 18e3).on (output, filtered), C ("C30", "zb", "0", 1.5e-9).on (output, filtered), C ("C29", "za", "zc", 2.2e-9).on (output, filtered), gain ("IC9A", "zb", "zc", 1.0).on (output, filtered),
    R ("R68", "zc", "zd", 3900.0).on (output, filtered), C ("C45", "zd", "0", 10e-9).on (output, filtered), R ("R67", "zd", "ze", 22e3).on (output, filtered), R ("R47", "ze", "zf", 22e3).on (output, filtered), C ("C4", "zf", "0", 470e-12).on (output, filtered), C ("C3", "ze", "zg", 4.7e-9).on (output, filtered), gain ("IC3A", "zf", "zg", 1.0).on (output, filtered), R ("R14", "zg", "out", 470.0).on (output, filtered),
};
static_assert (sizeof kKnobs / sizeof kKnobs[0] == way + 1);

constexpr LaneData whole()
{
    LaneData d { { "amp.rack-four", "Rack Four", "Marshall JMP-1 Valve MIDI Preamp",
        "The four voices of the rack preamplifier, Bass Shift, the active tone controls with Presence and both outputs, the straight one and the one with the makers' loudspeaker filter, solved from their service drawings: the operational amplifiers with their supply, the bridge rectifier in front of the first tube of the overdrive, both tubes, the electronic switch behind them that passes no more than its own supply. Volume and Gain go from 0 to 20 and the tone controls from -6 to +6 as on the display, without its steps. Not on the drawings, and ours: the high voltage (320 V behind the rectifier), what a step of the electronic volume and tone controls does, the curves of the diodes. The effects mix is left out, nothing is plugged into the loop; no power section, as in the original: use one behind it, or Speaker emulated. Level is added.",
        Method::circuit, kKnobs, (int) (sizeof kKnobs / sizeof kKnobs[0]), kParts, (int) (sizeof kParts / sizeof kParts[0]), { "B", 900.0 }, "out", "out", 6.25, false, 4, -4.0, -4.0 },
        shown, derive, { way } };
    d.ranges = kRanges; return d;
}
const LaneData kLane = whole();
} // namespace
const LaneData& rackFour() { return kLane; }
} // namespace mr::amp::lane
