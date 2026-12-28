#include "Starts.h"

// Settings to begin with for the Fender Hot Rod Deluxe, Peavey 6505+, Randall RG80 / RG100 and Roland JC-40 (LaneHotRod, LaneBlockTwo, LaneColdSteel,
// TwoTen). The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedF03Amps()
{
    static const std::vector<Start> list {
        { "amp.road-combo-40", "Clean for pedals", "Normal, a full middle and some spring; Fender 1x12", "guitar", { { "channel", 0.0f }, { "volume", 4.5f }, { "treble", 7.0f }, { "bass", 6.5f }, { "middle", 8.0f }, { "reverb", 4.0f }, { "presence", 5.0f } }, -6.4f, true, 0.0f },
        { "amp.road-combo-40", "Drive for the blues", "Drive at 6: rolls back to clean with the guitar; Fender 1x12", "guitar", { { "channel", 1.0f }, { "drive", 6.0f }, { "treble", 7.5f }, { "bass", 5.0f }, { "middle", 8.0f }, { "master", 4.0f }, { "reverb", 3.0f }, { "presence", 6.0f } }, -16.5f, false, 0.0f },
        { "amp.road-combo-40", "More Drive, singing", "Long notes over the band; Fender 1x12", "guitar", { { "channel", 2.0f }, { "drive", 8.0f }, { "treble", 6.5f }, { "bass", 4.5f }, { "middle", 9.0f }, { "master", 3.5f }, { "reverb", 4.0f }, { "presence", 5.0f } }, -17.9f, false, 2.0f },
        { "amp.block-letter-two", "Tight metal rhythm", "Lead, gain held back, resonance up; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 5.0f }, { "low2", 5.0f }, { "mid2", 4.0f }, { "high2", 5.5f }, { "post2", 3.5f }, { "resonance2", 6.0f }, { "presence2", 5.5f } }, -9.8f, true, 0.0f },
        { "amp.block-letter-two", "Rhythm with Crunch", "Hard rock chords from the other channel; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "crunch", 1.0f }, { "gain1", 7.0f }, { "low1", 5.0f }, { "mid1", 6.0f }, { "high1", 6.0f }, { "post1", 4.0f }, { "resonance1", 4.0f }, { "presence1", 5.0f } }, -9.4f, false, 0.0f },
        { "amp.block-letter-two", "Clean before the riff", "Rhythm without Crunch, Bright on; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "bright", 1.0f }, { "crunch", 0.0f }, { "gain1", 4.0f }, { "low1", 5.5f }, { "mid1", 5.0f }, { "high1", 5.5f }, { "post1", 6.0f }, { "resonance1", 3.0f }, { "presence1", 5.0f } }, -4.9f, false, 0.0f },
        { "amp.cold-steel-100", "Red, cold and fast", "Hollow middle, treble up: cold and dry metal; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 8.0f }, { "master2", 3.5f }, { "treble", 7.5f }, { "middle", 2.0f }, { "bass", 6.5f }, { "presence", 6.5f } }, -14.7f, true, 0.0f },
        { "amp.cold-steel-100", "Red, less of it", "Crunch with a dry attack; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 4.5f }, { "master2", 4.0f }, { "treble", 5.5f }, { "middle", 7.0f }, { "bass", 5.0f }, { "presence", 4.0f } }, -8.2f, false, 0.0f },
        { "amp.cold-steel-100", "Green, glass", "Clean transistors and springs; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "gain1", 4.5f }, { "master1", 6.0f }, { "treble", 5.0f }, { "middle", 6.0f }, { "bass", 6.0f }, { "presence", 3.5f }, { "reverb", 6.0f } }, 2.7f, false, 0.0f },
        { "amp.two-ten-40", "Wide chorus, clean", "Fixed chorus between two loudspeakers; Roland 2x12", "guitar", { { "volume", 2.5f }, { "treble", 5.0f }, { "middle", 5.5f }, { "bass", 5.0f }, { "distortion", 0.0f }, { "reverb", 3.0f }, { "chorus", 3.0f } }, -5.4f, true, 0.0f },
        { "amp.two-ten-40", "Flat, for pedals", "No chorus, a dry and quick clean; Roland 2x12", "guitar", { { "volume", 2.5f }, { "treble", 4.0f }, { "middle", 7.0f }, { "bass", 4.5f }, { "distortion", 0.0f }, { "reverb", 1.0f }, { "chorus", 1.0f } }, -4.2f, false, 0.0f },
        { "amp.two-ten-40", "Distortion in the eighties", "Bright, distortion at 4, slow manual chorus; Roland 2x12", "guitar", { { "bright", 0.0f }, { "volume", 3.0f }, { "treble", 5.5f }, { "middle", 6.0f }, { "bass", 5.0f }, { "distortion", 4.0f }, { "reverb", 3.0f }, { "speed", 2.5f }, { "depth", 6.0f }, { "chorus", 2.0f } }, -13.7f, false, 0.0f },
    };
    return list;
}
