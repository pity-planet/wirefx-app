#pragma once
// What plays along with the song of the studio: the drum machine and the loops. The song has the one clock (Tracks::clock);
// here they are started and stopped with it, and what has become a clip is not heard a second time from where it came.
// Message thread only.
#include <juce_core/juce_core.h>

#include <functional>
#include <optional>

namespace mr { class Registry; }
namespace song { struct State; struct Audio; }
class RigProcessor;

class Along
{
public:
    explicit Along (RigProcessor& r) : rig_ (r) {}

    // The song starts with whatever is to go along with it, all on the same bar.
    void play (bool on);
    double silence() const;                       // seconds of silence that are needed in front of a take, so that the others find the bar
    void begun();                                 // a take has begun to run by itself: the others start now, or in the last bar that is counted before it
    void tick();                                  // from the timer: they stop with the song, and nothing is heard twice
    juce::String said();                          // what was done about it, once

    // Bars of the drum machine as it is set now, made without a device. The clip is exactly so many bars; the file has the end ringing behind it.
    struct Bars { juce::String drums, name; double rate = 48000.0, bpm = 120.0; int beats = 4, bars = 4; };
    Bars drums (const song::State&, int bars) const;      // what they are now, to be handed to another thread
    static bool render (const mr::Registry&, const Bars&, const juce::File& to, juce::String& error, const std::function<bool()>& stop = {});

    // A loop: its name with its true length, and where it begins against the first one, seconds.
    struct Loop { int track = 0; double seconds = 0.0, begins = 0.0, bars = 0.0; bool runs = false; };
    std::optional<Loop> loop (int track, double bpm, int beats) const;
    std::optional<double> tempoOfLoops() const;   // when it is not that of the song they cannot keep in step

private:
    bool onTrack (const juce::String& from) const;       // a clip from there is heard at this moment
    void start(); void stop(); void giveBack();
    RigProcessor& rig_; bool runs_ = false, waits_ = false, drums_ = false, loops_ = false; int clock_ = 0, quantise_ = -1, bar_ = 4; juce::int64 from_ = 0; juce::String said_;      // quantise_, bar_: how the looper was set before it was made to wait for the bar
};
