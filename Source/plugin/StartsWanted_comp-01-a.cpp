#include "Starts.h"

// Settings to begin with for the compressors of dynamics/DeepRiver.cpp, FourRungs.cpp, PartedStrings.cpp, and
// BroadCrossing.cpp. Three follow what the manuals suggest. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedComp01A()
{
    static const std::vector<Start> list {
        { "dynamics.deep-river", "Fingers, both worlds", "Squeezed sound beside the plain bass: long notes, live touch", "bass", { { "dry", 5.0f }, { "out", 5.0f }, { "in", 7.0f }, { "ratio", 7.0f }, { "times", 3.0f }, { "hpf", 0.0f } }, -3.1f, true, 0.0f },
        { "dynamics.deep-river", "Slap, fat below", "Slow to grip, quick to let go, low strings left alone", "bass", { { "dry", 0.0f }, { "out", 6.0f }, { "in", 3.5f }, { "ratio", 0.5f }, { "times", 9.0f }, { "hpf", 9.0f } }, -10.8f, false, 0.0f },
        { "dynamics.four-rungs", "Studio on the floor", "4 to 1, times in the middle: three to seven dB on loud notes", "bass", { { "output", 6.0f }, { "release", 5.0f }, { "attack", 5.0f }, { "input", 4.4f }, { "ratio", 0.0f } }, 0.9f, true, 0.0f },
        { "dynamics.four-rungs", "Squashed and long", "Quick to grip, slow to let go, driven hard: notes that hang", "bass", { { "output", 6.0f }, { "release", 3.0f }, { "attack", 9.0f }, { "input", 8.5f }, { "ratio", 2.0f } }, -0.4f, false, 0.0f },
        { "dynamics.parted-strings", "Even and warm", "One compressor for all strings, a moderate setting", "bass", { { "amount", 3.5f }, { "gain", 7.5f }, { "mode", 0.0f }, { "input", 1.0f } }, 1.1f, true, 0.0f },
        { "dynamics.parted-strings", "Tight in two bands", "Lows and highs held apart, far up: slap and fingers at one level", "bass", { { "amount", 6.5f }, { "gain", 8.0f }, { "mode", 1.0f }, { "input", 1.0f } }, 4.4f, false, 0.0f },
        { "dynamics.parted-strings", "Glow", "TubeSim, hardly held: loud notes get a second harmonic", "bass", { { "amount", 0.8f }, { "gain", 5.0f }, { "mode", 2.0f }, { "input", 1.0f } }, -5.4f, false, 0.0f },
        { "dynamics.broad-crossing", "Tight bottom, free top", "Only the lows are held: the speakers rest, the fingers are heard", "bass", { { "input", 4.5f }, { "lows", 5.0f }, { "highs", 0.0f }, { "balance", 5.0f }, { "output", 6.0f } }, 0.4f, true, 0.0f },
        { "dynamics.broad-crossing", "Bright slap", "Both held, balance to the highs", "bass", { { "input", 4.5f }, { "lows", 6.0f }, { "highs", 4.5f }, { "balance", 6.5f }, { "output", 6.0f } }, -0.1f, false, 0.0f },
        { "dynamics.broad-crossing", "Deep reggae", "Balance down to the lows, which hang on", "bass", { { "input", 5.0f }, { "lows", 7.0f }, { "highs", 1.0f }, { "balance", 1.5f }, { "output", 6.0f } }, -4.8f, false, 0.0f },
    };
    return list;
}
