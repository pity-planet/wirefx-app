#include "Starts.h"

// Settings to begin with for the Fender Dual Showman 6G14-A, the A-Designs REDDI and the Darkglass Microtubes B7K V2 (LaneShowHead, RedIron, ObeliskPreamp). The levels are fitted by StartsTest --fit.
const std::vector<Start>& startsWantedR01Amps()
{
    static const std::vector<Start> list {
        { "amp.show-head-85", "Surf, loud and hollow", "Vibrato channel at rest, spring reverb in front; Fender 2x15", "guitar", { { "channel", 1.0f }, { "volume2", 6.0f }, { "treble2", 7.0f }, { "bass2", 5.0f }, { "presence", 6.0f }, { "intensity", 0.0f } }, -15.0f, true, 0.0f },
        { "amp.show-head-85", "Lows against highs", "Slow harmonic vibrato under open chords; Fender 2x15", "guitar", { { "channel", 1.0f }, { "volume2", 5.0f }, { "treble2", 6.0f }, { "bass2", 5.5f }, { "speed", 3.0f }, { "intensity", 7.0f } }, -6.7f, false, 0.0f },
        { "amp.show-head-85", "Normal, wide and clean", "The straight channel with room to spare; Fender 2x15", "guitar", { { "channel", 0.0f }, { "volume1", 5.0f }, { "treble1", 6.0f }, { "bass1", 4.5f }, { "presence", 5.0f } }, -7.8f, false, 0.0f },
        { "amp.red-brick", "Thick, straight to the desk", "Level low: tube and iron hold the peaks", "bass", { { "output", 1.5f } }, 0.5f, true, 0.0f },
        { "amp.red-brick", "Open", "Level high: clear top, the iron only in the lowest notes", "bass", { { "output", 10.0f } }, -15.8f, false, 0.0f },
        { "drive.obelisk", "Grit over clean lows", "A little drive under the fingers, lows from the clean side", "bass", { { "blend", 5.0f }, { "level", 6.0f }, { "drive", 3.5f }, { "low", 2.0f }, { "high-mid", 2.0f }, { "grunt", 1.0f }, { "attack", 1.0f } }, -1.1f, true, 0.0f },
        { "drive.obelisk", "Pick, modern metal", "Thin into the clipper, attack up, mids at 500 Hz pulled back", "bass", { { "blend", 6.5f }, { "level", 6.5f }, { "drive", 6.5f }, { "low", 3.0f }, { "low-mid", -3.0f }, { "high-mid", 4.0f }, { "treble", 1.0f }, { "grunt", 0.0f }, { "attack", 2.0f }, { "low-mid-at", 0.0f }, { "high-mid-at", 1.0f } }, -2.3f, false, 0.0f },
        { "drive.obelisk", "Wide wall", "Everything into the clipper, highs held back", "bass", { { "blend", 8.0f }, { "level", 6.0f }, { "drive", 5.0f }, { "low", 1.0f }, { "treble", -3.0f }, { "grunt", 2.0f }, { "attack", 0.0f } }, -2.7f, false, 0.0f },
    };
    return list;
}
