#include "Starts.h"

// First sounds of the two Strymon pedals that are here as a whole (effects/reverb/WeatherMap.cpp, effects/delay/ClockTower.cpp).
const std::vector<Start>& startsWholeStrymon()
{
    static const std::vector<Start> list {
        { "reverb.weather-map", "Cloud behind chords", "The Cloud machine: a long soft tail that gathers behind the hand", "guitar", { { "machine", 6.0f }, { "decay", 4.6f }, { "predelay", 25.0f }, { "mix", 26.0f }, { "tone", 5.0f }, { "mod", 4.5f }, { "diffusion", 7.5f } }, -0.7f, true, 0.0f },
        { "reverb.weather-map", "Octaves over the hall", "The Shimmer machine with an octave and a fifth that climb slowly", "guitar", { { "machine", 8.0f }, { "decay", 7.2f }, { "mix", 27.0f }, { "tone", 4.5f }, { "mod", 3.5f }, { "shift1", 25.0f }, { "shift2", 21.0f }, { "amount", 5.0f }, { "shimmermode", 2.0f } }, -0.5f, false, 0.0f },
        { "reverb.weather-map", "Combo springs", "The Spring machine, two coils behind a small amplifier's driver", "guitar", { { "machine", 3.0f }, { "decay", 5.0f }, { "predelay", 0.0f }, { "mix", 30.0f }, { "tone", 6.0f }, { "mod", 1.0f }, { "dwell", 1.0f }, { "springs", 1.0f } }, -0.8f, false, 0.0f },
        { "delay.clock-tower", "Tape behind the riff", "The dTape machine: a used tape, a few dark repeats", "guitar", { { "machine", 10.0f }, { "time", 400.0f }, { "repeats", 3.8f }, { "mix", 21.0f }, { "filter", 3.0f }, { "grit", 2.0f }, { "speed", 2.5f }, { "depth", 3.5f } }, -1.1f, true, 0.0f },
        { "delay.clock-tower", "Ice above the chords", "Slices of the echo an octave up, half smeared", "guitar", { { "machine", 4.0f }, { "time", 520.0f }, { "repeats", 5.0f }, { "mix", 20.0f }, { "filter", 3.0f }, { "grit", 0.0f }, { "speed", 2.0f }, { "depth", 2.0f }, { "smear", 5.0f }, { "interval", 27.0f }, { "slice", 1.0f }, { "blend", 5.5f } }, -0.5f, false, 0.0f },
        { "delay.clock-tower", "Echoes that step back", "The Duck machine: echoes wait until the hand rests", "guitar", { { "machine", 5.0f }, { "time", 375.0f }, { "repeats", 4.5f }, { "mix", 32.0f }, { "filter", 2.0f }, { "grit", 0.5f }, { "depth", 1.0f }, { "sensitivity", 4.0f }, { "release", 0.3f } }, -0.7f, false, 0.0f },
    };
    return list;
}
