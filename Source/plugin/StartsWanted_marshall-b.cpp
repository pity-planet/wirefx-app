#include "Starts.h"

// Settings to begin with for the Marshall 1959 / 1987, 1962, 1974 and 2205/2210 (LaneLoudness, LaneBreaker, LaneEighteen, LaneSplit). The levels are
// written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedMarshallB()
{
    static const std::vector<Start> list {
        { "amp.london-lead", "Classic rock, turned up", "1959 of 1967, high jack of I: chords that growl; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "model", 0.0f }, { "volumeI", 7.0f }, { "treble", 6.0f }, { "middle", 7.0f }, { "bass", 3.0f }, { "presence", 5.0f } }, -12.9f, true, 0.0f },
        { "amp.london-lead", "Jumped, for solos", "1959 of 1970, I and II by cable: more body; Marshall 4x12", "guitar", { { "channel", 4.0f }, { "model", 1.0f }, { "volumeI", 7.5f }, { "volumeII", 7.0f }, { "treble", 6.0f }, { "middle", 7.5f }, { "bass", 3.0f }, { "presence", 4.0f } }, -13.4f, false, 0.0f },
        { "amp.london-lead", "50 watts, open chords", "1987, high jack of I: gives way sooner; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "model", 3.0f }, { "volumeI", 7.0f }, { "treble", 5.5f }, { "middle", 7.0f }, { "bass", 3.0f }, { "presence", 4.5f } }, -14.6f, false, 0.0f },
        { "amp.london-lead", "Low jack, for pedals", "Channel II at half the signal: round and clean; Marshall 4x12", "guitar", { { "channel", 3.0f }, { "model", 0.0f }, { "volumeII", 4.8f }, { "treble", 6.5f }, { "middle", 5.0f }, { "bass", 4.5f }, { "presence", 4.5f } }, -1.4f, false, 0.0f },
        { "amp.london-breaker-45", "Blues lead, all of it", "The volume near its end: it sings and sags; Vox 2x12", "guitar", { { "channel", 0.0f }, { "volumeI", 9.2f }, { "treble", 5.5f }, { "middle", 8.0f }, { "bass", 3.0f }, { "presence", 3.5f } }, -14.4f, true, 0.0f },
        { "amp.london-breaker-45", "Tremolo, slow ballad", "Channel II, where the tremolo is deep; Vox 2x12", "guitar", { { "channel", 2.0f }, { "volumeII", 6.8f }, { "treble", 6.0f }, { "middle", 5.0f }, { "bass", 4.0f }, { "presence", 4.0f }, { "pedal", 1.0f }, { "intensity", 8.0f }, { "speed", 1.0f } }, -2.8f, false, 0.0f },
        { "amp.london-breaker-45", "Clean until you dig in", "The reissue at its edge, bright on soft strings; Vox 2x12", "guitar", { { "channel", 0.0f }, { "build", 1.0f }, { "volumeI", 7.0f }, { "treble", 6.5f }, { "middle", 5.0f }, { "bass", 4.5f }, { "presence", 5.0f } }, -11.7f, false, 0.0f },
        { "amp.london-eighteen", "Small amp, wide open", "Both halves of the first tube, no tone network; 1x12", "guitar", { { "channel", 0.0f }, { "volumeNormal", 7.6f }, { "toneNormal", 6.5f } }, -15.0f, true, 0.0f },
        { "amp.london-eighteen", "Throbbing tremolo", "A tube starves the first stage in time; 1x12", "guitar", { { "channel", 2.0f }, { "volumeTremolo", 6.2f }, { "toneTremolo", 6.0f }, { "speed", 3.0f }, { "intensity", 4.0f }, { "pedal", 1.0f } }, -11.5f, false, 0.0f },
        { "amp.london-eighteen", "Low jack, chime", "One half only, tone open: clean arpeggios; 1x12", "guitar", { { "channel", 1.0f }, { "volumeNormal", 5.0f }, { "toneNormal", 8.0f } }, -8.1f, false, 0.0f },
        { "amp.split-lead", "Boost, hard rock rhythm", "Diodes and tubes, tight in the low end; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "volumeNormal", 0.0f }, { "gain", 7.5f }, { "volumeBoost", 7.0f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 6.0f }, { "master", 7.0f }, { "presence", 5.0f } }, -14.6f, true, 0.0f },
        { "amp.split-lead", "Normal, clean with springs", "Bright and firm, a little reverb; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "volumeNormal", 4.6f }, { "trebleNormal", 5.0f }, { "bassNormal", 6.5f }, { "reverb", 4.0f }, { "master", 7.0f }, { "presence", 4.0f } }, -8.3f, false, 0.0f },
        { "amp.split-lead", "Boost, long lead", "100 W head, gain far up, some reverb; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "model", 1.0f }, { "volumeNormal", 0.0f }, { "gain", 9.2f }, { "volumeBoost", 7.5f }, { "treble", 5.0f }, { "middle", 8.0f }, { "bass", 5.5f }, { "reverb", 3.0f }, { "master", 6.5f }, { "presence", 4.5f } }, -17.6f, false, 0.0f },
    };
    return list;
}
