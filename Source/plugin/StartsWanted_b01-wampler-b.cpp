#include "Starts.h"

// Settings to begin with for the pedals of drive/registerWamplerB.cpp. Several follow what the manuals suggest, read off as hours on a clock.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWamplerB()
{
    static const std::vector<Start> list {
        { "drive.hawser", "Slow solo that sings", "Tight and bright: every note rings on, chords stay readable", "guitar", { { "gain", 6.5f }, { "bright", 8.0f }, { "voice", 1.0f } }, -8.4f, true, 1.0f },
        { "drive.hawser", "Thick fuzz riffs", "Big: heavy below and creamy, cleans up from the guitar", "guitar", { { "gain", 5.5f }, { "bright", 6.5f }, { "voice", 0.0f } }, -9.1f, false, 0.0f },
        { "drive.hawser", "Light dirt", "Tight with Fuzz low: more of a rough amp than a fuzz", "guitar", { { "gain", 2.5f }, { "bright", 6.0f }, { "voice", 1.0f } }, -8.5f, false, 0.0f },
        { "drive.mizzen", "Studio country rhythm", "Smooth, everything in the middle: wiry crunch with a firm bass", "guitar", { { "bass", 5.0f }, { "color", 5.0f }, { "gain", 4.0f }, { "clipping", 0.0f } }, -9.6f, true, 0.0f },
        { "drive.mizzen", "Bigger clean", "Hardly any gain, more bass: a push for an amp on the edge", "guitar", { { "bass", 6.5f }, { "color", 5.5f }, { "gain", 0.5f }, { "clipping", 1.0f } }, -4.6f, false, 2.0f },
        { "drive.mizzen", "Open lead", "Clipping pressed in, more gain: peaks come through", "guitar", { { "bass", 5.0f }, { "color", 6.0f }, { "gain", 7.5f }, { "clipping", 1.0f } }, -10.6f, false, 1.0f },
        { "drive.sheepshank", "Country on the edge", "Channel 1 alone, bright: clean until you dig in", "guitar", { { "drive", 3.0f }, { "tone", 6.5f }, { "fat", 1.0f } }, -6.8f, true, 0.0f },
        { "drive.sheepshank", "Two at once", "Channel 1 pushes channel 2: long notes for a solo", "guitar", { { "drive", 3.0f }, { "tone", 6.5f }, { "volume", 4.0f }, { "fat", 1.0f }, { "channel2", 1.0f }, { "drive2", 4.0f }, { "tone2", 7.5f }, { "fat2", 1.0f } }, -4.8f, false, 2.0f },
        { "drive.sheepshank", "Rock rhythm", "Channel 2 alone, Fat on: rough chords that stay together", "guitar", { { "channel1", 0.0f }, { "channel2", 1.0f }, { "drive2", 4.5f }, { "tone2", 6.0f }, { "fat2", 1.0f } }, -5.6f, false, 0.0f },
        { "drive.foresail", "Clean with a rough edge", "Boost off, some gain: glassy, breaks up with a hard hand", "guitar", { { "bass", 6.0f }, { "middle", 5.0f }, { "treble", 7.0f }, { "gain", 3.5f }, { "boost", 0.0f } }, -6.6f, true, 0.0f },
        { "drive.foresail", "American amp turned up", "Boost off, more gain and mids: a clear overdrive", "guitar", { { "bass", 6.5f }, { "middle", 6.5f }, { "treble", 7.5f }, { "gain", 6.5f }, { "boost", 0.0f } }, -10.7f, false, 0.0f },
        { "drive.foresail", "Older and wilder", "Boost on: it leans towards the amps of the decade before", "guitar", { { "bass", 5.0f }, { "middle", 8.0f }, { "treble", 6.5f }, { "gain", 7.0f }, { "boost", 1.0f } }, -14.9f, false, 0.0f },
        { "drive.mainsail", "Rock and roll rhythm", "Normal, half open: warm, with a growl when you hit it", "guitar", { { "bass", 5.5f }, { "middle", 6.5f }, { "treble", 5.0f }, { "gain", 4.0f }, { "input", 0.0f } }, -7.2f, true, 0.0f },
        { "drive.mainsail", "Bright and early", "Bright, little gain: old records on a bridge pickup", "guitar", { { "bass", 6.5f }, { "middle", 5.0f }, { "treble", 4.0f }, { "gain", 2.0f }, { "input", 1.0f } }, -6.4f, false, 0.0f },
        { "drive.mainsail", "Everything on ten", "Linked and full gain: small amp at its end, for a solo", "guitar", { { "bass", 5.5f }, { "middle", 7.0f }, { "treble", 4.0f }, { "gain", 9.5f }, { "input", 2.0f } }, -7.6f, false, 2.0f },
    };
    return list;
}
