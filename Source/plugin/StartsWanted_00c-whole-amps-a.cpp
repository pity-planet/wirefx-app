#include "Starts.h"

// Settings to begin with for the amplifiers with several channels (LaneAmp.h). The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& startsWantedWholeAmpsA()
{
    static const std::vector<Start> list {
        { "amp.rapture-three", "Red channel, hard rock", "Structure high, tight and polished; Bogner 4x12", "guitar", { { "channel", 2.0f }, { "gain3", 5.5f }, { "bass", 5.0f }, { "middle", 6.0f }, { "treble", 5.0f }, { "volume3", 5.0f } }, -21.0f, true, 0.0f },
        { "amp.rapture-three", "Blue in Plexi mode", "Two stages left: open sixties crunch; Bogner 4x12", "guitar", { { "channel", 1.0f }, { "plexi", 1.0f }, { "gain2", 8.5f }, { "pre2", 1.0f }, { "volume2", 8.5f }, { "bass", 6.0f }, { "middle", 7.0f }, { "treble", 5.0f }, { "excursionA", 2.0f } }, -15.0f, false, 0.0f },
        { "amp.rapture-three", "Green, clean and wide", "First channel with the bright switch on B1; Bogner 4x12", "guitar", { { "channel", 0.0f }, { "gain1", 5.0f }, { "pre1", 1.0f }, { "bass1", 4.0f }, { "middle1", 6.0f }, { "treble1", 5.0f }, { "volume1", 8.0f } }, 0.8f, false, 0.0f },
        { "amp.thick-british-two", "Thick crunch", "Dirty channel at five: big open chords; Orange 4x12", "guitar", { { "channel", 1.0f }, { "gain", 5.0f }, { "treble", 5.5f }, { "middle", 6.0f }, { "bass", 5.0f }, { "volume", 6.5f }, { "reverb", 0.0f } }, -8.6f, true, 0.0f },
        { "amp.thick-british-two", "Clean with springs", "Clean channel and its valve reverb; Orange 4x12", "guitar", { { "channel", 0.0f }, { "volumeClean", 5.5f }, { "trebleClean", 5.5f }, { "bassClean", 4.5f }, { "reverb", 5.5f } }, -0.7f, false, 0.0f },
        { "amp.thick-british-two", "Doom at bedroom level", "Gain and bass up, attenuator on, half power; Orange 4x12", "guitar", { { "channel", 1.0f }, { "gain", 8.5f }, { "treble", 4.5f }, { "middle", 6.5f }, { "bass", 7.0f }, { "volume", 8.0f }, { "attenuate", 1.0f }, { "attenuator", 3.5f }, { "half", 1.0f }, { "reverb", 0.0f } }, -13.2f, false, 0.0f },
        { "amp.cascade-four-three", "Tight riff, V on the EQ", "Lead channel, bass low, mid slider down; Mesa 1x12", "guitar", { { "channel", 2.0f }, { "gain3", 7.0f }, { "treble3", 7.5f }, { "bass3", 1.5f }, { "middle3", 4.0f }, { "driveLead", 6.0f }, { "presence3", 5.0f }, { "eqOn", 1.0f }, { "eq80", 7.0f }, { "eq240", 5.0f }, { "eq750", 2.5f }, { "eq2200", 6.0f }, { "eq6600", 6.5f } }, -10.2f, true, 0.0f },
        { "amp.cascade-four-three", "Liquid lead", "Lead with Fat pulled, mids in, a little reverb; Mesa 1x12", "guitar", { { "channel", 2.0f }, { "gain3", 7.5f }, { "fat3", 1.0f }, { "treble3", 6.5f }, { "bass3", 2.0f }, { "middle3", 7.0f }, { "driveLead", 7.5f }, { "presence3", 3.0f }, { "reverb", 4.0f } }, -9.1f, false, 2.0f },
        { "amp.cascade-four-three", "Rhythm 1, clean", "Bright pulled and some springs: glassy chords; Mesa 1x12", "guitar", { { "channel", 0.0f }, { "gain1", 4.0f }, { "bright1", 1.0f }, { "treble1", 6.0f }, { "bassR", 4.0f }, { "middleR", 5.0f }, { "master1", 5.0f }, { "output", 3.5f }, { "reverb", 4.0f } }, -8.6f, false, 0.0f },
        { "amp.three-lane-100", "Modern heavy rhythm", "Channel 3 Modern, gain held back so riffs stay tight; Mesa 4x12", "guitar", { { "channel", 2.0f }, { "mode3", 2.0f }, { "gain3", 5.5f }, { "treble3", 6.0f }, { "middle3", 5.0f }, { "bass3", 3.0f }, { "presence3", 5.0f } }, -10.3f, true, 0.0f },
        { "amp.three-lane-100", "Raw on the edge", "Channel 2 Raw, little gain, tube rectifier; Mesa 4x12", "guitar", { { "channel", 1.0f }, { "mode2", 0.0f }, { "gain2", 3.0f }, { "treble2", 6.0f }, { "middle2", 7.0f }, { "bass2", 4.0f }, { "presence2", 5.0f }, { "rect", 0.0f } }, -0.1f, false, 0.0f },
        { "amp.three-lane-100", "Channel 1, plain clean", "Clean mode for chords and pedals; Mesa 4x12", "guitar", { { "channel", 0.0f }, { "mode1", 0.0f }, { "gain1", 4.0f }, { "treble1", 5.5f }, { "middle1", 6.0f }, { "bass1", 4.0f }, { "presence1", 5.0f }, { "master1", 7.0f } }, 3.9f, false, 0.0f },
    };
    return list;
}
