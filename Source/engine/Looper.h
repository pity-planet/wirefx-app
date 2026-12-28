#pragma once
// Four stereo tracks that record, overdub and replay what is played.
//
// Threads
//   audio thread    process() only: no locks, allocation, file access, exceptions.
//   control thread  everything else, one thread at a time. perform() goes through a
//                   lock-free queue, settings through atomics. status(), overview(),
//                   position() and the memory and tempo getters are safe on any thread.
//   file thread     saveTrack() and loadTrack() may run on any thread but the audio
//                   thread, also while process() and perform() run. They block, so a
//                   user interface should call them from a background job.
//   prepare() and reset() may overlap process(); a block that collides with them
//   passes the input through and leaves the loops where they are.
//
// Sound
//   process() leaves the input as it is and adds the tracks and the count-in clicks.
//   What is recorded is the input. Playback at normal speed is bit-exact.
//   With Reverse Solo on, the input itself is turned round first, stretch by stretch, and
//   recorded as it is heard. The loops know nothing of it.
//
// Memory
//   One pool for all tracks, allocated in prepare(): room for four tracks of six
//   minutes, 553 MB of address space at 48 kHz. The pool is cut into pages of 4096
//   frames that a track takes as it grows, and the computer only has to back the
//   pages that were used (plus one minute kept ready), so an idle looper costs
//   about 23 MB. Overdubs copy the pages they touch and leave the rest shared, which
//   is what makes undo possible. When the pool runs out, undo steps are given up
//   first; only then does a recording end early (see TrackStatus::memoryFull).
//
// Time
//   The first loop sets the length. Later tracks are a multiple or a fraction of it
//   and stay in step with it. A loop recorded on the grid of the Transport also stays
//   in step with the Transport: a bar is rarely a whole number of samples, so the
//   position is compared with the grid in every block and a slip of one sample is
//   put right under a crossfade.
//   A loop that was played freely can join the grid as well: give the Transport the
//   tempo from tempoForLoop() and start the Transport, or start the loop on a beat, or
//   use Action::startOver. Drums that count their bars from the same ppq then play in
//   step with the loops: the drum machine's Clock::host, and inside the engine also its
//   Clock::rig, because the engine keeps the two together (see onGrid()).

#include "../dsp/core/Effect.h"

#include <functional>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace mr
{
class Looper
{
public:
    static constexpr int kTracks = 4;
    static constexpr double kMaxTrackSeconds = 360.0;
    static constexpr double kCrossfadeSeconds = 0.010;  // at the loop point and at every jump
    static constexpr double kMinLoopSeconds = 0.050;    // a shorter recording is discarded

    // --- commands ------------------------------------------------------------
    // The numbers are stored in presets (Binding::param): only add at the end.
    enum class Action
    {
        main,        // one switch for all: record, then play or overdub, overdub on/off, play
        record,      // records an empty track, switches overdub on a full one
        overdub,     // like record, but goes straight from recording to overdubbing
        play,        // ends a recording or an overdub, starts the track, fires a one-shot again
        stop,        // a second press does not wait for the grid or for the fade
        clear,
        undo, redo,  // the last overdub
        undoRedo,    // whichever of the two is possible
        mute, reverse, halfSpeed, doubleSpeed, oneShot, shuffle,  // toggles
        playAll, stopAll, clearAll,
        selectNext,
        startOver,   // all loops from the beginning: on the grid if there is one
        nextPart,    // the next track that holds something takes over from the part that plays, see Turns
        reverseSolo, // on, off: what is played from now on comes back to front, one stretch later; the loops go on as they are
        count
    };

    // Track 0..3, or -1 for the selected one. False when the queue is full, which
    // only happens while no audio is running.
    bool perform (Action, int track = -1) noexcept;

    // The same as one flat list, for Binding::param of Target::looper. Five numbers per
    // action: for the selected track, then for each track. New actions do not move old
    // numbers. The name is empty where a track makes no difference: skip it in menus.
    static constexpr int kNumCommands = (int) Action::count * (kTracks + 1);
    bool performCommand (int command) noexcept;
    // For a switch that is held: `down` when it is pressed, and again when it is let go. Reverse Solo is on for as long
    // as it is down; every other command acts when it is pressed.
    bool holdCommand (int command, bool down) noexcept;
    static std::string commandName (int command);

    void selectTrack (int) noexcept;
    int  selectedTrack() const noexcept;

    // --- settings ------------------------------------------------------------
    enum class Speed { half, normal, twice };

    // How long a track recorded after the first loop may be.
    enum class Length
    {
        automatic,   // the nearest of 1/8, 1/4, 1/2, 1, 2, 3... times the first loop
        ratio,       // exactly multiply / divide times the first loop, ends by itself
        free         // as long as it was played, not in step with the others
    };

    // Replays the loop cut into slices. The track keeps its place underneath: overdubs
    // land in the straight loop, and switching off returns to it in time.
    struct Shuffle
    {
        bool on = false;
        int slices = 16;             // 2..64, halved while a slice would be too short
        bool keepOrder = false;      // false: a new order in every pass
        float reverse = 0.25f;       // chances 0..1, drawn for every slice
        float octave = 0.15f;        // up or down with equal chance
        float repeat = 0.2f;         // the start of the slice two, three or four times
        bool operator== (const Shuffle&) const = default;
    };

    struct TrackSettings
    {
        float levelDb = 0.0f;        // -60 and below is silent
        float pan = 0.0f;            // -1..1, lowers the far side only
        bool mute = false, reverse = false, oneShot = false;
        Speed speed = Speed::normal;
        float decay = 0.0f;          // what the loop loses per pass while overdubbing: 0 keeps
                                     // everything, 1 replaces it
        float fadeInSeconds = 0.0f, fadeOutSeconds = 0.0f;  // for play and stop
        Length length = Length::automatic;
        int multiply = 1, divide = 1;                       // for Length::ratio, 1..64
        Shuffle shuffle;
        bool operator== (const TrackSettings&) const = default;
    };

    enum class Quantise { off, beat, bar };
    // Which tracks may sound together. A part that takes over starts from its beginning on the very sample on which the
    // other one ends; a second press calls it off, another track takes its place in the queue. An empty track waits in
    // the same way and records from there on.
    enum class Turns
    {
        together,    // all
        inTurn,      // one at a time: verse, chorus, bridge
        overFirst    // track 1 goes on, tracks 2 to 4 take turns over it
    };
    enum class ChangeAt
    {
        partEnd,     // when the part that plays has come to its end; without one, when track 1 comes round
        grid         // on the next beat or bar, as quantise says; at once when it is off
    };
    enum class Follow
    {
        off,         // the Transport only provides the grid
        lock,        // loops that fit the tempo and began on a beat keep in step with it
        startStop    // and loops start and stop with it
    };
    enum class Position { beforeGrid, afterGrid };

    struct Settings
    {
        float levelDb = 0.0f;        // all tracks
        Quantise quantise = Quantise::off;  // recording, play, stop, reverse and speed
        double beatQuarters = 1.0;   // one beat in quarter notes: 0.5 for 7/8, 1.5 for 6/8
        int beatsPerBar = 4;
        Follow follow = Follow::lock;
        bool overdubAfterRecord = false;    // what Action::main does at the end of a recording
        int countInBeats = 0;        // 0..16
        float clickDb = -12.0f;      // -60 and below is silent
        bool autoStart = false;      // recording waits for a signal; replaces the count-in
        float thresholdDb = -40.0f;  // peak level that counts as a signal
        int latencySamples = 0;      // from output to input: overdubs are laid down this much
                                     // earlier, where the player heard them
        Position position = Position::afterGrid;  // where the engine places process()
        Turns turns = Turns::together;
        ChangeAt changeAt = ChangeAt::partEnd;
        bool reverseSolo = false;
        double soloBeats = 1.0;      // length of the stretches that are turned round, 0.25 .. 8 beats, four seconds at most
        bool operator== (const Settings&) const = default;
    };

    // Out-of-range values are clamped. The getters return what is in force.
    void setTrack (int track, const TrackSettings&) noexcept;
    const TrackSettings& track (int track) const noexcept;
    void setSettings (const Settings&) noexcept;
    const Settings& settings() const noexcept;
    Position position() const noexcept;      // any thread: the engine reads it in process()

    // --- display -------------------------------------------------------------
    enum class State { empty, armed, recording, overdubbing, playing, stopped };
    enum class Waiting
    {
        nothing,
        grid,        // for the next beat or bar
        signal,      // for the input to pass the threshold
        countIn,
        length,      // recording on until the loop has its proper length
        turn         // for the part that plays to end
    };

    struct TrackStatus
    {
        State state = State::empty;
        Waiting waiting = Waiting::nothing;
        int beatsLeft = 0;           // of the count-in
        int position = 0;            // frames; the straight position also while shuffling
        int playhead = 0;            // frames: where the sound comes from
        int length = 0;              // frames; while recording, what there is so far
        bool canUndo = false, canRedo = false;
        bool reverse = false;        // in force: a change may be waiting for the grid
        Speed speed = Speed::normal;
        bool shuffling = false, fading = false;
        bool inStep = false;         // follows the first loop
        bool memoryFull = false;     // the last recording or overdub ran out of memory
        float peak = 0.0f;           // output level of the last block
    };
    TrackStatus status (int track) const noexcept;

    // Peak level (0..) of the waveform, spread over `points` values. Returns false and
    // zeros for an empty track. While recording it covers what there is so far.
    bool overview (int track, float* out, int points) const noexcept;

    struct MasterStatus
    {
        int length = 0;              // frames of the first loop, 0 when there is none
        double quarters = 0.0;       // its length on the grid, 0 when it is not on one
        bool locked = false;         // in step with the Transport right now
    };
    MasterStatus master() const noexcept;

    // What really happened, and when: every change of part, and every loop that was written to a file. Bars count from 1
    // and carry their part, so 17.5 is the middle of bar 17; 0 while the Transport stood still.
    struct Event
    {
        enum class Kind { changed, recorded, saved } kind = Kind::changed;      // recorded: the part that took over was an empty track
        int from = -1, to = -1;      // tracks; -1: nothing played before
        double askedBar = 0.0, bar = 0.0;
        int passes = 0;              // how often the part that ended had come round
        int64_t frame = 0;           // samples since prepare()
    };
    static constexpr int kEvents = 32;
    // The newest first, at most `most` and never more than kEvents. Any thread but the audio thread.
    int events (Event* out, int most) const noexcept;
    uint32_t eventCount() const noexcept;    // rises with every one

    // The tempo at which the first loop is a whole number of bars, or the half, quarter...
    // of one if it is short: from 80 up to 160 bpm. For a loop that was recorded on the
    // grid the tempo it was recorded to. 0 without a loop.
    double tempoForLoop() const noexcept;

    double freeSeconds() const noexcept;     // what is left in the pool, for one track
    double poolSeconds() const noexcept;

    // --- files ---------------------------------------------------------------
    // UTF-8 paths. Saves 32-bit float at the running sample rate, forwards and at normal
    // speed, with the place of the track in the grid. The file appears only when complete.
    bool saveTrack (int track, const std::string& path, std::string& error);
    // Replaces the track; it is stopped afterwards. Reads PCM of 8 to 32 bits and float,
    // mono or stereo (more channels: the first two), and converts the sample rate.
    // `wanted` is asked once more when the file is read and only has to be put in; when it
    // says no, the track stays as it is and the error is empty.
    bool loadTrack (int track, const std::string& path, std::string& error, const std::function<bool()>& wanted = {});

    // --- running -------------------------------------------------------------
    Looper();
    ~Looper();
    Looper (const Looper&) = delete;
    Looper& operator= (const Looper&) = delete;

    // Loops survive: a new block size changes nothing, a new sample rate stops and
    // converts them. May throw std::bad_alloc. A machine that is short of memory can ask
    // for a smaller pool.
    void prepare (double sampleRate, int maxBlock, double poolSeconds = kTracks * kMaxTrackSeconds);
    // The same without the memory, which is then taken by the first command that records
    // or the first loadTrack(), never by process(). A looper in use is prepared at once.
    void prepareLater (double sampleRate, int maxBlock, double poolSeconds = kTracks * kMaxTrackSeconds);
    // Takes it now, a few milliseconds of work, so that the first press on a pedal is not
    // late. For when the looper comes into view. False when there is not enough memory.
    bool wake() noexcept;
    bool hasMemory() const noexcept;
    void process (float* left, float* right, int n, const Transport&) noexcept;
    // Reverse Solo by itself, in place. process() does it as well, unless this was called for the same block: a host that
    // keeps the loops and the hands apart calls it first.
    void solo (float* left, float* right, int n, const Transport&) noexcept;
    // Any thread: something is played, recorded or waited for in time with the Transport,
    // so its position must not be changed now.
    bool onGrid() const noexcept;
    // Any thread: a track takes down what process() is given. Its place in the signal
    // must not change now, or the loop would keep a jump for good.
    bool recordsInput() const noexcept;
    // Stops everything at once. Recorded loops stay; Action::clearAll removes them.
    void reset() noexcept;
    // Optional: from a timer on the control thread. Keeps memory ready so that even the
    // first write to a page costs the audio thread nothing. perform() does this as well.
    void idle() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace mr
