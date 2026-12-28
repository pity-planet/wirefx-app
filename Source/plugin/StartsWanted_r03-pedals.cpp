#include "Starts.h"

// Settings to begin with for the three pedals that came back: delay/QuickReturn.cpp and drive/registerR03.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedR03()
{
    static const std::vector<Start> list {
        { "delay.quick-return", "Dotted eighths, clean", "Quarters and dotted eighths together: picked patterns fill up", "guitar", { { "type", 0.0f }, { "time", 500.0f }, { "feedback", 24.0f }, { "level", 38.0f }, { "subdivision", 2.0f } }, -0.5f, true, 0.0f },
        { "delay.quick-return", "Rockabilly slap", "Slap at 120 ms, one hard answer from a tiled room", "guitar", { { "type", 7.0f }, { "time", 120.0f }, { "feedback", 12.0f }, { "level", 48.0f }, { "subdivision", 0.0f } }, -1.3f, false, 0.0f },
        { "delay.quick-return", "Echo that waits", "Dynamic: thin and quiet while you play, full when you stop", "guitar", { { "type", 4.0f }, { "time", 430.0f }, { "feedback", 45.0f }, { "level", 58.0f }, { "subdivision", 0.0f } }, 0.4f, false, 0.0f },
        { "drive.slipway", "Always on", "Gain in the middle: nothing louder, fuller below, open on top", "guitar", { { "gain", 5.0f }, { "cable", 1.0f } }, -1.8f, true, 0.0f },
        { "drive.slipway", "Push the amp", "Six decibels into whatever comes next", "guitar", { { "gain", 7.5f }, { "cable", 1.0f } }, -2.5f, false, 6.0f },
        { "drive.ratline", "Blues without the hump", "Mid turned back, a little gain: the green sound with its bass", "guitar", { { "bass", 5.0f }, { "mid", 3.0f }, { "treble", 5.5f }, { "gain", 4.0f }, { "lift", 1.0f } }, 3.2f, true, 0.0f },
        { "drive.ratline", "Lead over the band", "Lift, mids up, more gain", "guitar", { { "bass", 5.5f }, { "mid", 6.5f }, { "treble", 5.0f }, { "gain", 7.0f }, { "lift", 0.0f } }, -11.0f, false, 2.0f },
        { "drive.ratline", "Tight front end", "Bass back, little gain: in front of a loud amp", "guitar", { { "bass", 1.0f }, { "mid", 7.5f }, { "treble", 9.5f }, { "volume", 7.5f }, { "gain", 1.5f }, { "lift", 1.0f } }, -1.4f, false, 2.0f },
    };
    return list;
}
