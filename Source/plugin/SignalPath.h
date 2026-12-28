#pragma once
// "No sound?" The way of the signal in six points: the sound device, whether a file plays in place of the instrument,
// the input, the gate in front of the rig, the rig itself block by block, and the output. The app has meters at all of
// them; Watch keeps what they showed while the player was playing, and judge() says where the signal ends and what
// can be done there. It never guesses: a point that nothing is known about is called open. (06_PRODUCT 1)
#include "PluginProcessor.h"

#include <array>

namespace path
{
enum class Point { device, file, input, gate, rig, output };
constexpr int kPoints = 6;
const char* nameOf (Point);

enum class Is { open, passes, ends };                      // open: nothing can be said about it yet
struct Step { Is is = Is::open; juce::String shown; };     // shown: what was measured, in a word or two

// What can be done about it, in one press.
enum class Act { none, chooseDevice, inputOn, backToInstrument, stopSong, playLive, useSocket, chooseInput, gateOpen, showBlock, rowOut, rowHeard, soloOff, masterUp, tunerHeard, chooseOutput };

struct Finding
{
    Point at = Point::output; bool found = false;          // false: it is still being listened for
    juce::String says, doing;                              // what is so, and the word on the button
    Act act = Act::none; int value = 0; mr::BlockId block = 0;
};

// Everything that judge() looks at. Levels are peaks, 0..1, the highest since the last note began.
struct Seen
{
    bool app = true, runs = true, inputOff = false;        // app: with a device of its own, not inside a DAW
    juce::String file; bool song = false, comparing = false;       // file: its name when it plays in place of the instrument; song: a track of the studio does
    std::array<float, 2> sockets {}; int numSockets = 2;
    InputChoice inputs;
    std::array<float, 2> gateLevel { -120.0f, -120.0f }, gateOpen { 1.0f, 1.0f };      // instrument, microphone; dB in front of it, 0..1
    std::array<float, mr::kNumInputs> input {};
    std::array<std::array<float, mr::kColumns + 1>, mr::kRows> grid {};
    float output = 0.0f, masterDb = 0.0f; bool tunerMutes = false, key = false;
    double seconds = 0.0;                                  // how long it has been listened for
};
constexpr float kHeard = 2.0e-4f;                          // -74 dB: less than this is taken for nothing
constexpr float kPlayed = 3.0e-3f;                         // -50 dB: less than this at an input may be hum and not playing
constexpr double kPatience = 4.0;                          // seconds without a signal until that is called a finding

Finding judge (const Seen&, const mr::RigState&, const mr::Registry&, std::array<Step, kPoints>&);

// Reads the meters, about thirty times a second, from the message thread.
class Watch
{
public:
    explicit Watch (RigProcessor& r) : rig_ (r) {}
    void start();                                          // from here on, for instance after something was changed
    void tick();
    const Seen& seen() const noexcept                       { return kept_; }
    const Finding& finding() const noexcept                 { return finding_; }
    const std::array<Step, kPoints>& steps() const noexcept { return steps_; }
private:
    static Seen fresh(); static float loudest (const Seen&);
    RigProcessor& rig_; Seen now_, kept_; Finding finding_; std::array<Step, kPoints> steps_;
    double begun_ = 0.0, window_ = 0.0, keptAt_ = 0.0; juce::uint32 blocks_ = 0, stood_ = 0;
};
} // namespace path
