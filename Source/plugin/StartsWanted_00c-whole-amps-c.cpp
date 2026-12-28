#include "Starts.h"

// Settings to begin with for the transistor combo with both channels (TwoCone.cpp). The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWholeAmpsC()
{
    static const std::vector<Start> list {
        { "amp.two-cone-120", "Clean, chorus in the room", "Channel 2: plain on the left, moving on the right; Roland 2x12", "guitar", { { "channel", 1.0f }, { "volume2", 1.3f }, { "treble2", 5.0f }, { "middle2", 6.5f }, { "bass2", 4.5f }, { "reverb", 2.0f }, { "chorus", 2.0f } }, -14.7f, true, 0.0f },
        { "amp.two-cone-120", "Dry and hard", "Channel 1 with Bright on: single notes like glass; Roland 2x12", "guitar", { { "channel", 0.0f }, { "bright1", 1.0f }, { "volume1", 4.0f }, { "treble1", 4.5f }, { "middle1", 7.0f }, { "bass1", 5.0f } }, -8.5f, false, 0.0f },
        { "amp.two-cone-120", "Distortion with chorus", "Channel 2, diodes at 6: fuzz over the plain sound; Roland 2x12", "guitar", { { "channel", 1.0f }, { "volume2", 1.2f }, { "treble2", 4.0f }, { "middle2", 8.0f }, { "bass2", 5.0f }, { "distortion", 6.0f }, { "reverb", 2.5f }, { "chorus", 2.0f } }, -19.1f, false, 0.0f },
    };
    return list;
}
