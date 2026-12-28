#include "Starts.h"

// First sounds of the five whole pedals of dsp/effects/strymon.
const std::vector<Start>& startsWantedF02Strymon()
{
    static const std::vector<Start> list {
        { "modulation.tide-and-tank", "Brown bias and springs", "The bias tremolo behind two springs, like an old combo", "guitar", { { "tremolo", 1.0f }, { "intensity", 5.5f }, { "speed", 4.4f }, { "reverb", 0.0f }, { "mix", 6.1f }, { "decay", 5.0f }, { "color", 5.5f } }, 1.1f, true, 0.0f },
        { "modulation.tide-and-tank", "Slow light and dark", "The harmonic tremolo turns slowly in front of the hall", "guitar", { { "tremolo", 0.0f }, { "intensity", 8.0f }, { "speed", 1.6f }, { "reverb", 2.0f }, { "mix", 6.9f }, { "decay", 6.8f }, { "color", 5.0f }, { "predelay", 20.0f } }, -1.1f, false, 0.0f },
        { "modulation.tide-and-tank", "Spy at the harbour", "The photocell chops, the plate stays: for low lines", "guitar", { { "tremolo", 2.0f }, { "intensity", 8.5f }, { "speed", 6.4f }, { "reverb", 1.0f }, { "mix", 6.4f }, { "decay", 4.5f }, { "color", 6.0f }, { "order", 1.0f } }, 5.3f, false, 0.0f },
        { "modulation.twelve-winds", "Large box chorus", "The dBucket mode, slow and mostly wet", "guitar", { { "machine", 0.0f }, { "speed", 0.7f }, { "depth", 5.0f }, { "chorusmode", 0.0f }, { "chorusmix", 60.0f } }, 0.8f, true, 0.0f },
        { "modulation.twelve-winds", "Organ on the stage", "Rotary with some drive, the horn close to the ears", "guitar", { { "machine", 2.0f }, { "speed", 1.6f }, { "depth", 6.0f }, { "preamp", 4.0f }, { "horn", 6.5f }, { "pace", 1.0f } }, -0.4f, false, 0.0f },
        { "modulation.twelve-winds", "Bass on six stages", "The six-stage phaser, slow and shallow: the lows stay", "bass", { { "machine", 4.0f }, { "speed", 0.35f }, { "depth", 4.0f }, { "phasermode", 2.0f }, { "phaserregen", 3.0f }, { "phaserroom", 9.0f } }, -0.7f, false, 0.0f },
        { "drive.four-weirs", "Open and mild", "The Low channel where hard strokes begin to break", "guitar", { { "drive", 3.4f }, { "gain", 0.0f }, { "bass", 5.0f }, { "middle", 5.0f }, { "treble", 5.0f }, { "presence", 1.0f } }, 0.0f, true, 0.0f },
        { "drive.four-weirs", "Singing lead", "The High channel with Push, long notes that do not fall apart", "guitar", { { "drive", 7.0f }, { "gain", 1.0f }, { "push", 1.0f }, { "bass", 4.5f }, { "middle", 6.0f }, { "treble", 5.5f }, { "presence", 0.0f }, { "noise", 3.0f } }, -12.2f, false, 0.0f },
        { "drive.two-suns", "Texas alone", "Channel A for blues: a hump in the middle, soft at the edges", "guitar", { { "a", 1.0f }, { "drivea", 3.5f }, { "tonea", 5.0f }, { "ona", 1.0f }, { "onb", 0.0f } }, -7.8f, true, 0.0f },
        { "drive.two-suns", "Germanium into two stages", "Both channels in a row, thick and round", "guitar", { { "a", 0.0f }, { "drivea", 3.0f }, { "tonea", 5.0f }, { "levela", 4.6f }, { "b", 0.0f }, { "driveb", 3.0f }, { "toneb", 4.5f }, { "ona", 1.0f }, { "onb", 1.0f }, { "bright", 0.0f } }, -19.7f, false, 0.0f },
        { "drive.two-suns", "Boost without the lows", "Treble, Tone half up: 8 dB more into an amp that nearly breaks", "guitar", { { "a", 2.0f }, { "drivea", 4.5f }, { "tonea", 5.0f }, { "ona", 1.0f }, { "onb", 0.0f } }, -1.5f, false, 8.0f },
        { "amp.three-and-room", "Clean combo in a room", "Round with cabinet A, a medium room around it", "guitar", { { "amp", 0.0f }, { "cab", 0.0f }, { "drive", 3.0f }, { "bass", 4.5f }, { "middle", 5.0f }, { "treble", 5.5f }, { "room", 2.5f }, { "roomsize", 1.0f } }, -2.1f, true, 0.0f },
        { "amp.three-and-room", "Jangle", "Chime with its two blue speakers, just before it breaks", "guitar", { { "amp", 1.0f }, { "cab", 0.0f }, { "drive", 2.0f }, { "bass", 4.0f }, { "middle", 5.0f }, { "treble", 5.0f }, { "room", 2.0f }, { "roomsize", 0.0f } }, -3.2f, false, 0.0f },
        { "amp.three-and-room", "Four by twelve, two o'clock", "Punch at the place where the original ends, in a large room", "guitar", { { "amp", 2.0f }, { "cab", 0.0f }, { "drive", 6.5f }, { "bass", 4.5f }, { "middle", 6.0f }, { "treble", 5.0f }, { "room", 2.5f }, { "roomsize", 2.0f } }, -7.7f, false, 0.0f },
    };
    return list;
}
