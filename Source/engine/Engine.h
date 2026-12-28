#pragma once
// The rig: a 6 x 11 grid of blocks, its routing, presets, scenes and bindings.
// Free of JUCE so that it can move to the workstation unchanged.
//
// Threads
//   control thread  every public method except process(). One thread at a time.
//   audio thread    process() only: no locks, allocation, file access, exceptions.
// The control thread edits a RigState, compiles it to an immutable Graph and
// hands that over through an atomic pointer. The audio thread hands old graphs
// back, and the control thread frees them in collectGarbage().
//
// Signal flow
//   Every row is a stereo bus running left to right through columns 0..kColumns - 1.
//   Boundary c is the point in front of column c; the last one follows the last column.
//   At a boundary, row r receives
//       (cut at (c, r) ? 0 : its own signal) + sum of links at c that point to r
//   and all links read the signals from before the boundary. Nothing can run
//   backwards, so every layout is valid and there are no feedback loops.
//   Where rows of different latency meet, the earlier ones are delayed to match.

#include "../dsp/core/Effect.h"
#include "KeyZone.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mr
{
constexpr int kRows = 6;
constexpr int kColumns = 24;     // room for a long row. The interface shows 11 and grows with the rig; the workstation's screen has 11
constexpr int kNumInputs = 6;    // guitar L/R, mic, aux, return L/R
constexpr int kNumOutputs = 4;   // main L/R, send L/R
constexpr int kNumScenes = 8;
constexpr int kNumKnobs = 6;     // the workstation's encoders
constexpr int kNumMacros = 6;
constexpr int kNumSwitches = 3;  // the workstation's footswitches

using BlockId = uint32_t;        // unique within a rig, 0 means none

struct Cell { int row = 0, column = 0; bool operator== (const Cell&) const = default; };

struct BlockState
{
    BlockId id = 0;
    std::string effectId;
    Cell cell;
    bool enabled = true;
    float mix = 1.0f;            // dry/wet around the whole block
    float levelDb = 0.0f;        // after the block
    bool  dryStays = false;      // the level is that of the effect alone, and the dry sound of a mix stays as it came. See Impl::clean()
    float inputDb = 0.0f;        // in front of it, and taken back behind it: how many volts a pedal or an amp sees. Not in a scene.
    std::vector<float> values;   // one per ParamSpec, in its units
    std::string resource;        // file of a NAM model or impulse response
    std::array<int, kNumKnobs> quickParams { 0, 1, 2, 3, 4, 5 }; // -1 leaves a knob free
    bool trails = false;         // switched off, the tail rings out next to the dry signal
    int sidechainRow = -1;       // the row whose signal the effect gets as its side chain, -1: none
    bool pinned = false;         // stays when another rig is loaded: the player's wish, never part of a preset
    KeyZone keys;                // which keys an instrument plays
    std::string data;            // what the player made inside an instrument (OwnWork in Effect.h), empty: as it comes
};

// Whether a new block of this effect starts out with trails: delays and reverbs do.
// For everybody who fills in a BlockState by hand.
inline bool trailsByDefault (const std::string& effectId) { return effectId.starts_with ("delay.") || effectId.starts_with ("reverb."); }

enum class Band { full, low, high };

struct Link
{
    int boundary = 0, fromRow = 0, toRow = 0;
    float gainDb = 0.0f, pan = 0.0f;   // pan -1..1
    bool invert = false;
    Band band = Band::full;            // low + high of one crossover sum flat
    float crossoverHz = 250.0f;
    bool operator== (const Link&) const = default;
};

enum class RowSource { none, guitarStereo, guitarLeft, guitarRight, mic, aux, returnStereo };
enum class RowSink   { none, main, send, both };

struct RowState
{
    RowSource source = RowSource::none;
    RowSink sink = RowSink::none;
    float inputDb = 0.0f, outputDb = 0.0f, pan = 0.0f;
    bool mute = false, solo = false;
    bool operator== (const RowState&) const = default;
};

struct SceneState
{
    std::string name;
    struct Entry { BlockId block; bool enabled; std::vector<float> values; float mix, levelDb; };
    std::vector<Entry> entries;        // empty: this scene was never stored
};

// One knob, switch, pedal or MIDI controller moving one parameter.
struct Binding
{
    enum class Source { knob, footswitch, expression, midiCc, macro };
    enum class Target { parameter, enabled, mix, level, scene, tempoTap, looper, drums, tuner, keys, preset };      // keys: param is a command of whoever plays the notes, see onKeys(). preset: 0 the one before, 1 the next, see onPreset()
    Source source = Source::knob;
    int sourceIndex = 0;
    int midiChannel = 0;               // 0: any
    Target target = Target::parameter;
    BlockId block = 0;
    int param = 0;                     // parameter index, scene number or command; kOneMix: the Mix of a delay or reverb without such a dial
    float from = 0.0f, to = 1.0f;      // positions 0..1 along the parameter's travel
    bool latching = true;
};
// A job for the stage moves no effect: it means the same in every rig, so the pedal that has it can belong to the player.
inline bool ofStage (const Binding& b) noexcept { return b.target > Binding::Target::level; }
inline bool sameJob (const Binding& a, const Binding& b) noexcept { return a.source == b.source && a.sourceIndex == b.sourceIndex && a.midiChannel == b.midiChannel && a.target == b.target && a.block == b.block && a.param == b.param; }

struct RigState
{
    std::string name = "Init";
    double bpm = 120.0;
    std::array<float, kNumScenes> levelsDb {};   // how much louder the app played each scene when it was saved, so that it comes back as loud
    std::array<float, kNumScenes> keysDb {};     // and what of that the rows of the instruments do not take part in: they do not depend on how hard strings are struck
    std::array<RowState, kRows> rows;
    std::vector<BlockState> blocks;
    std::vector<Link> links;
    std::array<std::array<bool, kRows>, kColumns + 1> cuts {};
    std::array<SceneState, kNumScenes> scenes;
    int activeScene = 0;
    std::vector<Binding> bindings;
};

// Brings the pinned blocks of one rig into another that takes its place. Returns how many found none.
int carryPinned (const RigState& from, RigState& to);

// Puts another rig into the rows of one that are free. needs, free: how many rows; rows: where it went, first: its first block.
struct Beside { bool done = false; int needs = 0, free = 0; std::vector<int> rows; BlockId first = 0; };
Beside layBeside (const RigState& from, RigState& to, const std::array<float, kRows>& gainDb, BlockId next);      // gainDb: of each row of `from`

// JSON with a "format" number. Unknown effects are kept as placeholders, so a
// preset from a newer version survives being opened and saved by an older one.
std::string toJson (const RigState&);
std::optional<RigState> rigFromJson (const std::string& json, std::string& error);
// The pedals of a player, which are in no rig: a file of their own.
std::string pedalsToJson (const std::vector<Binding>&);
std::optional<std::vector<Binding>> pedalsFromJson (const std::string& json, std::string& error);

// A value that a file does not have, because its effect had fewer when it was saved: what the
// effect did before the value came, never what the app recommends today.
inline float valueInOldFiles (const ParamSpec& s) noexcept { return std::isnan (s.before) ? s.def : s.before; }
// The same for a whole rig and its scenes. Engine::load() does it; for whoever compares files.
void fillOldValues (RigState&, const Registry&);

struct GlobalSettings
{
    float inputGainDb = 0.0f, outputGainDb = 0.0f;
    struct EqBand { bool on = false; float hz = 1000.0f, q = 0.707f, db = 0.0f; };
    // Low shelf, three peaks, high shelf. At rest they stand apart, so that each can be taken hold of.
    std::array<EqBand, 5> mainEq { { { false, 100.0f, 0.707f, 0.0f }, { false, 300.0f, 1.0f, 0.0f }, { false, 1000.0f, 1.0f, 0.0f }, { false, 3500.0f, 1.0f, 0.0f }, { false, 9000.0f, 0.707f, 0.0f } } };
    struct Comp { bool on = false; float thresholdDb = -20.0f, ratio = 2.0f, attackMs = 20.0f, releaseMs = 150.0f, makeupDb = 0.0f, mix = 1.0f; };
    // A studio preamplifier in front of both, off as the app comes. type: Console, Tube, Tape. drive 0..10, tone -5..5
    struct Pre { bool on = false; int type = 0; float drive = 3.0f, tone = 0.0f, levelDb = 0.0f; };
    Pre mainPre;
    Comp mainComp;                     // behind the equaliser, in front of the output level and the limiter
    bool limiter = true;               // safety limiter on the main output
    float tunerReferenceHz = 440.0f;
    bool tunerMutes = true;
    bool spillover = true;             // tails of the previous rig ring out
    bool takeover = false;             // a MIDI knob moves a value only from where it meets it, so that nothing jumps
};

// What keeps a block from sounding as it was saved. Found out while the rig runs, never part of it.
struct BlockTrouble
{
    enum class Kind { missingEffect, missingFile, unreadableFile, faulty };
    BlockId block = 0;
    Kind kind = Kind::missingFile;
    std::string reason;                // a whole sentence
    std::string file;                  // which one, UTF-8
    bool givenUp = false;              // faulty: silent until a setting changes or retry(). Otherwise it is tried again by itself
};

// What goes for good when another effect takes the place of a block. One undo brings all of it back.
struct ReplaceCost
{
    std::vector<Binding> bindings;     // knobs, pedals, MIDI and macros that moved its parameters
    int scenes = 0;                    // stored scenes in which its parameters stand elsewhere than now
    std::string resource;              // its file
    bool any() const noexcept { return ! bindings.empty() || scenes > 0 || ! resource.empty(); }
};

// Who needs the tempo as it is. The rig itself does not: then another rig brings its own.
enum class TempoOwner { rig, drums, song, loop, held };      // held: the player has locked it

struct TunerReading { bool valid = false; float hz = 0.0f; int midiNote = 0; float cents = 0.0f; };

struct Meters
{
    std::array<std::atomic<float>, kNumInputs> input {};
    std::array<std::atomic<float>, kNumOutputs> output {};
    std::array<std::array<std::atomic<float>, kColumns + 1>, kRows> grid {}; // peak at each boundary
    std::atomic<float> cpu { 0.0f };   // share of the block's real-time budget
    std::atomic<int> overloads { 0 };
    std::atomic<float> comp { 0.0f };      // dB the compressor of the output takes away just now
    std::atomic<float> limiter { 0.0f };   // dB the limiter at the output takes away, falling slowly
};

struct AudioIO
{
    const float* const* inputs = nullptr;   int numInputs = 0;
    float* const* outputs = nullptr;        int numOutputs = 0;
    float* const* rig = nullptr;            // when given, two sides: what the rig alone plays, before loops, drums and click are added
    float* const* loops = nullptr;          // and what each of these adds, two sides as well
    float* const* drums = nullptr;
    float heard = 1.0f;                     // how much of the rig goes to the outputs: 0 when it is monitored elsewhere. `rig`, the loops and the drums stay as they are; needs `rig`
    const NoteEvent* notes = nullptr; int numNotes = 0;      // keys, wheels and pedals for the instruments, in order, offsets from the start of this block
    int numSamples = 0;
    Transport host;
    bool useHostTempo = false;
    bool unhurried = false;                 // it is written to a file and no clock waits: what rings out is never cut short to save time
};

class Looper;
class DrumMachine;

class Engine
{
public:
    explicit Engine (const Registry&);
    ~Engine();

    void prepare (double sampleRate, int maxBlock);
    void process (const AudioIO&) noexcept;
    // Rows that do not depend on each other are played on this many threads beside the audio thread, when that saves time. The sound is the same to the
    // last bit. 0: everything on the audio thread. May be called at any time; a negative number asks for what this computer has to spare.
    // always: also where it saves nothing, for tests.
    void useCores (int helpers, bool always = false);
    int  cores() const noexcept;                         // helpers in use
    int  latencySamples() const noexcept;
    Transport clock (bool& heard) const noexcept;        // audio thread, before process(): where the rig's own beat stands, and whether drums or loops follow it
    void collectGarbage();                       // call from a timer, about 10 times a second

    // --- editing -----------------------------------------------------------
    const RigState& state() const noexcept;
    void load (RigState, bool undoable = false); // a new rig, with spillover; undoable: one undo brings the old one back
    Beside addBeside (RigState, float gainDb = 0.0f, float keysDb = 0.0f);      // another rig in the free rows of this one, which plays on; one step of undo. gainDb: louder or softer than it was saved; keysDb: its instruments besides
    void setName (const std::string&);           // after saving under a new name, also for the steps of undo
    // Another rig for as long as somebody listens to it. The player's own comes back exactly as it
    // was, with all that undo and redo know. load() ends it as well.
    void audition (RigState);
    void endAudition();
    const RigState& ownState() const noexcept;   // the player's, also during an audition: what is saved
    uint64_t revision() const noexcept;          // rises with every change of state()
    uint64_t rigNumber() const noexcept;         // a new one with every load(); undoing that load gives the old one back
    bool edited() const noexcept;                // changed since load(), other than by a pedal, MIDI or tapping

    BlockId addBlock (const std::string& effectId, Cell);  // 0 if the cell is taken or the id unknown
    bool moveBlock (BlockId, Cell);              // swaps when the target is taken
    int  emptyAt (Cell) const;                   // how many empty places in a row this one belongs to that can be closed; 0: it is taken, or nothing stands behind it
    bool closeGap (Cell);                        // what stands behind them moves up. The way of the signal stays: nothing passes a split or a cut
    // Beside the block in that cell, whose neighbours move over by one. The order of
    // everything else on the row stays, splits and cuts included. Nothing happens when
    // there is no room (0 or false). An empty cell is simply taken.
    BlockId insertBlock (const std::string& effectId, Cell, bool after);
    bool moveBlockBeside (BlockId, Cell, bool after);
    BlockId duplicateBlock (BlockId, Cell);
    bool replaceBlock (BlockId, const std::string& effectId);
    ReplaceCost costOfReplacing (BlockId) const;
    void shareWithScenes (BlockId);              // its parameters as they are now, in every stored scene that knows it
    void removeBlock (BlockId);

    bool setLink (const Link&);                  // adds, or updates the same boundary/from/to
    void removeLink (int boundary, int fromRow, int toRow);
    // The same link in another place, in one step. It takes the place of one that is there.
    bool moveLink (const Link& which, int boundary, int fromRow, int toRow);
    // The row with everything on it, its splits and side chains included; the others close up.
    void moveRow (int row, int to);
    void clearRow (int row);                          // its effects and routes go, what comes in and goes out stays
    void deleteRow (int row);                         // the whole row goes and those below move up
    void setCut (int boundary, int row, bool);
    void setRow (int row, const RowState&);

    // Reach the audio thread through atomics, without a new graph.
    void setParameter (BlockId, int param, float value);
    void setParameters (BlockId, int first, float one, int second, float two);   // two that one dial moves: one step of undo
    void setParameters (BlockId, const std::vector<std::pair<int, float>>&);     // or more of them; the last one says which dial it is
    void setOneMix (BlockId, float mix);         // the one Mix of a delay or a reverb, 0..1, whatever it moves there: see OneMix.h
    void setPinned (BlockId, bool);
    int pinnedLeftOut() const noexcept;          // pinned effects for which the last rig had no place
    void setRigGain (float db);                  // makes presets equally loud: behind the rig, in front of loops and drums. Not part of a rig
    void setRigGains (const std::array<float, kNumScenes>& db);                  // the same for each scene: it changes with the scene
    const std::array<float, kNumScenes>& rigGains() const noexcept;
    // Asked for the levels of every rig that comes, before the first of it is heard: set afterwards they would come a moment too late.
    void levelWith (std::function<void (const RigState&, std::array<float, kNumScenes>& all, std::array<float, kNumScenes>& keys)>);
    // On top of that for the rows that only instruments play, in dB and for each scene: where strings are lifted because they are
    // struck softly, keys are not.
    void setKeysGains (const std::array<float, kNumScenes>& db);
    const std::array<float, kNumScenes>& keysGains() const noexcept;
    float keysGain() const noexcept;
    void keepRigGains();                         // the rig was saved with them: they are its own now, and no change
    float rigGain() const noexcept;              // that of the scene that plays
    void setEnabled (BlockId, bool);
    void setMix (BlockId, float);
    void setLevel (BlockId, float db);
    void setInput (BlockId, float db);           // -24..12
    bool setResource (BlockId, const std::string& path, std::string& error);
    // What is made inside an instrument, as text. drag: goes on with the change before, for a line that is drawn.
    bool setData (BlockId, const std::string& text, std::string& error, bool drag = false);

    // Blocks that do not sound as they should, with the reason. Usually none: cheap to ask for often.
    std::vector<BlockTrouble> troubles() const;
    // Reads the file again, makes the effect again, or lets a muted one play. No change of the rig.
    // False when it is still in trouble, and why. A muted effect says so later, in troubles().
    bool retry (BlockId, std::string& error);

    // Switching a block with trails off mutes its input and lets its tail ring out.
    void setTrails (BlockId, bool);
    // The effect hears that row, mono, as it is in front of the block's own column. If
    // the block's row is the later one, the side chain is delayed to match. -1: none.
    void setSidechain (BlockId, int row);
    void setKeys (BlockId, const KeyZone&);      // of an instrument; reaches the audio thread like a parameter
    float costOf (BlockId) const noexcept;       // what an instrument takes of the time there is, 1: all of it

    void storeScene (int);
    void nameScene (int, const std::string&);
    void recallScene (int);                      // no gap: nothing is rebuilt
    // Whether something was turned since the active scene was stored. What a pedal, a macro or MIDI moves does not count: it is played, not changed.
    bool sceneAltered() const;
    std::vector<SceneState::Entry> sceneNow() const;                       // the present sound as storeScene() would take it
    void putScene (int, std::vector<SceneState::Entry>);                    // into that scene, without playing it; one step
    void clearScene (int);                       // empty again, and without a name; what sounds goes on. One step

    void setBinding (const Binding&);
    void removeBindings (Binding::Source, int sourceIndex);
    void removeBinding (const Binding&);         // this one only, in one step
    // Applies every binding of that control. Position 0..1.
    void moveControl (Binding::Source, int sourceIndex, float position, int midiChannel = 0);
    const std::vector<Binding>& waiting() const noexcept;      // MIDI knobs that were moved and have not met their value yet
    void onKeys (std::function<void (int command)>);      // called by moveControl() for Target::keys
    // The pedals of the player: a second list, only of jobs for the stage, that load(), undo and files leave alone. moveControl()
    // comes to it after the bindings of the rig, and a controller that has a job in the rig does only that one.
    void setPedals (std::vector<Binding>);
    const std::vector<Binding>& pedals() const noexcept;
    void onPreset (std::function<void (int way)>);        // called by moveControl() for Target::preset. It must not load at once

    void undo();
    void redo();
    // After replaceBlock(): what stood on the old effect in `before` goes to the new one where follow[i] names the dial that does the same there (-1: none does).
    // values: the settings, also those in the scenes, at the same place on the dial, or as the same number where both count in the same unit. The controls always.
    void carryOver (BlockId, const RigState& before, const std::vector<int>& follow, bool values);
    void joinSteps (int count);                  // the last ones are undone together
    void beginStep();                            // until endStep() everything is one step, however many controls move and however long it takes: a stroke over
    void endStep();                              // a row of faders, a microphone that is carried about. When nothing changes there is no step
    // Edits that belong together: all of them or, when it returns false, none. Then everything is as
    // it was, with all that undo and redo know.
    bool attempt (const std::function<bool()>& edits);
    bool canUndo() const noexcept;
    bool canRedo() const noexcept;

    // --- global ------------------------------------------------------------
    void setGlobals (const GlobalSettings&);
    const GlobalSettings& globals() const noexcept;
    void setTempo (double bpm);
    void tapTempo (double secondsNow);
    // While a loop, a song or the drums run, a rig that is loaded over another keeps the tempo that is
    // heard. Its own is offered until it is taken or another one is set. A loop and a song are never
    // pulled off their beat: takeTempo() then waits until they have stopped. True: it is taken now.
    TempoOwner tempoOwner() const noexcept;
    double offeredTempo() const noexcept;        // 0: none
    void holdTempo (bool) noexcept;              // another rig, its scenes and its file leave the tempo as it is
    bool tempoHeld() const noexcept;
    double ownTempo() const noexcept;            // the one that belongs to the rig, heard or offered: what is saved with it
    bool takeTempo();
    bool takesTempoLater() const noexcept;
    void keepTempoWhile (std::function<bool()> songPlays);     // the engine knows nothing of songs
    void setTunerActive (bool);
    bool tunerOn() const noexcept;
    TunerReading tuner() const noexcept;

    Looper& looper() noexcept;
    DrumMachine& drums() noexcept;
    // Kit, pattern, mix, song and every pattern that is not as it came. Whether the drums
    // are running is not part of it. On an error nothing is changed.
    std::string drumsToJson();
    bool drumsFromJson (const std::string& json, std::string& error);
    const Meters& meters() const noexcept;
    const Registry& registry() const noexcept;
    // Reported by an effect at run time (gain reduction, model name...), or null.
    const Effect* effectFor (BlockId) const noexcept;
    Effect* instrumentFor (BlockId) noexcept;    // for what only an instrument can do, such as taking a sample; null for all others

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace mr
