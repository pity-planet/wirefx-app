#pragma once
// Synthesised drum kits and the sequencer that plays them.
//
// Threads
//   audio thread    process() only: no locks, allocation, file access, exceptions.
//   control thread  everything else, one thread at a time, also while process()
//                   runs. status(), hitCount() and hitVelocity(): any thread.
//   holdBars() and bar() belong to the audio thread, before and after process().
//   prepare(), reset() and the destructor must not overlap process().
//
// Time
//   Positions are quarter notes. A hit sounds on the first sample at or after its
//   exact time, whatever the block size. Commands take effect at the next block.

#include "../dsp/core/Effect.h"
#include "DrumPattern.h"

#include <memory>
#include <string>
#include <vector>

namespace mr
{
struct DrumKitInfo { std::string id, name, note; };

// Settings of the whole machine, in the units of their ParamSpec.
enum class DrumParam
{
    level, low, high,                                               // output and tone
    compThreshold, compRatio, compAttack, compRelease, compMakeup,  // bus compressor
    room, roomDecay,
    humanize,                                                       // random timing and strength
    clickLevel, clickDivision,                                      // metronome
    count
};

// Settings of one sound, on top of what the kit gives it.
enum class DrumVoiceParam { level, pan, tune, decay, tone, count };

// What a footswitch or a MIDI controller can do (Binding::param for Target::drums).
// The numbers are stored in presets: only add at the end.
enum class DrumCommand
{
    startStop, start, stop, finish, pause,
    fill, transition, nextVariation, variationA, variationB, variationC, variationD,
    nextPattern, previousPattern, nextKit, accent, metronome, feel,
    count
};

struct DrumSongEntry
{
    int pattern = 0;
    int section = kVariationA;  // any DrumSectionId
    int bars = 4;               // 1..255, or 0 for the section's own length
    bool fill = false;          // the last bar turns into a fill half way
    bool operator== (const DrumSongEntry&) const = default;
};

struct DrumStatus
{
    bool running = false;       // the sequencer is moving
    bool armed = false;         // switched on, perhaps waiting for the host
    bool paused = false;
    bool countIn = false;
    int pattern = -1, section = 0, variation = 0;  // what sounds now, not what was asked for
    int bar = 0, beat = 0;      // from 0; the beat counts the meter's unit
    int songEntry = -1;
    double position = 0.0;      // quarters since the section began: a track's step is
                                // floor (position * stepsPerQuarter) % length
    double bpm = 0.0;
    float gainReductionDb = 0.0f;
};

// Averages the last few taps and starts over after a pause or a changed mind.
class TapTempo
{
public:
    double tap (double secondsNow) noexcept;   // bpm, or 0 while there is only one tap
    void reset() noexcept { count_ = 0; }
private:
    double times_[8] {};
    int count_ = 0;
};

class DrumMachine
{
public:
    // rig   Transport::bpm sets the tempo, start() and stop() run the machine. It has bar
    //       lines of its own, which begin with start(), unless holdBars() says otherwise.
    // own   the same with the tempo of setTempo() and tapTempo()
    // host  follows Transport::ppq while Transport::playing, once start() armed it.
    //       Bar lines are counted from ppq 0; intro and count-in are skipped.
    enum class Clock { rig, own, host };
    enum class Mode { pattern, song, metronome };
    enum class Feel { half, normal, twice };
    enum class SwitchAt { bar, sectionEnd };

    DrumMachine();
    ~DrumMachine();
    DrumMachine (const DrumMachine&) = delete;
    DrumMachine& operator= (const DrumMachine&) = delete;

    void prepare (double sampleRate, int maxBlock);
    void process (float* left, float* right, int n, const Transport&) noexcept;  // adds to the buffers
    void reset() noexcept;                       // stops and silences; settings stay

    // --- in time with others: for whoever calls process() -------------------
    // On Clock::rig. holdBars (true): somebody else plays on the bars of the Transport,
    // which count from ppq 0. start() then waits for the next bar line, and after a
    // pause, a change of feel or a jump of the Transport the drums go on at its place
    // in the bar. While nobody does, the drums begin at once, and the Transport can be
    // moved to where bar() says they are.
    void holdBars (bool) noexcept;
    struct Bar { bool valid = false; double inside = 0.0, length = 4.0; };  // quarters of the Transport
    Bar bar() const noexcept;                    // not valid while nothing runs on Clock::rig

    // --- running -----------------------------------------------------------
    void start() noexcept;                       // from the top, also when running
    void stop() noexcept;                        // now; what has been struck rings out
    void finish() noexcept;                      // plays the ending from the next bar, then stops
    void toggle() noexcept;                      // start, or finish/stop when running
    void setPaused (bool) noexcept;
    void fill() noexcept;                        // from the next beat to the end of its bar
    void transition() noexcept;                  // a fill into the next variation
    void hit (int sound, float velocity) noexcept;  // one stroke now, velocity 0..1
    void forgetHits() noexcept;                  // drops the strokes that no block has played yet
    void command (DrumCommand) noexcept;
    static const char* commandName (DrumCommand) noexcept;

    void setMode (Mode) noexcept;                Mode mode() const noexcept;
    void setClock (Clock) noexcept;              Clock clock() const noexcept;
    void setFeel (Feel) noexcept;                Feel feel() const noexcept;
    void setTempo (double bpm) noexcept;         double tempo() const noexcept;   // Clock::own
    double tapTempo (double secondsNow) noexcept;    // the tempo in bpm, or 0 after a first tap
    void setCountIn (int bars) noexcept;         int countIn() const noexcept;    // 0..4
    void setIntro (bool) noexcept;               bool intro() const noexcept;
    void setEnding (bool) noexcept;              bool ending() const noexcept;    // for toggle()
    void setAutoFill (int bars) noexcept;        int autoFill() const noexcept;   // 0: never
    void setCrashAfterFill (bool) noexcept;      bool crashAfterFill() const noexcept;
    void setSwitchAt (SwitchAt) noexcept;        SwitchAt switchAt() const noexcept;
    void setMetronome (bool) noexcept;           bool metronome() const noexcept; // over the pattern
    void setMetronomeMeter (const DrumMeter&) noexcept;                           // Mode::metronome
    DrumMeter metronomeMeter() const noexcept;

    // --- choosing ----------------------------------------------------------
    void selectPattern (int index, bool withKitAndTempo = false) noexcept;
    int  selectedPattern() const noexcept;
    void setVariation (int) noexcept;            // 0..3 for A..D
    int  variation() const noexcept;
    static int numKits() noexcept;
    static const DrumKitInfo& kitInfo (int) noexcept;
    static int findKit (const std::string& id) noexcept;  // -1 when there is none
    void selectKit (int) noexcept;               // the old kit rings out
    int  selectedKit() const noexcept;

    // --- mix ---------------------------------------------------------------
    static const ParamSpec& spec (DrumParam);
    static const ParamSpec& spec (DrumVoiceParam);
    void  set (DrumParam, float value) noexcept;
    float get (DrumParam) const noexcept;
    void  set (int sound, DrumVoiceParam, float value) noexcept;
    float get (int sound, DrumVoiceParam) const noexcept;
    void  setMute (int track, bool) noexcept;    bool muted (int track) const noexcept;
    void  setSolo (int track, bool) noexcept;    bool soloed (int track) const noexcept;

    // --- patterns ----------------------------------------------------------
    // The step functions write single atomics and are heard at once. Replacing a
    // whole pattern swaps a pointer; the old one is freed when it is out of use.
    static constexpr int kMaxPatterns = 512;
    int  numPatterns() const noexcept;
    int  numFactoryPatterns() const noexcept;    // these come first
    const std::string& patternId (int) const;
    const std::string& patternName (int) const;
    const std::string& patternGenre (int) const;
    int  findPattern (const std::string& id) const noexcept;  // -1 when there is none
    DrumPattern pattern (int) const;             // a copy with all edits
    bool setPattern (int, DrumPattern);          // the id of a factory pattern is kept
    int  addPattern (DrumPattern);               // its index, or -1 when full
    bool removeLastPattern();                    // user patterns only
    bool restorePattern (int);                   // undoes all edits of a factory pattern

    DrumStep step (int pattern, int section, int track, int index) const noexcept;
    void setStep (int pattern, int section, int track, int index, DrumStep) noexcept;
    void setTrackLength (int pattern, int section, int track, int steps) noexcept;
    void setTrackSound (int pattern, int section, int track, int sound) noexcept;
    void setTrackSwing (int pattern, int section, int track, int percent) noexcept;
    void setSectionBars (int pattern, int section, int bars) noexcept;
    void setMeter (int pattern, const DrumMeter&) noexcept;        // from the next bar
    DrumMeter meter (int pattern) const noexcept;
    void setSwing (int pattern, float percent, int unit) noexcept;

    // --- song --------------------------------------------------------------
    static constexpr int kMaxSongEntries = 128;
    void setSong (const std::vector<DrumSongEntry>&) noexcept;
    std::vector<DrumSongEntry> song() const;
    void setSongLoop (bool) noexcept;            bool songLoop() const noexcept;

    // --- display -----------------------------------------------------------
    DrumStatus status() const noexcept;
    uint32_t hitCount (int sound) const noexcept;   // rises with every stroke, for pad lights
    float    hitVelocity (int sound) const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace mr
