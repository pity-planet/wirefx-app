#pragma once
// What a pedal, a switch or a knob on MIDI can be given to do: everything the engine knows, by the
// names of the screen. One list for the sheet of the Play page and for whoever else asks.
#include "PluginProcessor.h"

class RigEditor;

namespace miditargets
{
// "Scene 2, Chorus", "Looper: Record", "On / off". Without the effect it belongs to.
juce::String name (const RigEditor&, const mr::Binding&);
// Whether it is a press that counts, or a way from one end to the other.
bool isPress (const mr::Binding&);
// Fills a menu. The item with the number first + i stands for list[i].
void fill (const RigEditor&, juce::PopupMenu&, std::vector<mr::Binding>& list, int first);
// What is said when a controller has been learned: what it does, where, and what else it does there.
juce::String learned (const RigEditor&, const mr::Binding&);
// Takes them away, says so, and offers to put them back.
void forget (RigEditor&, const std::vector<mr::Binding>&);
}
