#pragma once
// Sounds of single effects that the player has kept, and which one an effect starts with.
// One small file per effect, beside the presets; written to a second file first and then put in its
// place, so that a full disk or a crash never takes the old ones away. Presets know nothing of them.
//
// A sound keeps the instrument it was made for, and so does the choice of what to begin with: what a bass
// begins with leaves the guitar alone. Files from before this say nothing of an instrument. They stay as
// they are: their sounds fit all, and their choice stands for every instrument until it gets one of its own.
#include "../dsp/core/Effect.h"
#include "../engine/InputSetup.h"
#include <juce_core/juce_core.h>
#include <map>

struct MyStart { juce::String name; std::vector<float> values; float levelDb = 0.0f; juce::String instrument; };     // "guitar", "bass", "voice" or "keys", as in Starts.h; empty: not known
struct MyStarts
{
    std::vector<MyStart> all;
    juce::String first;                                    // the name of the one to begin with where the instrument is not known or has no choice of its own; empty: what the app suggests
    std::map<juce::String, juce::String> firsts;           // the same by instrument; an empty name: this one goes back to what the app suggests

    static juce::File folder();
    static inline juce::File testFolder;                   // for the tests: they never touch the player's
    static MyStarts of (const mr::EffectInfo&);            // values that the effect no longer has are left out, new ones stand where the effect stood before they came
    bool save (const mr::EffectInfo&) const;

    juce::String firstFor (const juce::String& instrument) const;
    void choose (const juce::String& instrument, const juce::String& name);          // empty name: as the app suggests
    void keep (MyStart);                                   // takes the place of one with the same name for the same instrument, or for none
    void remove (const juce::String& name, const juce::String& instrument);
    const MyStart* find (const juce::String& name, const juce::String& instrument) const;      // of two with one name the one for this instrument

    // What an effect begins with for this instrument: the player's choice, else what the app suggests. False: as the effect comes, nothing is written.
    static bool begin (const mr::Registry&, const mr::EffectInfo&, const juce::String& instrument, std::vector<float>& values, float& levelDb);
    // Who plays through a block: a row from the microphone is a voice, an effect that plays notes has keys, the rest is what the input was said to be.
    static juce::String instrumentOf (const mr::RigState&, mr::BlockId, bool playsNotes, mr::SourceKind);
};
