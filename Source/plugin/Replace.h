#pragma once
// Another effect in the place of one: what changes with it and what is given up, so that it can be
// said before the click and after it. Undo brings all of it back in one step.
#include "PluginProcessor.h"

class RigEditor;

struct Swap
{
    mr::BlockId block = 0, cabinet = 0;        // cabinet: the one that follows an amp and changes as well, 0: none
    std::string to, cabinetTo;
    mr::ReplaceCost cost;                      // of both
};

// The cabinet that belongs to an amp: the next one on its row. nullptr: there is none.
const mr::BlockState* cabinetBehind (const std::vector<mr::BlockState>&, mr::BlockId amp);
// Which dial of the new effect does what this one of the old one did: tone, mix, time and the like by their names, of the channel that plays; and the
// leading dial after the leading one, but only for the controls that move it (lead): how much gain or level is right differs from one device to the next. -1: none.
struct Follow { std::vector<int> values, controls; };
Follow followed (const mr::EffectInfo& from, const std::vector<float>& set, const mr::EffectInfo& to, const std::vector<float>& start);
// to empty: the new effect is not chosen yet.
Swap swapOf (const RigEditor&, mr::BlockId, const std::string& to);

namespace words
{
juce::String control (const mr::Binding&);                             // "Macro 2", "CC 21"
juce::String givenUp (const mr::ReplaceCost&);                         // "Macro 2, CC 21, its file". Empty: nothing
juce::String before (const RigEditor&, const Swap&);                   // for the foot of the list, up to three lines
juce::String after (const mr::ReplaceCost&, const juce::String& old);  // for the message with Undo
}
