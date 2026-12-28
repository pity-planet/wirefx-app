#pragma once
// Notes on a track of the studio: what they are, how they are kept in the song, and the player that hands them to the
// instruments. The player counts every key it has pressed for every instrument, so that each one is let go exactly once.
#include <juce_core/juce_core.h>

#include "../dsp/core/Effect.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace song
{
using Frame = juce::int64;
struct Note { Frame at = 0, length = 1; int note = 60, channel = 0; float strength = 0.8f; bool operator== (const Note&) const = default; Frame end() const { return at + length; } };
struct Control { Frame at = 0; mr::NoteEvent::Kind kind = mr::NoteEvent::Kind::bend; int note = 0, channel = 0; float value = 0.0f; bool operator== (const Control&) const = default; };      // bend, modulation, breath, pedal, pressure
struct NoteTake { juce::String name; bool on = true; std::vector<Note> notes; std::vector<Control> controls; bool operator== (const NoteTake&) const = default; Frame end() const { Frame n = 0; for (const auto& x : notes) n = juce::jmax (n, x.end()); return n; } };
struct NotePart
{
    bool is = false, layers = false, frozen = false;                          // layers: the takes that are on go on sounding while a new one is played over them
    juce::String instrument; std::vector<float> settings; juce::String resource;      // empty: the instrument of the rig. settings: one per parameter, resource: the file that it plays, if it plays one
    std::vector<NoteTake> takes; int render = -1; Frame renderAt = 0, renderLength = 0;      // the audio made by Freeze, kept as a fallback
    bool operator== (const NotePart&) const = default;
    Frame end() const { Frame n = 0; for (const auto& t : takes) if (t.on) n = juce::jmax (n, t.end()); return n; }
};
struct Heard { Frame at = 0; mr::NoteEvent e; };                              // one event of a take while it is played
juce::var toVar (const NotePart&); NotePart partFrom (const juce::var&, int files);
NoteTake takeFrom (const std::vector<Heard>&, Frame end, Frame earlier);      // keys that are still down end at end
void quantise (NoteTake&, const std::vector<int>& which, double grid, float share);      // share 0..1 of the way to the grid; empty: all of them
void sort (NoteTake&);
}

// An instrument of a track's own. Its dials are turned from the page and read by the audio thread, between two blocks.
struct NoteVoice
{
    juce::String id, resource; std::unique_ptr<mr::Effect> effect; std::vector<float> l, r; int rest = 0; std::vector<std::atomic<float>> dials; std::atomic<juce::uint32> turned { 0 }; juce::uint32 seen = 0;
    void turn (const std::vector<float>& v) { bool any = false; for (size_t i = 0; i < juce::jmin (v.size(), dials.size()); ++i) if (dials[i].exchange (v[i]) != v[i]) any = true; if (any) turned.fetch_add (1); }
    void follow() noexcept { if (const auto n = turned.load(); n != seen) { seen = n; for (size_t i = 0; i < dials.size(); ++i) effect->setParameter ((int) i, dials[i].load()); } }
};
struct NoteLane { std::vector<song::Note> notes; std::vector<song::Control> controls; bool on = false, layers = false; std::shared_ptr<NoteVoice> voice; };      // in order of time

// Audio thread: no locks, no allocation. One block: start(), run() for each stretch of the song, live(), finish().
class NotePlayer
{
public:
    static constexpr int kLanes = 8, kTo = kLanes + 1, kRoom = 1024;          // to: 0 the rig, 1.. the instrument of that track
    using Event = mr::NoteEvent;
    void start() noexcept { for (auto& c : rawCount_) c = 0; }
    void run (int lane, const NoteLane&, const void* version, song::Frame pos, int n, int offset) noexcept;
    void release (int lane, int offset) noexcept;                             // lets go of all that this track holds
    void live (const Event&, int to) noexcept;                                // a key goes off where it went on
    void finish() noexcept;
    const Event* events (int to) const noexcept { return out_[(size_t) to].data(); } int count (int to) const noexcept { return outCount_[(size_t) to]; }
    bool busy() const noexcept { return holds_ > 0; } int held (int to, int note) const noexcept { return held_[(size_t) to][(size_t) note]; }
    const std::array<Event, 128>& down() const noexcept { return down_; }     // the player's own keys; value 0: up
private:
    struct Sound { song::Frame end = -1; int to = 0, channel = 0; };
    void put (int to, Event e, int offset) noexcept; void control (int lane, int to, const song::Control&, int offset) noexcept;
    std::array<std::array<Event, kRoom>, kTo> raw_ {}, out_ {}; std::array<int, kTo> rawCount_ {}, outCount_ {}; std::array<std::array<short, 128>, kTo> held_ {};
    std::array<std::array<Sound, 128>, kLanes> sound_ {}; std::array<song::Frame, kLanes> next_ { -1, -1, -1, -1, -1, -1, -1, -1 }; std::array<const void*, kLanes> version_ {}; std::array<std::array<unsigned short, 12>, kLanes> used_ {};      // by kind of event
    std::array<int, kLanes> usedTo_ {};
    std::array<Event, 128> down_ {}; std::array<int, 128> downTo_ {}; int wheelsTo_ = 0, holds_ = 0;
};
