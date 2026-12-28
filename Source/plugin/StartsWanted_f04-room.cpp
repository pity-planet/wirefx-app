#include "Starts.h"

// Settings to begin with for six pedals that echo or resound: effects/reverb/registerWantedRoom.cpp and effects/delay/registerWantedRoom.cpp.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedRoom()
{
    static const std::vector<Start> list {
        { "reverb.grand-foyer", "Hall behind the song", "Hall, a little long: it carries chords and does not cover them", "guitar", { { "type", 1.0f }, { "level", 40.0f }, { "decay", 4.8f }, { "tone", 4.6f }, { "predelay", 1.0f } }, -0.4f, true, 0.0f },
        { "reverb.grand-foyer", "Spring that plays along", "TonePrint: soft notes stay dry, hard ones splash", "guitar", { { "type", 10.0f }, { "level", 62.0f }, { "decay", 5.0f }, { "tone", 5.8f }, { "predelay", 0.0f } }, -1.4f, false, 0.0f },
        { "reverb.grand-foyer", "Moving church", "Church at its longest under slow, clean chords", "guitar", { { "type", 4.0f }, { "level", 44.0f }, { "decay", 8.2f }, { "tone", 3.6f }, { "predelay", 1.0f } }, -0.7f, false, 0.0f },
        { "reverb.six-lamps", "Plate for a lead", "The green light: bright and even behind single notes", "guitar", { { "type", 0.0f }, { "decay", 4.6f }, { "tone", 5.4f }, { "mix", 46.0f } }, 0.1f, true, 0.0f },
        { "reverb.six-lamps", "Octaves in the pad", "Pad with both octaves: chords grow an organ", "guitar", { { "type", 5.0f }, { "decay", 6.2f }, { "tone", 6.0f }, { "mix", 52.0f } }, -0.2f, false, 0.0f },
        { "reverb.six-lamps", "Epic, far away", "Six moving delays that hear each other, for ambient parts", "guitar", { { "type", 2.0f }, { "decay", 6.4f }, { "tone", 5.0f }, { "mix", 55.0f } }, -0.6f, false, 0.0f },
        { "reverb.still-lake", "A calm room", "A short tail that never gets in the way: always on", "guitar", { { "mix", 23.0f }, { "tone", 52.0f }, { "depth", 34.0f } }, 0.0f, true, 0.0f },
        { "reverb.still-lake", "Open water", "Long and soft, for chords that hang", "guitar", { { "mix", 49.0f }, { "tone", 44.0f }, { "depth", 82.0f } }, -0.3f, false, 0.0f },
        { "delay.far-call", "Echo in a room", "Both together, the way most players use it", "guitar", { { "mix", 22.0f }, { "time", 420.0f }, { "reverb", 40.0f }, { "repeats", 34.0f } }, -0.4f, true, 0.0f },
        { "delay.far-call", "Reverb alone, thick", "Time down: Repeats is now the length and the weight of the room", "guitar", { { "mix", 26.0f }, { "time", 0.0f }, { "reverb", 85.0f }, { "repeats", 62.0f } }, -2.2f, false, 0.0f },
        { "delay.far-call", "Drone", "Repeats near its end: the notes stay and pile up softly", "guitar", { { "mix", 20.0f }, { "time", 760.0f }, { "reverb", 62.0f }, { "repeats", 82.0f } }, 1.0f, false, 0.0f },
        { "delay.gilt-heads", "Four heads, floating", "Program 12 at 330 ms, for slow slide and long notes", "guitar", { { "program", 11.0f }, { "mix", 18.0f }, { "swell", 36.0f }, { "time", 330.0f }, { "tone", 4.6f } }, -0.3f, true, 0.0f },
        { "delay.gilt-heads", "Galloping heads", "Heads 3 and 4 in time with muted eighths", "guitar", { { "program", 3.0f }, { "mix", 25.0f }, { "swell", 26.0f }, { "time", 500.0f }, { "tone", 5.8f } }, -0.2f, false, 0.0f },
        { "delay.gilt-heads", "Hot preamplifier", "The trimmer up on 9 V: hard notes and their echoes get an edge", "guitar", { { "program", 5.0f }, { "mix", 17.0f }, { "swell", 30.0f }, { "time", 330.0f }, { "tone", 5.0f }, { "preamp", 6.5f } }, -7.2f, false, 0.0f },
    };
    return list;
}
