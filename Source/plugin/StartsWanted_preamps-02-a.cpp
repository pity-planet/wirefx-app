#include "Starts.h"

// Settings to begin with for the bass preamplifiers and direct boxes of amp/LaneTwoBoosts.cpp, LaneStill.cpp, LaneHarvest.cpp, LaneSixCurves.cpp and
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedPreamps02A()
{
    static const std::vector<Start> list {
        { "amp.two-boosts", "Always on, both a little", "A passive bass that sounds active: full and clear", "bass", { { "volume", 10.0f }, { "treble", 2.0f }, { "bass", 2.5f } }, -0.1f, true, 0.0f },
        { "amp.two-boosts", "Slap, both ends up", "Bass and Treble near the middle: thumb and pop", "bass", { { "volume", 10.0f }, { "treble", 4.5f }, { "bass", 4.5f } }, -3.4f, false, 0.0f },
        { "amp.two-boosts", "Old strings, new top", "Treble only, for flat or worn strings", "bass", { { "volume", 10.0f }, { "treble", 5.0f }, { "bass", 0.5f } }, 2.5f, false, 0.0f },
        { "amp.still-house", "Round, clear, close", "Channel A, middle up: fingers and flat strings", "bass", { { "route", 0.0f }, { "volumeA", 4.5f }, { "bassA", 3.0f }, { "middleA", 7.0f }, { "trebleA", 4.0f } }, 2.3f, true, 0.0f },
        { "amp.still-house", "Deep and glassy", "Middle down, bass and treble up: wide and scooped", "bass", { { "route", 0.0f }, { "volumeA", 4.5f }, { "bassA", 5.0f }, { "middleA", 3.0f }, { "trebleA", 6.0f }, { "brightA", 1.0f } }, -1.5f, false, 0.0f },
        { "amp.still-house", "A into B, growl", "Four stages in a row: picks and long notes", "bass", { { "route", 3.0f }, { "volumeA", 5.0f }, { "bassA", 1.5f }, { "middleA", 9.0f }, { "trebleA", 4.0f }, { "volumeB", 3.0f }, { "bassB", 3.0f }, { "middleB", 8.0f }, { "trebleB", 3.0f } }, -14.6f, false, 0.0f },
        { "amp.harvest-bass", "Even and warm", "All dials in the middle: a tube under any bass", "bass", { { "volume", 5.0f }, { "treble", 5.0f }, { "middle", 5.0f }, { "bass", 5.0f }, { "presence", 0.0f } }, -0.2f, true, 0.0f },
        { "amp.harvest-bass", "Flat strings, dark", "Treble far back, Bass from 120 Hz: a round floor", "bass", { { "volume", 5.0f }, { "treble", 1.0f }, { "middle", 5.5f }, { "bass", 6.5f }, { "bassEq", 1.0f }, { "presence", 0.0f } }, -4.8f, false, 0.0f },
        { "amp.harvest-bass", "Slap with Presence", "Bass at 60 Hz, Presence from 4 kHz: tight and bright", "bass", { { "volume", 5.0f }, { "treble", 5.5f }, { "middle", 3.5f }, { "bass", 6.5f }, { "presence", 6.0f }, { "presenceEq", 1.0f } }, -1.8f, false, 0.0f },
        { "amp.six-curves", "Curve 3, for everything", "A soft scoop, clean to the last note", "bass", { { "boost", 2.0f }, { "tone", 1.0f }, { "curve", 2.0f } }, 0.6f, true, 0.0f },
        { "amp.six-curves", "Curve 2, slap", "The deep hole at 700 Hz: all thumb and click", "bass", { { "boost", 3.0f }, { "tone", 1.0f }, { "curve", 1.0f } }, -0.9f, false, 0.0f },
        { "amp.six-curves", "Straight and dark", "No curve, High cut at 1.8 kHz: soul and reggae", "bass", { { "boost", 2.0f }, { "tone", 0.0f }, { "highCut", 1.0f } }, -1.5f, false, 0.0f },
    };
    return list;
}
