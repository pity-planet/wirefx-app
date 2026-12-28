#include "Starts.h"

// Settings to begin with for two pitch pedals. Those of Wall Bounce are three of the four pictures on page 6 of its manual, switches as drawn, the two dials read off by eye.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedOctaveFilter()
{
    static const std::vector<Start> list {
        { "pitch.lower-deck", "A whole step down", "Standard tuning sounds like D standard, chords and all", "guitar", { { "selector", 1.0f } }, -0.2f, true, 0.0f },
        { "pitch.lower-deck", "Low B for six strings", "Five half steps down: riffs of a seven-string on your own neck", "guitar", { { "selector", 4.0f } }, 0.0f, false, 0.0f },
        { "pitch.lower-deck", "An octave under the riff", "OCT + DRY: the guitar and a second one an octave lower", "guitar", { { "selector", 8.0f } }, -2.2f, false, 0.0f },
        { "pitch.wall-bounce", "Two octaves up, quickly", "Classic for single notes: a squeal, and back when you let go", "guitar", { { "shift", 90.0f }, { "return", 260.0f }, { "pitch", 5.0f }, { "range", 1.0f }, { "mode", 0.0f } }, -1.8f, true, 0.0f },
        { "pitch.wall-bounce", "Whole step stabs", "Chords: a step down at once and back at once, with the riff", "guitar", { { "shift", 5.0f }, { "return", 5.0f }, { "pitch", 0.0f }, { "range", 0.0f }, { "mode", 1.0f } }, 0.2f, false, 0.0f },
        { "pitch.wall-bounce", "Dive bomb", "Two octaves down within a second, as with a bar", "guitar", { { "shift", 900.0f }, { "return", 900.0f }, { "pitch", 5.0f }, { "range", 0.0f }, { "mode", 0.0f } }, 2.5f, false, 0.0f },
    };
    return list;
}
