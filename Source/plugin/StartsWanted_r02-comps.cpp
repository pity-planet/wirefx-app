#include "Starts.h"

// Settings to begin with for the compressors of dynamics/StopLine.cpp, ThreeFalls.cpp and StillEngine.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedR02Comps()
{
    static const std::vector<Start> list {
        { "dynamics.stop-line", "Pick in front", "Slow to grip, and the stop takes the edge off the pick", "guitar", { { "threshold", -9.0f }, { "compression", 75.0f }, { "attack", 9.7f }, { "auto", 0.0f }, { "release", 8.0f }, { "output", 9.0f }, { "stop", 0.0f } }, -3.7f, true, 0.0f },
        { "dynamics.stop-line", "Against the stop", "10 to 1 and the lowest stop: each note rounded, held, let go", "guitar", { { "threshold", -14.0f }, { "compression", 90.0f }, { "attack", 9.0f }, { "auto", 0.0f }, { "release", 8.3f }, { "output", 13.0f }, { "stop", -2.0f } }, -2.5f, false, 0.0f },
        { "dynamics.stop-line", "Bass, by itself", "Auto and 4 to 1: the gain stands still while the string rings", "bass", { { "threshold", -9.0f }, { "compression", 75.0f }, { "attack", 5.0f }, { "auto", 1.0f }, { "release", 7.5f }, { "output", 7.0f }, { "stop", 4.0f } }, -2.1f, false, 0.0f },
        { "dynamics.three-falls", "Glue you do not hear", "Super Nice with a low threshold: closer, not smaller", "guitar", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "attack", 12.0f }, { "release", 200.0f }, { "gain", 5.5f }, { "nice", 1.0f } }, -2.1f, true, 0.0f },
        { "dynamics.three-falls", "Pick forward", "Normal, slow to grip: the attack stands in front of the chord", "guitar", { { "threshold", -20.0f }, { "ratio", 6.0f }, { "attack", 24.0f }, { "release", 160.0f }, { "gain", 11.0f }, { "nice", 0.0f } }, -2.9f, false, 0.0f },
        { "dynamics.three-falls", "Bass, calm", "Super Nice and a longer release: held from note to note", "bass", { { "threshold", -18.0f }, { "ratio", 4.0f }, { "attack", 12.0f }, { "release", 280.0f }, { "gain", 7.0f }, { "nice", 1.0f } }, -2.3f, false, 0.0f },
        { "dynamics.still-engine", "Invisible hand", "2 to 1 and clean: the line stays where you put it", "bass", { { "threshold", -20.0f }, { "ratio", 5.0f }, { "gain", 3.0f } }, 1.0f, true, 0.0f },
        { "dynamics.still-engine", "Every note alike", "Close to a wall from far down: long notes, all of one size", "bass", { { "threshold", -36.0f }, { "ratio", 9.5f }, { "gain", 20.0f } }, 2.5f, false, 0.0f },
    };
    return list;
}
