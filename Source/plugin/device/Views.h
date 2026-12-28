#pragma once
// Which view of an instrument the player likes: the panel of the machine, or the simple view with the few controls one needs most. For each kind of
// instrument, kept with the app (PluginProcessor.cpp) as the names of those that are simple.
#include <juce_core/juce_core.h>

namespace device::views
{
bool simple (const juce::String& id); void setSimple (const juce::String& id, bool);
juce::String toText(); void fromText (const juce::String&);
}
