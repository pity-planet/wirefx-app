#include "Starts.h"

// Settings to begin with for a vibe under the foot, a vibe on nine volts and a chorus on the mains: modulation/TreadleSwirl.cpp,
// modulation/FireflyVibe.cpp, modulation/GoldenrodChorus.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedVibes()
{
    static const std::vector<Start> list {
        { "modulation.treadle-swirl", "Heel down, slow", "Chorus, treadle back: a wide turn for clean chords", "guitar", { { "speed", 2.5f }, { "intensity", 8.0f }, { "mode", 0.0f } }, -1.7f, true, 0.0f },
        { "modulation.treadle-swirl", "Toe down, fast", "Near the top of the treadle, like a rotor that has run up", "guitar", { { "speed", 8.6f }, { "intensity", 5.0f }, { "mode", 0.0f } }, -1.1f, false, 0.0f },
        { "modulation.treadle-swirl", "Vibrato", "The direct sound switched off: the pitch leans to and fro", "guitar", { { "speed", 7.4f }, { "intensity", 7.0f }, { "mode", 1.0f } }, -4.1f, false, 0.0f },
        { "modulation.firefly-vibe", "Elementary psychedelic", "Intensity far up, Speed in the middle: the setting of the manual", "guitar", { { "speed", 5.0f }, { "intensity", 8.6f } }, -1.5f, true, 0.0f },
        { "modulation.firefly-vibe", "Leslie speaker", "Speed all the way up, Intensity at half, after the manual", "guitar", { { "speed", 10.0f }, { "intensity", 5.0f } }, -3.8f, false, 0.0f },
        { "modulation.goldenrod-chorus", "Slow and glassy", "Half the width, output 1 alone: movement without wobble", "guitar", { { "manual", 5.0f }, { "width", 4.5f }, { "speed", 3.5f }, { "output", 0.0f } }, -2.6f, true, 0.0f },
        { "modulation.goldenrod-chorus", "Two amplifiers", "Both outputs: the delayed sound stands opposite on each side", "guitar", { { "manual", 5.0f }, { "width", 7.0f }, { "speed", 4.2f }, { "output", 1.0f } }, -2.2f, false, 0.0f },
        { "modulation.goldenrod-chorus", "Doubled and still", "Width at zero: Manual alone sets a short double", "guitar", { { "manual", 1.5f }, { "width", 0.0f }, { "speed", 2.0f }, { "output", 1.0f } }, -2.2f, false, 0.0f },
    };
    return list;
}
