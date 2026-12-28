#pragma once
// The rig as it is now, once more and by itself, for whatever is rendered: notes that play its instrument, plain takes that
// go through it. Nothing is shared with the one that is heard, so that playing goes on meanwhile. Not for the audio thread.
#include "PluginProcessor.h"

class OfflineRig
{
public:
    struct Setup { mr::RigState rig; mr::GlobalSettings globals; std::array<float, mr::kNumScenes> gains {}, keys {}; double rate = 48000.0, bpm = 120.0; int beats = 4; };
    static Setup of (RigProcessor&, const song::State&);                      // message thread: how the rig is set, at the rate and the tempo of the song

    static constexpr int kBlock = 256;
    OfflineRig (const mr::Registry&, const Setup&, song::Frame at);           // at: where in the song it begins, for what follows the beat
    ~OfflineRig();
    int latency() const noexcept { return late_; }
    // Any number of samples, one after the other. in, mic: in place of the instrument and the microphone, or nullptr. What comes out is the rig alone.
    void play (const float* const* in, const float* mic, const mr::NoteEvent*, int count, float* l, float* r, int n);

    // The notes of a track that plays the rig's instrument, into a file of the song. Any thread.
    static bool freeze (const mr::Registry&, const Setup&, const song::NotePart&, const juce::File& audioFolder, const juce::String& name, Tracks::Render&, juce::String& error, const std::function<bool (float)>& goOn = {});
    // One track of audio through the rig, with the end ringing out. It stands where the track stood: what the rig is late by is taken off.
    static bool send (const mr::Registry&, const Setup&, const Tracks::Mix&, int track, bool mic, song::Frame from, song::Frame length, const juce::File& to, song::Frame& written, juce::String& error, const std::function<bool (float)>& goOn = {});

private:
    std::unique_ptr<mr::Engine> engine_; const Setup set_; double ppq_ = 0.0; int late_ = 0; std::array<std::vector<float>, 5> room_;
};
