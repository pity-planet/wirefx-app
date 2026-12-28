#include "Starts.h"

// Settings to begin with for the EVH 5150III, the two black Fender combos and the two Vox amplifiers with everything they have (LaneStriped,
// LaneBlackCombo, LaneChapel). The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWholeAmpsB()
{
    static const std::vector<Start> list {
        { "amp.striped-three", "Red rhythm, tight mutes", "Channel Three with the gain at 4; Marshall 4x12", "guitar", { { "channel", 2.0f }, { "gain3", 4.0f }, { "low3", 5.0f }, { "mid3", 5.0f }, { "high3", 5.5f }, { "presence3", 4.5f }, { "volume3", 4.5f } }, -10.8f, true, 0.0f },
        { "amp.striped-three", "Blue crunch", "Channel Two: hard rock chords that ring; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 5.0f }, { "low2", 5.0f }, { "mid2", 6.5f }, { "high2", 5.5f }, { "presence2", 4.5f }, { "volume2", 5.0f } }, -11.0f, false, 0.0f },
        { "amp.striped-three", "Green, as clean as it gets", "Channel One, volume all the way up, gain low; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "gain1", 2.5f }, { "low1", 5.0f }, { "mid1", 6.0f }, { "high1", 5.0f }, { "presence1", 5.0f }, { "volume1", 10.0f } }, -8.6f, false, 0.0f },
        { "amp.black-combo-22", "Edge with some springs", "Clean when you play softly, grit when you dig in; Fender 1x12", "guitar", { { "channel", 1.0f }, { "volume2", 5.2f }, { "treble2", 6.0f }, { "bass2", 3.5f }, { "reverb", 3.0f }, { "intensity", 0.0f } }, -15.3f, true, 0.0f },
        { "amp.black-combo-22", "Slow tremolo", "Clean, slow and deep, springs behind it; Fender 1x12", "guitar", { { "channel", 1.0f }, { "volume2", 3.8f }, { "treble2", 6.0f }, { "bass2", 4.5f }, { "reverb", 4.0f }, { "speed", 2.0f }, { "intensity", 6.5f } }, -9.2f, false, 0.0f },
        { "amp.black-combo-22", "Normal channel, cranked", "Dry and thick breakup for blues solos; Fender 1x12", "guitar", { { "channel", 0.0f }, { "volume1", 9.0f }, { "treble1", 6.5f }, { "bass1", 2.5f } }, -17.0f, false, 2.0f },
        { "amp.black-combo-85", "Wide clean with springs", "Plenty of headroom, reverb at 4; Fender 2x12", "guitar", { { "channel", 1.0f }, { "bright2", 0.0f }, { "volume2", 3.8f }, { "treble2", 6.0f }, { "middle2", 5.5f }, { "bass2", 4.0f }, { "reverb", 4.0f }, { "intensity", 0.0f } }, -2.9f, true, 0.0f },
        { "amp.black-combo-85", "Surf, dripping", "Bright on, reverb far up for staccato lines; Fender 2x12", "guitar", { { "channel", 1.0f }, { "bright2", 1.0f }, { "volume2", 3.5f }, { "treble2", 7.0f }, { "middle2", 4.0f }, { "bass2", 4.0f }, { "reverb", 7.0f }, { "intensity", 0.0f } }, -7.8f, false, 0.0f },
        { "amp.black-combo-85", "Quick tremolo", "Vibrato at speed 6 over held chords; Fender 2x12", "guitar", { { "channel", 1.0f }, { "volume2", 3.6f }, { "treble2", 5.5f }, { "middle2", 6.0f }, { "bass2", 4.5f }, { "reverb", 3.0f }, { "speed", 6.0f }, { "intensity", 5.5f } }, 0.3f, false, 0.0f },
        { "amp.chapel-thirty", "Chime at the edge", "Top Boost: bright chords that bark when hit; Vox 2x12", "guitar", { { "channel", 1.0f }, { "topBoost", 1.0f }, { "volumeBrilliant", 4.6f }, { "treble", 6.0f }, { "bass", 4.5f }, { "cut", 4.0f } }, -14.6f, true, 0.0f },
        { "amp.chapel-thirty", "The old vibrato", "Vib/Trem channel, medium speed: the pitch wavers; Vox 2x12", "guitar", { { "channel", 3.0f }, { "vibTrem", 0.0f }, { "speed", 1.0f }, { "volumeVib", 6.5f }, { "cut", 2.0f }, { "depth", 6.0f } }, -8.0f, false, 0.0f },
        { "amp.chapel-thirty", "Both channels, jumped", "Normal for the body, Brilliant for the edge; Vox 2x12", "guitar", { { "channel", 2.0f }, { "topBoost", 0.0f }, { "volumeNormal", 6.0f }, { "volumeBrilliant", 7.0f }, { "cut", 3.0f } }, -13.7f, false, 0.0f },
        { "amp.chapel-fifteen", "One pentode, turned up", "Channel II with Brilliance on: open crunch; Vox 1x12", "guitar", { { "channel", 0.0f }, { "volumeNormal", 5.5f }, { "brilliance", 1.0f }, { "cut", 4.0f } }, -16.5f, true, 0.0f },
        { "amp.chapel-fifteen", "Tremolo, slow", "Channel I with the switch on Tremolo; Vox 1x12", "guitar", { { "channel", 1.0f }, { "vibTrem", 1.0f }, { "speed", 0.0f }, { "volumeVib", 6.0f }, { "cut", 2.5f }, { "depth", 8.0f } }, -7.8f, false, 0.0f },
    };
    return list;
}
