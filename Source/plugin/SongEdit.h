#pragma once
// What is done to a song on the page, without the page: several takes of one place, clips that are moved together,
// where there is room for them. Nothing here touches a file, and each function is one step of undo for its caller.
#include "Tracks.h"

namespace song
{
struct Where { int track = -1, clip = -1; bool operator== (const Where&) const = default; };

// What lies between two places, cut off at both; the track stays as it is.
std::vector<Clip> cut (const Track&, Frame from, Frame to);
void clear (Track&, Frame from, Frame to);

// A take for this stretch of the track. What was there stays beside it as another one; use: the new one is heard.
// The number of the choice, or -1 when nothing lay there: then the take simply stands on the track.
int  retake (Track&, Frame from, Frame to, Clip fresh, const juce::String& name, const juce::String& nameOfOld, bool use);
void choose (Track&, int choice, int version);                                // what is heard now is kept as it is, edits included
void keepOnly (Track&, int choice);                                           // the others are forgotten; their files stay
int  choiceAt (const Track&, Frame at);                                       // the smallest one around this place, -1: none

// Clips that are moved together, by so many frames and tracks. Two clips of one track never lie over each other.
bool fits (const State&, const std::vector<Where>&, Frame by, int tracks, bool copy);
std::optional<Frame> nearest (const State&, const std::vector<Where>&, Frame by, int tracks, bool copy);      // the way next to the wanted one that fits
std::vector<Where> move (State&, const std::vector<Where>&, Frame by, int tracks, bool copy);                 // where they are now. Takes of the same place go along
Frame room (const Track&, Frame at, Frame length);                            // the nearest place where so much fits
std::pair<Frame, Frame> between (const Track&, int clip);                     // the end of the one before it, the start of the one behind it

// Whether this clip goes on from the one before it as if it had never been cut.
bool joined (const Clip& before, const Clip&);
}
