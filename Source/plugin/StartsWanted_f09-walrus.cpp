#include "Starts.h"

// Settings to begin with for two reverbs, an overdrive and a modulation machine of one maker: reverb/TidalRooms.cpp, reverb/TwentyCorners.cpp,
// drive/SextantDrive.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWalrus()
{
    static const std::vector<Start> list {
        { "reverb.tidal-rooms", "Hall behind the band", "Hall of medium size, dark enough to stay behind the playing", "guitar", { { "program", 1.0f }, { "decay", 4.2f }, { "mix", 66.0f }, { "rate", 3.5f }, { "depth", 3.0f }, { "lo", 4.5f }, { "high", 5.0f }, { "x", 5.0f }, { "predelay", 18.0f } }, 0.7f, true, 0.0f },
        { "reverb.tidal-rooms", "Swelling cavern", "BFR with Swell: chords rise out of nothing and hang", "guitar", { { "program", 3.0f }, { "decay", 5.5f }, { "swell", 2.2f }, { "mix", 74.0f }, { "rate", 3.0f }, { "depth", 4.5f }, { "lo", 5.0f }, { "high", 5.5f }, { "x", 8.5f } }, 7.1f, false, 0.0f },
        { "reverb.tidal-rooms", "Splinters above", "RFRCT: small pieces of the playing flicker over a soft tail", "guitar", { { "program", 4.0f }, { "decay", 4.8f }, { "mix", 72.0f }, { "rate", 5.0f }, { "depth", 5.0f }, { "lo", 4.5f }, { "high", 5.5f }, { "x", 6.5f } }, 0.2f, false, 0.0f },
        { "reverb.twenty-corners", "Hall with a shine", "Hall, with a little of the octave above fed into it", "guitar", { { "mode", 0.0f }, { "dry", 10.0f }, { "time", 5.0f }, { "diminish", 7.5f }, { "tweak", 4.0f }, { "mix", 26.0f }, { "signal", 8.0f }, { "down", 0.0f }, { "up", 2.5f } }, -0.6f, true, 0.0f },
        { "reverb.twenty-corners", "Climbing choir", "Shimmer: every round goes an octave higher", "guitar", { { "mode", 2.0f }, { "dry", 10.0f }, { "time", 6.0f }, { "diminish", 6.5f }, { "tweak", 8.0f }, { "mix", 34.0f }, { "signal", 5.0f }, { "down", 1.5f }, { "up", 6.0f } }, -1.0f, false, 0.0f },
        { "reverb.twenty-corners", "Chords from behind", "Reverse: half a second runs backwards into a dark tail", "guitar", { { "mode", 1.0f }, { "dry", 10.0f }, { "time", 6.0f }, { "diminish", 5.0f }, { "tweak", 4.5f }, { "mix", 40.0f }, { "signal", 9.0f }, { "down", 0.0f }, { "up", 0.0f } }, -2.3f, false, 0.0f },
        { "drive.sextant", "Always on", "Mode 1, Gain low: a push in the middle, every note stays clear", "guitar", { { "volume", 7.0f }, { "tone", 6.0f }, { "gain", 2.5f }, { "mode", 0.0f }, { "mid-on", 0.0f } }, -5.6f, true, 0.0f },
        { "drive.sextant", "Solo with a voice", "Uneven silicon and a lift at 800 Hz", "guitar", { { "volume", 6.0f }, { "tone", 6.0f }, { "gain", 6.5f }, { "mode", 3.0f }, { "mid", 7.0f }, { "freq", 5.5f }, { "mid-on", 1.0f } }, -8.6f, false, 0.0f },
        { "drive.sextant", "Thick rhythm", "Germanium with more bass, the middle taken back a little", "guitar", { { "volume", 7.0f }, { "tone", 6.5f }, { "gain", 7.0f }, { "mode", 1.0f }, { "mid", 4.0f }, { "freq", 4.0f }, { "mid-on", 1.0f } }, -6.7f, false, 0.0f },
        { "modulation.six-currents", "Three wide voices", "The tri-chorus, slow, with a clear edge", "guitar", { { "program", 0.0f }, { "type", 2.0f }, { "rate", 0.55f }, { "depth", 5.5f }, { "tone", 7.5f }, { "x", 5.0f }, { "lofi", 0.0f } }, -0.4f, true, 0.0f },
        { "modulation.six-currents", "Record from the attic", "Vinyl vibrato at 33, with crackle and narrow speakers", "guitar", { { "program", 3.0f }, { "type", 1.0f }, { "rate", 0.2f }, { "depth", 4.0f }, { "tone", 6.0f }, { "x", 2.0f }, { "lofi", 7.0f }, { "age", 3.0f }, { "noise", 4.0f }, { "warble", 3.0f }, { "drive", 2.0f } }, -1.3f, false, 0.0f },
        { "modulation.six-currents", "Bass in slow motion", "Two-stage phaser, slow and shallow: the lows stay", "bass", { { "program", 1.0f }, { "type", 0.0f }, { "rate", 0.3f }, { "depth", 4.5f }, { "tone", 6.0f }, { "x", 2.5f }, { "lofi", 0.0f } }, 0.2f, false, 0.0f },
    };
    return list;
}
