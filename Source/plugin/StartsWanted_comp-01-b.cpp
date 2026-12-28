#include "Starts.h"

// Settings to begin with for the compressors of dynamics/BareLamp.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedComp01B()
{
    static const std::vector<Start> list {
        { "dynamics.bare-lamp", "Always on", "Only what is hit hard lights the lamp: clean, a little rounder", "guitar", { { "compress", 2.0f }, { "volume", 6.0f }, { "trim", 14.0f } }, -0.2f, true, 0.0f },
        { "dynamics.bare-lamp", "Long lead notes", "Far up: the cell comes back while the note dies, and holds it", "guitar", { { "compress", 6.0f }, { "volume", 8.0f }, { "trim", 17.3f } }, 2.3f, false, 0.0f },
        { "dynamics.bare-lamp", "Warm fingers", "Trim turned back: a second harmonic on the low strings", "bass", { { "compress", 3.0f }, { "volume", 7.0f }, { "trim", 11.0f } }, 1.5f, false, 0.0f },
    };
    return list;
}
