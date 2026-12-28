#pragma once
// The microphones in front of a cabinet, to be placed by hand.
//
// At the left the cabinet from the front, with the loudspeakers it really has: number, size and arrangement come from
// the same table as its sound. At the right the loudspeaker that is heard, cut open and seen from the side, and the
// microphones before it. Pulled up or down a microphone goes across the cone (Position), sideways away from it
// (Distance, on a scale that has more room for the first centimetres, as the dial), at its handle it is turned (Angle).
//
// What a place does is said in words, and the words are measured: they compare the response of the effect with that
// of the place the microphone was taken from (Context::picture). Only the room is told from the settings.
//
// Where ports and horns sit in the front is not in any table: they are drawn where there is room for them.
#include "Stage.h"

namespace mr::cab { class Source; }

namespace device
{
// A box and its loudspeakers in metres, measured from the upper left corner of the front. Follows Source::measure() in Model.cpp.
struct CabinetFront
{
    struct Cone { juce::Point<float> at; bool other = false; };           // other: of the second type, where a box holds two
    std::vector<Cone> cones;                                              // the first one is the one with the microphone
    float width = 0.5f, height = 0.5f, depth = 0.3f, frame = 0.3f, cone = 0.13f, chassis = 0.0f, grille = 0.03f, open = 0.0f;
    bool oval = false, folded = false, rear = false, vented = false, angled = false;
    juce::Rectangle<float> horn; std::vector<juce::Rectangle<float>> ports;
    CabinetFront() = default;
    explicit CabinetFront (const mr::cab::Source&);
};

// What moving a microphone has changed, from two pictures of the response (30 Hz to 16 kHz, -1..1 for -24..24 dB).
// distance: how many times as far away as before.
juce::StringArray wordsFor (const std::vector<float>& before, const std::vector<float>& after, float distance, bool roomHeard);
} // namespace device
