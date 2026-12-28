#pragma once
// Finding a tone: a recording of a sound and a plain recording of the player's own playing go in, three
// to five rigs of the app come out that bring the playing near to that sound, with what was measured.
// Everything happens here, on this computer. The two recordings need not be the same notes, so nothing
// is ever compared sample by sample: only how the sound is made up. (19_MATCH.md, measuring path)
//
// Free of JUCE. analyse() and find() take seconds: never call them from the audio or the message thread;
// Search below runs find() on a thread of its own.
#include "../engine/Engine.h"

#include <array>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace match
{
constexpr double kRate = 48000.0;               // of everything that comes in and goes out
constexpr int kBands = 18;                      // 80 Hz to 8 kHz
constexpr double kMost = 12.0;                  // seconds that are looked at
using Sound = std::array<std::vector<float>, 2>;

enum class Fault { none, silent, tooShort, mix, dryNotDry, stopped, noBlocks };
const char* explain (Fault, bool ofTheDry);     // what is wrong and what to do, in plain words
enum class Instrument { guitar, bass };

struct Tone
{
    Fault fault = Fault::none;
    std::array<float, kBands> bands {};         // dB, their mean is 0
    float loudness = -99.0f;                    // dB of what sounds
    float spread = 0.0f;                        // dynamics: dB between the loud and the soft parts
    float crest = 0.0f;                         // dB of the peaks over the level
    float fill = -40.0f;                        // break-up: how full the gaps between the partials are where several strings sound, dB; higher is dirtier
    float fall = 0.0f;                          // dB per second that a held note loses: a driven amp holds it up
    float echoMs = 0.0f, echo = 0.0f;           // 0: none was found; how strong, 0..1
    float repeats = 0.0f;                       // the second echo next to the first
    float length = 0.0f;                        // seconds that a sound takes to die away by 60 dB where it dies fastest
    float seconds = 0.0f;                       // of playing
};
float bandHz (int);
// A part of the recording is enough; the loudest twelve seconds are taken from a longer one.
Tone analyse (const Sound&, Instrument = Instrument::guitar, bool target = true, bool echoes = true);

enum class Kind { clean, edge, crunch, highGain, drive, fuzz };
const char* name (Kind);

struct Reason { std::string what, measured; int near = 0; };       // 2 close, 1 near, 0 away
struct Candidate
{
    Kind kind = Kind::clean;
    std::string title, line;                    // what it is; what is alike and what is not
    mr::RigState rig;
    Tone tone;                                  // the player's own playing through it
    std::vector<Reason> reasons;                // frequency, dynamics, break-up, echo, room
    float distance = 0.0f;                      // smaller is nearer; not a percentage and never shown as one
    Sound heard;                                // at the loudness of `before`
};
struct Result
{
    Fault fault = Fault::none; bool faultInDry = false;
    Tone target, dry;
    Sound before, wanted;                       // the dry playing and the recording, at one loudness with every candidate
    std::vector<Candidate> found;               // the nearest one first
    std::string note;                           // what could not be judged
};
// progress 0..1; returns false to stop.
Result find (const mr::Registry&, const Sound& target, const Sound& dry, Instrument, const std::function<bool (float)>& progress = {});

// The playing through a rig, off line. tail: seconds after the end.
Sound render (const mr::Registry&, const mr::RigState&, const Sound& dry, double tail = 1.0, const std::atomic<bool>* stop = nullptr);

// One search at a time. All of this from the message thread.
class Search
{
public:
    ~Search() { stop(); }
    void start (const mr::Registry&, Sound target, Sound dry, Instrument);
    void cancel() noexcept                      { stop_ = true; }        // at once; take() then brings Fault::stopped within a second
    void stop();                                // the same, and waits for it: for the end of the app
    bool running() const noexcept               { return running_; }
    float progress() const noexcept             { return progress_; }
    bool take (Result&);                        // true once, when it is done
private:
    std::thread thread_; std::atomic<bool> running_ { false }, stop_ { false }, ready_ { false }; std::atomic<float> progress_ { 0.0f };
    std::mutex mutex_; Result result_;
};
} // namespace match
