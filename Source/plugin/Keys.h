#pragma once
// Everything between a hand and the instruments: the keyboard on MIDI, the keys on the screen, the letters of the
// computer's keyboard and a guitar or bass that is listened to all come in here, and one list of notes goes out.
//
//   who holds a note   Every input owns the notes it has struck. A note ends when the last one lets go of it.
//   MIDI               Channel, transpose, touch, pedal, range of the wheel, CC74 and the zones of MPE.
//   Hold, arpeggio,    In the engine's own time: the beat of the drums, of the song or of the DAW when one of them
//   steps              runs, and from the first key on when none does.
//   layers             Which instrument plays which keys is part of the rig: Source/engine/KeyZone.h.
//
// Free of JUCE. Threads: Router belongs to the audio thread and never allocates, locks or waits. Desk is what the
// window and the pedals talk to; it hands settings and keys over without a lock.
#include "../dsp/core/Effect.h"
#include "StringEar.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace keys
{
using Event = mr::NoteEvent;
using Kind = Event::Kind;

enum class From : unsigned char { midi, screen, letters, string };
enum class Touch { light, played, heavy, fixed };                 // how hard a key on MIDI counts
enum class Zone { asked, off, lower, upper, both };               // MPE. asked: when the keyboard says so itself
enum class Play { off, arpeggio, steps };
enum class Way { up, down, upDown, played, random, chord };
enum class Command { silence, hold, arpeggio, steps, count };     // what a pedal can do; the order is saved in rigs
constexpr int kSteps = 16, kRates = 8;
constexpr double kQuarters[kRates] { 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
constexpr const char* kRateNames[kRates] { "1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32" };

struct Step { bool on = true, tie = false; int note = 0; float strength = 0.8f; bool operator== (const Step&) const = default; };      // note: semitones from the key; tie: runs into the next one

struct Setup
{
    // MIDI
    int channel = 0, transpose = 0; Touch touch = Touch::played; bool pedalReversed = false; float bend = 2.0f;      // channel 0: all of them; bend: semitones of the wheel
    Zone zone = Zone::asked; int members = 15; float memberBend = 48.0f;
    // the letters and the screen
    int base = 60, strength = 100; bool byPlace = true;           // the note of A; 1..127; byPlace: where the keys lie, whatever is printed on them
    // hold, arpeggio, steps
    Play play = Play::off; bool hold = false, run = false; int rate = 5; float gate = 0.5f, swing = 0.5f; Way way = Way::up; int octaves = 1;      // run: the steps go on without a key
    int count = kSteps, root = 48; std::array<Step, kSteps> step {}; bool takeKeys = false;      // takeKeys: a take keeps what was pressed and not what was made of it
    // a string as keys
    bool string = false; int stringInput = 0, stringRange = 0, stringShift = 0; bool stringBend = true; float sure = 0.90f;      // input 0: the instrument, 1: the microphone; range: guitar, bass, both

    bool operator== (const Setup&) const = default;
    void tidy() noexcept;                                         // everything back inside its range
};
std::string toText (const Setup&);
Setup fromText (const std::string&);                              // what is missing or broken stays as it comes

// A set of values for another thread: the writer never waits, the reader never waits, and none is read half.
template <typename T> class Handover
{
public:
    void write (const T& v) { slot_[(size_t) back_] = v; back_ = (int) (middle_.exchange ((unsigned) back_ | 4u, std::memory_order_acq_rel) & 3u); }
    bool read (T& v) noexcept { if ((middle_.load (std::memory_order_relaxed) & 4u) == 0) return false; front_ = (int) (middle_.exchange ((unsigned) front_, std::memory_order_acq_rel) & 3u); v = slot_[(size_t) front_]; return true; }
private:
    std::array<T, 3> slot_ {}; std::atomic<unsigned> middle_ { 1 }; int back_ = 0, front_ = 2;
};

struct Beat { double ppq = 0.0, bpm = 120.0; bool playing = true, heard = false; };      // heard: something else follows this beat, so that a pattern has to fall into it

class Router
{
public:
    static constexpr int kRoom = 512, kOwners = 19;               // 16 channels, the screen, the letters, the string
    void prepare (double sampleRate);                             // not while it runs; forgets every key and pedal
    void set (const Setup&) noexcept;

    // One block: begin(), what has arrived with its place in the block, then run() for each stretch of it.
    void begin() noexcept { inCount_ = 0; inNext_ = 0; }
    void midi (const unsigned char* data, int bytes, int offset) noexcept;
    void add (const Event&, From) noexcept;                       // allOff: lets go of all that this input holds
    void silence() noexcept { silence_ = true; }                  // every note of everybody, pedals and wheels too
    void run (int at, int n, const float* const* inputs, int numInputs, const Beat&) noexcept;
    const Event* out() const noexcept { return out_.data(); }     int count() const noexcept { return outCount_; }         // offsets from the start of the stretch
    const Event* taken() const noexcept { return takes_.data(); } int takenCount() const noexcept { return takeCount_; }   // the keys as they were pressed

    // Any thread.
    bool down (int note) const noexcept { return note >= 0 && note < 128 && (down_[(size_t) note / 64].load (std::memory_order_relaxed) >> (note % 64) & 1u) != 0; }
    int  lost() const noexcept { return lost_.load (std::memory_order_relaxed); }                      // events that did not fit; an off is never one of them
    bool keepsKeys() const noexcept { return s_.takeKeys; }                                            // a take has what was pressed; audio thread
    int  stepNow() const noexcept { return shown_.load (std::memory_order_relaxed); }                  // -1: nothing runs
    int  zoneNow() const noexcept { return zoneShown_.load (std::memory_order_relaxed); }              // members of the lower zone + 16 times those of the upper one
    const StringEar& ear() const noexcept { return ear_; }

private:
    struct In { Event e; int owner = 0; };
    struct Held { int note = 0; float hard = 0.0f; bool down = false; unsigned char channel = 0; };    // pressed, or kept by Hold
    struct Sound { int note = -1; double left = 0.0; bool tied = false; unsigned char channel = 0; };  // made by the arpeggio or the steps; left: samples until it ends
    struct Channel { float bend = 0.0f, range = -1.0f, timbre = 0.5f, press = 0.0f; int msb = 127, lsb = 127, last = -1; std::array<signed char, 128> given {}; };      // range -1: as it is set; given: the note that each key has struck, -1: none

    void put (const Event&, int owner) noexcept;
    void put (Kind, int note, float value, int channel, int offset, int owner) noexcept;
    bool member (int channel) const noexcept;
    float touched (float v) const noexcept;
    template <typename Fn> void eachOf (int channel, Fn&&) const noexcept;

    void handle (const In&, int t) noexcept;
    void strike (int note, float hard, int channel, int t) noexcept;
    void release (int note, float hard, int t) noexcept;
    void forget (unsigned owners, int t) noexcept;                // these inputs let go of everything
    void pedal (float value, int t) noexcept;
    void dropHeld (int t, bool all) noexcept;
    void apply (int t) noexcept;                                  // the new settings
    void update (int t) noexcept;                                 // starts or stops what is made
    void quiet (int t) noexcept;                                  // silence()
    void zones() noexcept;
    void emit (Kind, int note, float value, int channel, int t) noexcept;
    void take (Kind, int note, float value, int channel, int t) noexcept;

    bool makes() const noexcept { return s_.play != Play::off; }
    bool keeps() const noexcept { return s_.hold || (makes() && pedalDown_); }
    bool wants() const noexcept { return (s_.play == Play::arpeggio && heldCount_ > 0) || (s_.play == Play::steps && (s_.run || heldCount_ > 0)); }
    double length() const noexcept { return kQuarters[s_.rate]; }
    double timeOf (long long k) const noexcept { return origin_ + (double) k * length() + ((k & 1) != 0 ? (2.0 * (double) s_.swing - 1.0) * length() : 0.0); }
    long long nextFrom (double ppq) const noexcept;
    void start (int t) noexcept; void stop (int t) noexcept;
    void advance (int from, int to) noexcept;
    void tick (int t) noexcept;
    void sound (int note, float hard, int channel, double samples, bool tied, int t) noexcept;
    void endSounds (int t, bool onlyTied) noexcept;
    double now (int t) const noexcept { return base_ + t * each_; }

    Setup s_, next_; bool fresh_ = false; double fs_ = 48000.0; StringEar ear_; std::array<StringEar::Note, 64> heard_ {};
    std::array<In, 1024> in_ {}; int inCount_ = 0, inNext_ = 0;
    std::array<Event, kRoom> out_ {}, takes_ {}; int outCount_ = 0, takeCount_ = 0; std::array<short, 128> sounding_ {};
    std::array<unsigned, 128> own_ {}; std::array<unsigned char, 128> channelOf_ {}, takenOn_ {};
    std::array<Channel, 16> ch_ {}; int lower_ = 0, upper_ = 0; bool silence_ = false;
    unsigned pedals_ = 0; bool pedalDown_ = false; float pedalSent_ = 0.0f;
    std::array<Held, 32> held_ {}; int heldCount_ = 0; int key_ = 48; float keyHard_ = 0.8f; unsigned char keyChannel_ = 0;
    std::array<Sound, 48> made_ {}; bool runs_ = false, rests_ = false, wasPlaying_ = true, inTime_ = false; double base_ = 0.0, each_ = 0.0, origin_ = 0.0, expected_ = 0.0, free_ = 0.0, ticked_ = -1.0e9; long long k_ = 0; int place_ = 0; uint32_t dice_ = 0x9E3779B9u;
    std::array<std::atomic<uint64_t>, 2> down_ {}; std::atomic<int> lost_ { 0 }, shown_ { -1 }, zoneShown_ { 0 };
};

// What the window, the pedals and the saved state talk to. One window at a time puts keys in.
class Desk
{
public:
    // --- the window and the pedals ---
    Setup setup() const;
    enum class Step { none, own, join };                          // of undo. join: goes on with the one before, for a slider that is moved
    void set (const Setup&, Step = Step::own);
    void change (const std::function<void (Setup&)>& how, Step step = Step::own) { auto s = setup(); how (s); set (s, step); }
    bool undo(); bool redo(); bool canUndo() const { return ! before_.empty(); }
    uint32_t revision() const noexcept { return revision_.load (std::memory_order_relaxed); }
    void play (int note, float hard, From);                       // hard below 0: let go
    void send (const Event&, From);
    void letGo (From);                                            // of everything this input holds
    void silence();                                               // all notes off, at once and for everybody; the steps stop
    void perform (Command);
    bool down (int note) const noexcept { return router.down (note); }
    // --- the audio thread ---
    void begin() noexcept;                                        // takes over settings and the keys of the window
    Router router;
private:
    struct Item { Event e; From from; };
    void push (const Item&);
    mutable std::mutex lock_; Setup s_; std::vector<Setup> before_, after_; std::atomic<uint32_t> revision_ { 1 };
    Handover<Setup> way_; std::array<Item, 256> queue_ {}; std::atomic<uint32_t> head_ { 0 }, tail_ { 0 }; std::atomic<bool> silence_ { false }; std::atomic<unsigned> owed_ { 0 };      // owed_: inputs whose keys did not fit into the queue and are let go of altogether
};
} // namespace keys
