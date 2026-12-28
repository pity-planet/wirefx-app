#pragma once
// "Before" for a clip of the small studio: a swell that grows up to the first hit of the clip, on a track of its own.
// The clip itself is not touched, and one Undo takes everything back.
//
//   In one go, on the message thread (half a second at most for the usual lengths):
//       String why;  SwellPut put;
//       if (! swellBefore (o.rig.studio(), track, clip, {}, SwellRoom::ask, put, why)) say (why);
//       else if (put.missing > 0) ...    // it does not fit in front of the first bar and nothing was done yet: ask, then
//                                        // call again with SwellRoom::cut (its front is left out) or SwellRoom::push
//                                        // (the whole song moves later by whole bars)
//   With a bar of progress: SwellJob::take() and put() on the message thread, render() on any other.
#include "Tracks.h"
#include "../dsp/effects/reverb/SwellBefore.h"

enum class SwellRoom { ask, cut, push };
struct SwellPut { int track = -1; song::Frame at = 0, length = 0, missing = 0, pushed = 0; };      // missing: samples that do not fit in front of the song; pushed: how much later everything stands now

class SwellJob
{
public:
    // Reads what it needs of the clip. False, with the reason, when there is nothing to take.
    bool take (const Tracks&, int track, int clip, const mr::reverb::BeforeSettings&, juce::String& error);
    bool render (juce::String& error, const std::function<bool (float)>& goOn = {});
    song::Frame missing() const;                                              // after render(): what does not fit in front of the song
    bool put (Tracks&, SwellRoom, SwellPut&, juce::String& error);            // one step of undo
    const mr::reverb::Before& made() const { return made_; }
    std::pair<const juce::AudioBuffer<float>*, double> sound() const { return { &sound_, rate_ }; }      // what was read of the clip, from its beginning, and its rate
private:
    mr::reverb::BeforeSettings settings_; mr::reverb::Before made_; juce::AudioBuffer<float> sound_; double rate_ = 48000.0; juce::String name_; song::Clip clip_; song::Track like_; int track_ = -1; juce::File folder_;
};
bool swellBefore (Tracks&, int track, int clip, const mr::reverb::BeforeSettings&, SwellRoom, SwellPut&, juce::String& error);

// The whole song later by this many samples: clips, notes, what was frozen, and the part that repeats.
void pushSong (song::State&, song::Frame by);
