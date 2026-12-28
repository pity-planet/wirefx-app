#include "Starts.h"

// Settings to begin with for three pedals of one maker. Those of the Tandem Drive are the three pictures on the maker's card, knobs and switch read off by eye, their loudness taken out.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedKeeleyA()
{
    static const std::vector<Start> list {
        { "drive.sickle", "Push for an amp", "Clean and louder by 6 dB: a tube amp on the edge does the rest", "guitar", { { "volume", 1.2f }, { "boost", 0.0f } }, 0.2f, true, 6.0f },
        { "drive.sickle", "Fat and rough", "Pulled out: no shrill top, the second transistor gives way", "guitar", { { "volume", 0.7f }, { "boost", 1.0f } }, -4.4f, false, 3.0f },
        { "drive.tandem", "Loud enough", "Both sides, little gain, Drive first: an amp that is turned up", "guitar", { { "level", 3.5f }, { "gain", 3.5f }, { "tone", 5.0f }, { "boost", 1.0f }, { "level2", 6.0f }, { "tone2", 5.8f }, { "gain2", 2.0f }, { "order", 0.0f } }, -13.7f, true, 0.0f },
        { "drive.tandem", "Tex-melt", "Boost first and far up: a solo with a thick middle that sings on", "guitar", { { "level", 4.0f }, { "gain", 5.7f }, { "tone", 6.5f }, { "boost", 1.0f }, { "level2", 6.5f }, { "tone2", 6.0f }, { "gain2", 8.0f }, { "order", 1.0f } }, -19.5f, false, 2.0f },
        { "drive.tandem", "Crunchew", "Drive on the edge of a crunch, the Boost behind it bites: riffs", "guitar", { { "level", 6.5f }, { "gain", 2.0f }, { "tone", 6.0f }, { "boost", 1.0f }, { "level2", 4.0f }, { "tone2", 5.0f }, { "gain2", 7.0f }, { "order", 0.0f } }, -11.4f, false, 0.0f },
        { "fuzz.penumbra", "Long solo with echoes", "Fuzz into heads 3 and 4: notes that carry over the bar", "guitar", { { "mode", 1.0f }, { "blend", 5.4f }, { "depth", 4.5f }, { "rate", 2.0f }, { "level", 3.5f }, { "fuzz", 4.5f }, { "filter", 4.5f }, { "mid", 0.0f } }, -1.3f, true, 0.0f },
        { "fuzz.penumbra", "Slow vibe, clean", "Fuzz off, all of the U-Vibe: chords that throb", "guitar", { { "mode", 2.0f }, { "blend", 9.0f }, { "depth", 7.0f }, { "rate", 5.0f }, { "level", 5.0f }, { "fuzz-on", 0.0f } }, 0.3f, false, 0.0f },
        { "fuzz.penumbra", "Speaker after the fuzz", "Between flanger and rotary: a wide, slow turn under held chords", "guitar", { { "mode", 0.0f }, { "blend", 7.5f }, { "depth", 6.5f }, { "rate", 4.0f }, { "level", 5.0f }, { "fuzz", 3.5f }, { "filter", 5.0f }, { "mid", 1.0f } }, -2.6f, false, 0.0f },
    };
    return list;
}
