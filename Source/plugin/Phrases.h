#pragma once
#include "Compare.h"

// Something to listen to when nobody plays: eight seconds of plain strings, computed here, and the chords for the keys to go with them.
// Four bars at 120: a strum, a picked chord, a strum and a line of single notes; for a bass the roots with their octaves.
namespace phrases
{
compare::Phrase made (double rate, bool bass, float peakDb);
// The last phrase that was played or read, so that the next time begins at once. Three channels, as they enter the rig.
juce::File lastFile();
bool keep (const compare::Phrase&);
bool last (double rate, bool voice, compare::Phrase& to);       // false: there is none, or none for what is plugged in now
}
