#include "Starts.h"

// Settings to begin with for five compact pedals of one maker. Those of the phaser begin with the kinds of the examples on pages 20 and 21 of its manual; the rest are ours.
// The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedCompacts()
{
    static const std::vector<Start> list {
        { "modulation.clearwater-chorus", "Clean and shining", "Open top and a gentle turn: arpeggios on a clean guitar", "guitar", { { "elevel", 6.5f }, { "eq", 8.0f }, { "rate", 4.0f }, { "depth", 4.5f } }, 0.1f, true, 0.0f },
        { "modulation.clearwater-chorus", "Dark thickener", "No treble in the chorus: weight behind a driven rhythm", "guitar", { { "elevel", 8.0f }, { "eq", 2.5f }, { "rate", 3.0f }, { "depth", 5.5f } }, 0.0f, false, 0.0f },
        { "modulation.clearwater-chorus", "Two amplifiers", "Both jacks: chorus on the left, plain guitar on the right", "guitar", { { "elevel", 9.0f }, { "eq", 7.0f }, { "rate", 4.5f }, { "depth", 6.0f }, { "output", 1.0f } }, 1.3f, false, 0.0f },
        { "modulation.lilac-flanger", "Slow jet", "A long way down and up, much resonance: chords with drive", "guitar", { { "manual", 5.0f }, { "depth", 9.0f }, { "rate", 1.5f }, { "res", 6.0f } }, -0.3f, true, 0.0f },
        { "modulation.lilac-flanger", "Nearly a chorus", "Little resonance and a late sweep: clean chords that shimmer", "guitar", { { "manual", 2.0f }, { "depth", 4.0f }, { "rate", 4.5f }, { "res", 0.5f } }, -0.4f, false, 0.0f },
        { "modulation.lilac-flanger", "Metal tube", "Depth at nothing: a fixed hollow ring that Manual moves", "guitar", { { "manual", 6.5f }, { "depth", 0.0f }, { "rate", 3.0f }, { "res", 8.0f } }, -0.5f, false, 0.0f },
        { "modulation.juniper-phaser", "Light and old", "Four stages and hardly any resonance: funk chords and slow solos", "guitar", { { "rate", 4.5f }, { "depth", 9.0f }, { "res", 1.5f }, { "stage", 0.0f } }, -1.0f, true, 0.0f },
        { "modulation.juniper-phaser", "Always rising", "The notches climb and never come back: long chords with drive", "guitar", { { "rate", 3.0f }, { "depth", 8.0f }, { "res", 6.0f }, { "stage", 5.0f } }, 0.1f, false, 0.0f },
        { "modulation.juniper-phaser", "Loose steps", "Jumps from place to place: a held chord becomes a rhythm", "guitar", { { "rate", 5.0f }, { "depth", 9.0f }, { "res", 6.5f }, { "stage", 6.0f } }, -1.2f, false, 0.0f },
        { "delay.chalk-line", "Clear repeats", "Four of them behind the guitar, a little rougher each time", "guitar", { { "elevel", 4.5f }, { "fback", 3.5f }, { "dtime", 4.5f }, { "mode", 2.0f } }, -0.8f, true, 0.0f },
        { "delay.chalk-line", "Slap", "One quick answer: country, rockabilly, dry funk", "guitar", { { "elevel", 6.0f }, { "fback", 0.5f }, { "dtime", 4.0f }, { "mode", 1.0f } }, -1.4f, false, 0.0f },
        { "delay.chalk-line", "Two guitars", "A second one 30 ms later at the full level", "guitar", { { "elevel", 9.0f }, { "fback", 0.0f }, { "dtime", 4.7f }, { "mode", 0.0f } }, -3.2f, false, 0.0f },
        { "pitch.umber-octave", "Root under the chord", "Range at the left: only the lowest string gets a bass", "guitar", { { "direct", 8.0f }, { "up1", 0.0f }, { "down1", 6.0f }, { "down2", 0.0f }, { "mode", 1.0f }, { "instrument", 0.0f } }, 0.6f, true, 0.0f },
        { "pitch.umber-octave", "Twelve strings", "An octave above beside the chord", "guitar", { { "direct", 8.0f }, { "up1", 4.0f }, { "down1", 0.0f }, { "down2", 6.0f }, { "mode", 1.0f }, { "instrument", 0.0f } }, 0.0f, false, 0.0f },
        { "pitch.umber-octave", "Old synth bass", "Vintage, one note at a time: more octave than string", "bass", { { "direct", 3.0f }, { "up1", 0.0f }, { "down1", 8.0f }, { "down2", 0.0f }, { "mode", 0.0f }, { "instrument", 1.0f } }, 2.3f, false, 0.0f },
        // the Custom mode of the DM-2W, as near as the DM-2 with larger chips comes to it
        { "delay.dusk", "Long and clear", "Larger chips: 700 ms, and the repeats keep more of their top", "guitar", { { "time", 700.0f }, { "intensity", 4.5f }, { "echo", 7.5f }, { "stages", 2.0f } }, 0.1f, false, 0.0f },
    };
    return list;
}
