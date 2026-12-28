#pragma once
// Files of the player's that are no longer where a rig says: looked for by their name in the folder of samples taken in the app and
// in the last folders something was loaded from, with what lies below them. The rig keeps the path it has.
#include <juce_core/juce_core.h>

namespace lost
{
juce::File samples();                               // where samples taken in the app are kept
void remember (const juce::StringArray& files);     // their folders are looked through from now on
juce::File find (const juce::String& path);         // none: nobody knows
void listen();                                      // the instruments and the players of files ask here from now on

inline juce::File testFolder;                       // tests: everything happens in there
} // namespace lost
