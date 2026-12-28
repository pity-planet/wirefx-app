#pragma once
// A place of the window, or a sheet over it. Everything about a
// panel lives in its own .cpp file; the editor knows only this interface.
#include "../PluginProcessor.h"
#include "../Theme.h"
#include "../device/Device.h"

class RigEditor;

class Panel : public juce::Component
{
public:
    // What plays along. The line at the foot (BandStrip.h) shows and works it from every page, with the keys of the page it belongs to.
    enum class Band { drums, click, loops, backing, record };
    virtual bool shows (Band) { return false; }                            // whether it can be seen and stopped on this page as it is open now
    virtual void reveal (Band, int = 0) {}                                 // opens the half of the page that has it; backing: 0 the file, 1 the song
    virtual void work (Band, int = 0) {}                                   // the same as its key on this page; loops: which one, -1 all of them
    virtual juce::String calls (Band) { return {}; }                       // the name of it
    virtual void tick() {}       // about 30 times a second while visible
    virtual void sync() {}       // shown again: read the engine's settings
    virtual void open() {}       // appears
    virtual juce::Rectangle<int> spare() { return {}; }     // where a message can stand without covering anything; empty: at the foot
    virtual void step (int) {}   // the presets: the next or the previous one
    virtual void search (const juce::String&) {}                            // the presets: looks for these words
    virtual juce::String words() { return {}; }                             // those in the search now
    virtual int  finds (const juce::String&) { return 0; }                  // how many it would show
    virtual int cover() { return -1; }                                      // the presets: the poster of what plays (Posters.h), -1: none
    virtual void last() {}                                                  // the presets: the one before this, and back
    virtual void find() {}                                                  // the presets: puts the keys into the search as it is
    virtual void saveNow() {}                                               // the presets: over its own file, or asks for a name in the column
    virtual void page (const juce::String&, const juce::String&) {}         // the presets: opens this page of them, under this title
    virtual void begin() {}                                                 // the level: listens for the hardest note at once
    virtual void bring (const juce::File&) {}                               // the studio: this file goes on a track
    virtual void stopTake() {}                                              // the page Record: ends whatever runs there, and keeps it
    virtual bool altered()       { return false; }   // the presets: what plays is no longer what was loaded
    virtual bool compare (bool)  { return false; }   // the presets: true plays the original for as long as the name is held, false goes back
};

std::unique_ptr<Panel> makeLooperPanel (RigEditor&);
std::unique_ptr<Panel> makeReversePanel (RigEditor&);    // the four ways of a reverse reverb, inside the page Loop
std::unique_ptr<Panel> makeDrumPanel (RigEditor&);
std::unique_ptr<Panel> makeStagePanel (RigEditor&);      // big tuner, macros, MIDI assignments, scenes
std::unique_ptr<Panel> makeRecorderPanel (RigEditor&);   // record the output, play a file as input
std::unique_ptr<Panel> makeTracksPanel (RigEditor&);     // the small studio, inside the page Record
std::unique_ptr<Panel> makeMatchPanel (RigEditor&);      // find a tone, inside the page Record
std::unique_ptr<Panel> makeSetupPanel (RigEditor&);
std::unique_ptr<Panel> makeRigBrowser (RigEditor&);      // the presets, in the column at the left
std::unique_ptr<Panel> makeWelcomePanel (RigEditor&);    // the first minute: instrument, input, output
std::unique_ptr<Panel> makeNoSoundPanel (RigEditor&);    // "No sound?": the way of the signal and where it ends, below the top of the window
std::unique_ptr<Panel> makeLevelPanel (RigEditor&);      // how loud the player comes in, and what goes out, below the top of the window
std::unique_ptr<Panel> makeKeysPanel (RigEditor&);       // keys for the instruments, in a dock below whatever place is open
int keysPanelHeight (int window);

// What the Reverse Lab shows, for its test.
struct ReverseSeen { int voice; mr::BlockId block; bool busy, drawn; double first, top, gone; juce::String line; };
ReverseSeen reverseSeen (Panel&);

namespace ui
{
inline juce::String text (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
inline void slider (juce::Slider& s, double lo, double hi, double step, double reset)
{
    s.setSliderStyle (juce::Slider::LinearHorizontal); s.setRange (lo, hi, step); s.setDoubleClickReturnValue (true, reset);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
}
}
