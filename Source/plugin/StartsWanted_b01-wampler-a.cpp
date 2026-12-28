#include "Starts.h"

// Settings to begin with for the drives of drive/registerWamplerA.cpp and the compressor of dynamics/CapstanPedal.cpp.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWamplerA()
{
    static const std::vector<Start> list {
        { "dynamics.capstan", "Clean pick, long note", "Half squeezed, half dry: the pick stays, the note does not fade", "guitar", { { "sustain", 5.0f }, { "tone", 3.0f }, { "attack", 3.0f }, { "blend", 6.0f } }, -6.2f, true, 0.0f },
        { "dynamics.capstan", "Country snap", "Hard squeeze that pops back between the notes, bright", "guitar", { { "sustain", 7.0f }, { "tone", 5.0f }, { "attack", 0.5f }, { "blend", 9.5f } }, -7.7f, false, 0.0f },
        { "dynamics.capstan", "Even low end", "Slow and low: every string of a bass equally heavy", "bass", { { "sustain", 3.5f }, { "tone", 1.0f }, { "attack", 6.0f }, { "blend", 7.0f } }, -5.4f, false, 0.0f },
        { "drive.bowline", "Twang with grit", "Mids back, a little gain: country leads on a bridge pickup", "guitar", { { "gain", 2.0f }, { "tone", 5.5f }, { "presence", 0.0f }, { "shape", 1.0f } }, -2.1f, true, 0.0f },
        { "drive.bowline", "Out in front", "Mids forward and more gain, for a solo over a band", "guitar", { { "gain", 6.0f }, { "tone", 6.0f }, { "presence", 1.0f }, { "shape", 2.0f } }, -5.0f, false, 2.0f },
        { "drive.halyard", "Round and vocal", "Smooth, some bass: single notes from the neck pickup", "guitar", { { "tone", 5.0f }, { "bass", 6.5f }, { "gain", 5.0f }, { "voice", 0.0f } }, -7.7f, true, 0.0f },
        { "drive.halyard", "Barely there", "Open, hardly any gain: a bigger clean that gives when you dig in", "guitar", { { "tone", 6.0f }, { "bass", 3.0f }, { "gain", 1.0f }, { "voice", 1.0f } }, -4.8f, false, 0.0f },
        { "drive.halyard", "Rough edges", "Crunch, lean bass: chords with bite", "guitar", { { "tone", 4.5f }, { "bass", 2.5f }, { "gain", 5.5f }, { "voice", 2.0f } }, -1.6f, false, 0.0f },
        { "drive.marlinspike", "Tight modern riffs", "Brutal voicing: palm mutes that stop at once", "guitar", { { "gain", 6.0f }, { "treble", 6.0f }, { "mid", 6.0f }, { "bass", 7.0f }, { "voicing", 1.0f }, { "boost", 0.0f } }, -2.8f, true, 0.0f },
        { "drive.marlinspike", "Dark hard rock", "Hard voicing, less gain: thick power chords", "guitar", { { "gain", 4.0f }, { "treble", 7.0f }, { "mid", 5.0f }, { "bass", 6.0f }, { "voicing", 0.0f }, { "boost", 0.0f } }, -1.1f, false, 0.0f },
        { "drive.marlinspike", "Wall of fuzz", "Boost on: long, wild notes that sing and tear", "guitar", { { "gain", 7.0f }, { "contour", 6.5f }, { "treble", 5.5f }, { "mid", 6.0f }, { "bass", 6.0f }, { "voicing", 1.0f }, { "boost", 1.0f } }, -3.5f, false, 1.0f },
        { "drive.bulwark", "Crunch that listens", "Standard and Even: cleans up from the guitar's volume", "guitar", { { "contour", 5.5f }, { "tone", 5.0f }, { "gain", 5.0f }, { "voice", 0.0f }, { "boost", 0.0f } }, -5.5f, true, 0.0f },
        { "drive.bulwark", "Heavy rhythm", "Boost on, a small dip in the mids", "guitar", { { "contour", 3.5f }, { "tone", 5.5f }, { "gain", 5.5f }, { "voice", 0.0f }, { "boost", 1.0f } }, -5.8f, false, 0.0f },
        { "drive.bulwark", "Cutting lead", "Boost and Bright, mids up, for humbuckers", "guitar", { { "contour", 8.0f }, { "tone", 3.5f }, { "gain", 7.5f }, { "voice", 1.0f }, { "boost", 1.0f } }, -10.3f, false, 2.0f },
        { "drive.carrick", "Smooth rhythm", "Channel 1 alone, half open: every string of a chord is heard", "guitar", { { "gain", 3.0f }, { "tone", 5.0f }, { "voice", 0.0f } }, -6.8f, true, 0.0f },
        { "drive.carrick", "Liquid fast lines", "Channel 1 pushes channel 2: even legato with a clear pick", "guitar", { { "channel2", 1.0f }, { "gain", 2.5f }, { "tone", 5.5f }, { "voice", 0.0f }, { "gain2", 4.5f }, { "tone2", 5.0f }, { "voice2", 0.0f } }, -5.6f, false, 2.0f },
        { "drive.carrick", "Open and airy", "Channel 2 alone, Natural: peaks come through", "guitar", { { "channel1", 0.0f }, { "channel2", 1.0f }, { "gain2", 3.0f }, { "tone2", 5.5f }, { "voice2", 1.0f } }, -2.7f, false, 0.0f },
    };
    return list;
}
