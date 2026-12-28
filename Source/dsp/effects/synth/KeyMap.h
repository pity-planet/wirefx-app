#pragma once
// Which recording is played by which key: what an SFZ file, several files at once or the player's own hand make of the sampler.
// The page that draws the map and the instrument that plays it read the same things from here.
#include "../../blocks/SfzFile.h"
#include "OwnText.h"

#include <array>

namespace mr::synth
{
struct Zone
{
    using Loop = file::SfzZone::Loop; using When = file::SfzZone::When;
    int take = 0;                                       // which file
    int low = 0, high = 127, soft = 0, hard = 127, switchKey = -1;
    double root = 60.0, perKey = 1.0, tune = 0.0; float gainDb = 0.0f, pan = 0.0f, touch = 1.0f;
    double from = 0.0, to = -1.0;                       // samples of the file; to below 0: its end
    Loop loop = Loop::asFile; double loopFrom = 0.0, loopTo = 0.0, cross = 0.0;      // loopTo 0: no points of its own
    float attack = 0.0f, release = -1.0f; int turns = 1, turn = 1; float chanceLow = 0.0f, chanceHigh = 1.0f; int group = 0, offBy = 0; When when = When::always;
    bool plays (int key, int velocity) const noexcept { return key >= low && key <= high && velocity >= soft && velocity <= hard; }
};

struct KeyMap { std::vector<Zone> zones; int switchLow = -1, switchHigh = -1, switchFirst = -1; };

// What the player has changed on the map: "zone 3 48 59 0 127 52.5 -3" - number, lowest and highest key, softest and hardest, root, level.
// It lies over what the files say. "mute 3" takes a zone out.
struct ZoneEdit { int zone = 0, low = 0, high = 127, soft = 0, hard = 127; double root = 60.0; double gainDb = 0.0; bool mute = false; bool operator== (const ZoneEdit&) const = default; };
inline std::string toText (const std::vector<ZoneEdit>& edits)
{
    if (edits.empty()) return {}; std::string s = "keymap 1\n"; for (const auto& e : edits) { s += ownLine ("zone", e.zone, e.low, e.high, e.soft, e.hard, e.root, e.gainDb); if (e.mute) s += ownLine ("mute", e.zone); } return s;
}
inline bool fromText (const std::string& text, std::vector<ZoneEdit>& edits, std::string& error)
{
    edits.clear(); if (text.empty()) return true; const auto lines = readOwn (text); if (lines.empty() || lines.front().word != "keymap") { error = "This is not a key map."; return false; }
    for (const auto& l : lines)
    {
        if (l.word == "zone" && l.numbers.size() >= 5) { ZoneEdit e; e.zone = l.whole (0, 0, 4095); e.low = l.whole (1, 0, 127); e.high = std::max (e.low, l.whole (2, 0, 127)); e.soft = l.whole (3, 0, 127); e.hard = std::max (e.soft, l.whole (4, 0, 127)); e.root = l.within (5, -36.0, 160.0, 60.0); e.gainDb = l.within (6, -96.0, 24.0); edits.push_back (e); }
        else if (l.word == "mute") for (auto& e : edits) if (e.zone == l.whole (0, 0, 4095)) e.mute = true;
    }
    return true;
}

// For the page.
struct MapView
{
    struct File { std::string name, path; double rate = 0.0, seconds = 0.0, root = 60.0; bool pitched = false, marks = false; double loopFrom = 0.0, loopTo = 0.0; };      // loop in parts of the length
    std::vector<File> files; KeyMap map; std::vector<bool> muted; bool sfz = false, own = false; std::string remarks;     // own: files of the player, not a sound of the instrument
};
class HasKeyMap
{
public:
    virtual ~HasKeyMap() = default;
    virtual MapView mapView() const = 0;                                                // control thread
    virtual std::vector<float> outline (int file, int points) const = 0;                // lowest and highest of every piece, one after the other
    virtual std::vector<float> piece (int file, double at, double seconds, int points) const = 0;      // the recording itself, from a place 0..1 on, -1..1
    virtual bool rings (int file) const = 0;                                            // it still sounds at its end, so it asks for a loop
    virtual int lastZone() const noexcept = 0;                                          // the one that was struck last, -1: none
};

// Takes a sample from what comes into the block. All on the control thread but the taking itself.
class TakesSample
{
public:
    virtual ~TakesSample() = default;
    virtual bool   listen (double mostSeconds) = 0;             // begins; false: there is no room
    virtual void   stopListening() = 0;
    virtual double listened() const noexcept = 0;               // seconds so far, below 0: it does not listen
    virtual float  heard() const noexcept = 0;                  // the loudest since it was last asked
    // The take without the silence at both ends, once it has stopped. False while it runs and when there was nothing.
    virtual bool   collect (std::vector<std::vector<float>>& channels, double& rate) = 0;
};
} // namespace mr::synth
