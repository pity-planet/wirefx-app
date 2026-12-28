#include "Starts.h"

// Settings to begin with for the four devices of drive/registerGain06.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedGain06()
{
    static const std::vector<Start> list {
        { "drive.levanter", "Small combo, straight in", "Tweed, Clean: amplifier and speaker, so put none behind it", "guitar", { { "level", 5.0f }, { "high", 5.0f }, { "low", 5.5f }, { "drive", 4.5f }, { "mic", 0.0f }, { "mod", 0.0f }, { "amp", 0.0f } }, -10.8f, true, 0.0f },
        { "drive.levanter", "British half stack", "British with one stage more, microphone at the centre", "guitar", { { "level", 5.0f }, { "high", 4.5f }, { "low", 5.0f }, { "drive", 4.0f }, { "mic", 1.0f }, { "mod", 1.0f }, { "amp", 1.0f } }, -11.1f, false, 0.0f },
        { "drive.levanter", "Hot-wired lead", "California with everything it has, microphone off the axis", "guitar", { { "level", 5.0f }, { "high", 4.0f }, { "low", 4.5f }, { "drive", 6.5f }, { "mic", 2.0f }, { "mod", 2.0f }, { "amp", 2.0f } }, -10.6f, false, 2.0f },
        { "drive.gorse", "Super Lead", "The first switch alone: crunch that follows the pick", "guitar", { { "volume", 5.0f }, { "tone", 5.0f }, { "drive", 1.5f }, { "mid1", 1.0f }, { "mid2", 0.0f }, { "cut", 0.0f }, { "boost", 0.0f } }, -3.5f, true, 0.0f },
        { "drive.gorse", "Super Bass", "No switch: rounder, fuller below, softer on top", "guitar", { { "volume", 5.0f }, { "tone", 5.5f }, { "drive", 2.5f }, { "mid1", 0.0f }, { "mid2", 0.0f }, { "cut", 0.0f }, { "boost", 0.0f } }, -3.6f, false, 0.0f },
        { "drive.gorse", "Bright and forward", "Both legs and the boost: a solo that cuts through", "guitar", { { "volume", 5.0f }, { "tone", 6.0f }, { "drive", 4.5f }, { "mid1", 1.0f }, { "mid2", 1.0f }, { "cut", 0.0f }, { "boost", 1.0f } }, -9.8f, false, 2.0f },
        { "drive.ironstone", "Guitar into the desk", "Clean line input, air on top, some body at 220 Hz, depths cut", "guitar", { { "sensitivity", 17.0f }, { "high", 6.0f }, { "presence", 5.8f }, { "presence-hz", 4.0f }, { "low", 5.8f }, { "low-hz", 4.0f }, { "cut", 2.0f }, { "equ", 1.0f }, { "fader", 0.0f } }, -10.7f, true, 0.0f },
        { "drive.ironstone", "Desk in the red", "A guitar in the microphone input: a fuzz made of transistors", "guitar", { { "sensitivity", 8.0f }, { "impedance", 0.0f }, { "high", 4.0f }, { "presence", 6.0f }, { "presence-hz", 3.0f }, { "low", 5.0f }, { "low-hz", 3.0f }, { "cut", 2.0f }, { "equ", 1.0f }, { "fader", -12.0f } }, -28.0f, false, 0.0f },
        { "drive.ironstone", "Bass direct", "Weight at 60 Hz, a step back at 360, fingers at 1.6 k", "bass", { { "sensitivity", 18.0f }, { "high", 5.0f }, { "presence", 6.2f }, { "presence-hz", 3.0f }, { "low", 6.2f }, { "low-hz", 2.0f }, { "cut", 0.0f }, { "equ", 1.0f }, { "fader", 0.0f } }, -16.3f, false, 0.0f },
    };
    return list;
}
