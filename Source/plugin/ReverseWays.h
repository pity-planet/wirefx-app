#pragma once
// The four ways of the Reverse Lab and the sounds each of them has: which block makes it, what is set in it so that it is that
// way, and which of its controls are the four of the page. Also the words under which a search finds the reverse effects.
#include "../dsp/core/Effect.h"
#include <juce_core/juce_core.h>

#include <array>
#include <utility>
#include <vector>

namespace reverse
{
enum Way { rise, flip, before, anchor };
struct About { const char* name; const char* does; const char* use; };      // use: played now, for a recorded clip, or for a loop
const std::array<About, 4>& ways();

struct Voice
{
    Way way; const char* name; const char* effectId; const char* about;
    std::vector<std::pair<const char*, float>> fixed;                       // what makes it this one; the first of them tells it from other uses of the same block
    const char* time; const char* rise; const char* mix; const char* tail;  // the four controls; "": it has none
    std::vector<const char*> more;                                          // shown below them
    const char* behind = "";                                                // a second block after it
    std::vector<std::pair<const char*, float>> behindSet {};
};
const std::vector<Voice>& voices();
std::vector<int> voicesOf (Way);
// Which of them this block is as it is set now, -1: none.
int voiceOf (const mr::EffectInfo&, const std::vector<float>& values);

int  indexOf (const mr::EffectInfo&, const char* param);                    // -1: it has no such control
// The rule for the lows of an instrument, measured in Tests/ReverseTest --lows. 0 guitar, 1 bass, 2 synthesizer.
void setLows (const mr::EffectInfo&, Way, int instrument, std::vector<float>& values);
// Where the page begins with this one: the start for that instrument if there is one, then what is fixed, then the lows.
std::vector<float> valuesFor (const mr::Registry&, const Voice&, int instrument, float& levelDb);

juce::StringArray words (const std::string& effectId);                      // under which a search finds it as well
juce::String startsIn (const mr::EffectInfo&);                              // "starts in Reverse", when its suggested sound is one of several modes and that one is backward
}
