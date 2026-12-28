#include "Starts.h"

// Settings to begin with for the Marshalls with several channels: JCM2000 DSL100, JVM410H and JCM900 4100 (LaneTwinLead, LaneQuadLead,
// LaneNineties). The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedMarshallA()
{
    static const std::vector<Start> list {
        { "amp.twin-lead-100", "Crunch that cleans up", "Classic Crunch: clean when you play softly; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "mode1", 1.0f }, { "gain1", 5.0f }, { "volume1", 5.0f }, { "treble", 5.5f }, { "middle", 6.0f }, { "bass", 5.0f }, { "presence", 4.5f } }, -7.6f, true, 0.0f },
        { "amp.twin-lead-100", "Lead 1 rhythm, Deep on", "Ultra Gain, gain at 5, for riffs with weight; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "mode2", 0.0f }, { "gain2", 5.0f }, { "volume2", 4.5f }, { "treble", 5.5f }, { "middle", 5.0f }, { "bass", 4.5f }, { "presence", 4.5f }, { "deep", 1.0f } }, -10.3f, false, 0.0f },
        { "amp.twin-lead-100", "Lead 2 with springs", "Ultra Gain, mids up: long notes that sing; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "mode2", 1.0f }, { "gain2", 6.0f }, { "volume2", 4.5f }, { "treble", 5.0f }, { "middle", 7.5f }, { "bass", 5.0f }, { "presence", 4.0f }, { "reverb2", 4.0f } }, -9.2f, false, 2.0f },
        { "amp.quad-lead-100", "Crunch orange", "Three stages, gain at 6: chords with bite; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "mode2", 1.0f }, { "gain2", 6.0f }, { "treble2", 5.5f }, { "middle2", 6.0f }, { "bass2", 5.0f }, { "volume2", 6.0f }, { "masterOne", 4.0f } }, -3.6f, true, 0.0f },
        { "amp.quad-lead-100", "OD1 orange, tight rhythm", "Resonance up: palm mutes keep their shape; Marshall 4x12", "guitar", { { "channel", 2.0f }, { "mode3", 1.0f }, { "gain3", 4.0f }, { "treble3", 5.5f }, { "middle3", 5.0f }, { "bass3", 4.5f }, { "volume3", 4.0f }, { "masterOne", 4.0f }, { "resonance", 6.0f }, { "presence", 5.0f } }, -12.2f, false, 0.0f },
        { "amp.quad-lead-100", "Clean green with its room", "Reverb at 6: wide chords and arpeggios; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "mode1", 0.0f }, { "gain1", 5.0f }, { "treble1", 6.0f }, { "middle1", 4.5f }, { "bass1", 5.0f }, { "reverb1", 6.0f }, { "masterOne", 4.0f } }, 2.5f, false, 0.0f },
        { "amp.nineties-lead-100", "Channel B, dry and hard", "Half its gain: fast riffs, chords cut short; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 5.0f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 6.0f }, { "presence", 4.0f }, { "master2", 5.0f } }, -6.4f, true, 0.0f },
        { "amp.nineties-lead-100", "Channel A, clean, springs", "Gain low, reverb at 5: bright and close; Marshall 4x12", "guitar", { { "channel", 0.0f }, { "gain1", 3.5f }, { "treble", 5.0f }, { "middle", 6.0f }, { "bass", 6.0f }, { "presence", 3.0f }, { "master1", 7.0f }, { "reverb1", 5.0f } }, -0.7f, false, 0.0f },
        { "amp.nineties-lead-100", "Channel B, up for solos", "Gain at 8 with some springs behind it; Marshall 4x12", "guitar", { { "channel", 1.0f }, { "gain2", 8.0f }, { "treble", 5.0f }, { "middle", 7.5f }, { "bass", 6.0f }, { "presence", 4.0f }, { "master2", 5.0f }, { "reverb2", 3.5f } }, -8.2f, false, 2.0f },
    };
    return list;
}
