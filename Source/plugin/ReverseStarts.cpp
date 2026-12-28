#include "Starts.h"

// Where to begin with the reverse reverbs, for guitar, bass and synthesizer. The rule for the lows was measured with one setting
// for all three (Tests/ReverseTest --lows): a guitar gives up what lies under 120 Hz in the swell; a bass keeps its own lows and
// sends only what is above 180 Hz, or 250 Hz where a block has nothing but a low cut; a synthesizer the same from 250 Hz on.
// Those of the other reverses for a guitar are in StartsSpace.cpp and Starts.cpp.
// The levels are fitted: guitar and bass by StartsTest --fit, "keys" by ReverseTest --fit.
const std::vector<Start>& reverseStarts()
{
    static const std::vector<Start> list {
        { "reverb.flip-anchor", "Flip, in time", "The last beat comes back to front behind you", "guitar", { { "shape", 0.0f }, { "sync", 10.0f }, { "mix", 42.0f }, { "lowcut", 120.0f } }, -1.9f, true, 0.0f },
        { "reverb.flip-anchor", "Dry off, lows stay", "Only the swell, a half note long; the low strings stay", "guitar", { { "shape", 1.0f }, { "sync", 13.0f }, { "mix", 100.0f }, { "rise", 55.0f }, { "anchor", 1.0f }, { "cross", 150.0f } }, 0.4f, false, 0.0f },
        { "reverb.flip-anchor", "Backward, an octave down", "Read at half speed, dark and slow under the chord", "guitar", { { "shape", 0.0f }, { "time", 700.0f }, { "speed", 0.5f }, { "mix", 50.0f }, { "tail", 45.0f }, { "lowcut", 120.0f }, { "tone", 5000.0f } }, -1.4f, false, 0.0f },
        { "reverb.flip-anchor", "Firm bass, rising top", "Lows once and in the middle, the rest swells", "bass", { { "shape", 1.0f }, { "time", 700.0f }, { "mix", 50.0f }, { "anchor", 1.0f }, { "cross", 180.0f } }, -0.6f, false, 0.0f },
        { "reverb.flip-anchor", "Firm bass, backward top", "The harmonics turn round over a dry low end", "bass", { { "shape", 0.0f }, { "time", 450.0f }, { "mix", 45.0f }, { "anchor", 1.0f }, { "cross", 220.0f }, { "tail", 30.0f } }, -0.6f, false, 0.0f },
        { "reverb.flip-anchor", "Pad that breathes in", "Long rise over a bass that stays put", "keys", { { "shape", 1.0f }, { "time", 1600.0f }, { "mix", 55.0f }, { "rise", 65.0f }, { "anchor", 1.0f }, { "cross", 250.0f }, { "tail", 35.0f } }, 0.0f, false, 0.0f },

        { "reverb.back-bloom", "Short, between two notes", "A quick rack reverse for cut notes", "guitar", { { "time", 280.0f }, { "mix", 48.0f }, { "rise", 60.0f }, { "lowcut", 120.0f } }, -4.3f, false, 0.0f },
        { "reverb.back-bloom", "Swell over a firm bass", "Only what is above the low strings grows", "bass", { { "time", 600.0f }, { "mix", 48.0f }, { "lowcut", 250.0f } }, -0.2f, false, 0.0f },
        { "reverb.back-bloom", "Out of the pad", "Slow and smooth, held notes run together", "keys", { { "time", 1500.0f }, { "mix", 48.0f }, { "smear", 90.0f }, { "cut", 0.0f }, { "lowcut", 250.0f } }, -3.1f, false, 0.0f },

        { "reverb.vanish", "Swell beside the note", "Dry bass, and a door that opens above it", "bass", { { "length", 700.0f }, { "follow", 1.0f }, { "dry", 1.0f }, { "lowcut", 250.0f }, { "level", -4.0f } }, -0.7f, false, 0.0f },
        { "reverb.vanish", "Chords without a beginning", "Always the same length, however you play", "keys", { { "length", 1400.0f }, { "follow", 0.0f }, { "dry", 0.0f }, { "lowcut", 60.0f } }, 0.0f, false, 0.0f },

        { "reverb.two-skies", "Two skies over a bass", "Both spaces without the low strings", "bass", { { "reverse", 450.0f }, { "mix", 32.0f }, { "lowcuta", 280.0f }, { "lowcutb", 250.0f } }, -0.8f, false, 0.0f },
        { "reverb.two-skies", "Wide and slow", "One bar backward beside a seven-second hall", "keys", { { "reverse", 1200.0f }, { "mix", 36.0f }, { "decay", 7.0f }, { "lowcuta", 280.0f }, { "lowcutb", 250.0f } }, -1.8f, false, 0.0f },

        { "reverb.long-return", "One growing answer", "A single swell per note, lows left out", "bass", { { "time", 480.0f }, { "feedback", 12.0f }, { "mix", 36.0f }, { "body", 25.0f }, { "lowcut", 260.0f } }, -0.9f, false, 0.0f },
        { "reverb.long-return", "Slow tide", "Long repeats that rise into a hall", "keys", { { "time", 1300.0f }, { "feedback", 60.0f }, { "mix", 34.0f }, { "decay", 6.0f }, { "body", 75.0f }, { "lowcut", 260.0f } }, -2.1f, false, 0.0f },

        { "reverb.held-air", "Low note under the foot", "Freeze keeps a bass note while you play on", "bass", { { "mode", 1.0f }, { "rise", 250.0f }, { "effect", 50.0f }, { "air", 10.0f }, { "tone", 3000.0f } }, -1.0f, false, 0.0f },
        { "reverb.held-air", "Frozen chord", "Catches a chord and fades to the next", "keys", { { "mode", 1.0f }, { "rise", 900.0f }, { "slide", 900.0f }, { "effect", 60.0f }, { "air", 65.0f } }, -2.0f, false, 0.0f },

        { "reverb.rack-eight", "Reverse, lows left out", "A backward burst above the low strings", "bass", { { "mode", 4.0f }, { "infinite", 0.0f }, { "balance", 0.0f }, { "blend", 34.0f }, { "decay", 1.6f }, { "lowdamp", 85.0f } }, -1.0f, false, 0.0f },
        { "reverb.rack-eight", "Reverse, under a pad", "A wide backward wash without the root", "keys", { { "mode", 4.0f }, { "infinite", 0.0f }, { "balance", 0.0f }, { "blend", 40.0f }, { "decay", 4.0f }, { "lowdamp", 85.0f } }, -1.6f, false, 0.0f },
        { "reverb.twin-reversal", "Reversed cloud, soft keys", "Chords come back blurred and turned round", "keys", { { "program", 3.0f }, { "mix", 34.0f }, { "feedback", 25.0f }, { "regen", 35.0f }, { "time", 700.0f } }, -0.6f, false, 0.0f },
    };
    return list;
}
