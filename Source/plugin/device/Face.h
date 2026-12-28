#pragma once
// The sign of a device: its outline, its knobs and its switch where the original has them, in its own
// colour. Flat, in one piece; what is a knob on the original is a hole here, and the light of the effect
// shines through it, so that the sign answers what is played as well. Black devices are drawn in line,
// in the colour of their lettering. What never was a box - the programs of a multi-effects unit, a
// plug-in - gets the sign of what it does. No gradients, no shadows, no logo, no lettering.
#include "../../dsp/core/Effect.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace device
{
struct Context;
// For the chain, the lists and what is carried by the mouse.
void miniature (juce::Graphics&, juce::Rectangle<float>, const mr::EffectInfo&, float alpha = 1.0f);
// Large, beside its name: the knobs have their needles, as they stand just now.
void portrait (juce::Graphics&, juce::Rectangle<float>, const Context&, float alpha = 1.0f);
void signOf (juce::Graphics&, juce::Rectangle<float>, const std::string& category, float alpha = 1.0f);      // of a whole category
float portraitAspect (const mr::EffectInfo&);            // width / height
}
