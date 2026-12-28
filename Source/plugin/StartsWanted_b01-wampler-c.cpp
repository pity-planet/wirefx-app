#include "Starts.h"

// Settings to begin with for the drives of drive/registerWamplerC.cpp, two movements and an echo of the same maker.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWamplerC()
{
    static const std::vector<Start> list {
        { "drive.topsail", "Chime at the edge", "30, half open: clean when soft, a bite when you dig in", "guitar", { { "bass", 4.0f }, { "treble", 5.0f }, { "cut", 4.0f }, { "gain", 7.5f }, { "headroom", 0.0f }, { "boost", 0.0f } }, -10.2f, true, 0.0f },
        { "drive.topsail", "British crunch", "15: chords that ring and growl", "guitar", { { "bass", 5.0f }, { "treble", 4.5f }, { "cut", 5.0f }, { "gain", 5.5f }, { "headroom", 1.0f }, { "boost", 0.0f } }, -6.2f, false, 0.0f },
        { "drive.topsail", "Boosted lead", "15 with the treble booster in front: long singing notes", "guitar", { { "bass", 4.0f }, { "treble", 4.0f }, { "cut", 7.0f }, { "gain", 6.5f }, { "headroom", 1.0f }, { "boost", 1.0f }, { "boostlevel", 5.0f } }, -14.7f, false, 2.0f },
        { "drive.firebox", "Tight chug", "Tight, not too much gain: palm mutes that stop at once", "guitar", { { "bass", 5.5f }, { "mids", 5.0f }, { "treble", 5.5f }, { "clip", 1.0f }, { "gain", 4.5f } }, 2.8f, true, 0.0f },
        { "drive.firebox", "Open rhythm", "Open: big chords with more air and less squeeze", "guitar", { { "bass", 6.0f }, { "mids", 5.5f }, { "treble", 5.0f }, { "clip", 0.0f }, { "gain", 3.0f } }, -0.1f, false, 0.0f },
        { "drive.firebox", "Solo that stays", "Tight and mids up: notes that last", "guitar", { { "bass", 5.0f }, { "mids", 7.5f }, { "treble", 4.5f }, { "clip", 1.0f }, { "gain", 7.0f } }, 1.3f, false, 2.0f },
        { "drive.windlass", "Hairy rhythm", "A little gain, thick middle: grit without fizz", "guitar", { { "bass", 5.0f }, { "mid", 5.5f }, { "high", 5.0f }, { "gain", 1.5f } }, -3.7f, true, 0.0f },
        { "drive.windlass", "Scooped and heavy", "Middle down, bass up: a wall of chords", "guitar", { { "bass", 6.5f }, { "mid", 3.0f }, { "high", 6.0f }, { "gain", 4.0f } }, -4.8f, false, 0.0f },
        { "drive.windlass", "Doom riff", "Bass and gain up, top down: slow, furry riffs", "guitar", { { "bass", 7.5f }, { "mid", 5.5f }, { "high", 3.5f }, { "gain", 6.5f } }, -6.1f, false, 0.0f },
        { "modulation.tradewind-tremolo", "Swamp night", "Round wave, slow: under a clean amplifier", "guitar", { { "speed", 5.5f }, { "depth", 6.0f }, { "space", 1.5f }, { "attack", 5.0f }, { "wave", 2.0f } }, 1.1f, true, 0.0f },
        { "modulation.tradewind-tremolo", "Soft chop", "Square, deep: on and off without a click", "guitar", { { "speed", 6.5f }, { "depth", 10.0f }, { "space", 2.5f }, { "wave", 0.0f } }, 1.8f, false, 0.0f },
        { "modulation.tradewind-tremolo", "Little swells", "Peak with a slow rise and room between: chords that breathe", "guitar", { { "speed", 4.0f }, { "depth", 8.5f }, { "space", 5.0f }, { "attack", 1.0f }, { "wave", 1.0f } }, 4.3f, false, 0.0f },
        { "delay.saltreel", "Old machine", "Dotted by hand or by Note, a slow waver that follows the pick", "guitar", { { "rate", 3.0f }, { "tone", 4.5f }, { "repeats", 4.0f }, { "mix", 4.5f }, { "depth", 4.0f }, { "delay", 380.0f } }, -1.6f, true, 0.0f },
        { "delay.saltreel", "Slapback", "One short echo behind country and rockabilly", "guitar", { { "rate", 2.0f }, { "tone", 6.0f }, { "repeats", 0.8f }, { "mix", 5.5f }, { "depth", 1.5f }, { "delay", 110.0f } }, -2.4f, false, 0.0f },
        { "delay.saltreel", "On the edge", "Repeats just before they run away, dark: a bed to play over", "guitar", { { "rate", 4.0f }, { "tone", 2.5f }, { "repeats", 6.8f }, { "mix", 3.5f }, { "depth", 5.5f }, { "delay", 560.0f } }, 0.2f, false, 0.0f },
        { "modulation.eleven-shores", "Ballad chorus", "Chorus, half and half: wide clean arpeggios", "guitar", { { "program", 9.0f }, { "volume", 0.0f }, { "rate", 4.0f }, { "depth", 5.0f }, { "blend", 5.0f }, { "variable", 5.5f } }, -3.3f, true, 0.0f },
        { "modulation.eleven-shores", "Swirling organ", "Rotary at speed; put Rotary Speed to Slow between the chords", "guitar", { { "program", 5.0f }, { "volume", 0.0f }, { "rate", 6.5f }, { "depth", 6.0f }, { "blend", 5.5f }, { "variable", 5.5f }, { "ramp", 0.0f } }, 1.0f, false, 0.0f },
        { "modulation.eleven-shores", "Lamp and thump", "U-Vibe with the throb low, in front of a drive", "guitar", { { "program", 4.0f }, { "volume", 0.0f }, { "rate", 5.5f }, { "depth", 8.0f }, { "blend", 6.0f }, { "variable", 7.5f } }, -1.6f, false, 0.0f },
    };
    return list;
}
