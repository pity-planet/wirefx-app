#pragma once
// The contract every effect block implements. No JUCE in here, so the same code
// runs in the plugin, in the offline tests and later on the workstation itself.

#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace mr
{
// How the block was made. Shown to the user next to the block's name.
enum class Method
{
    circuit,      // netlist with component values, solved per sample
    behavioural,  // built from published controls, ranges and measured behaviour
    utility       // mixers, meters, routing: nothing is being modelled
};

enum class Unit { none, percent, decibel, hertz, milliseconds, seconds, semitones, cents, ratio, degrees, bpm, choice, onOff };

struct ParamSpec
{
    std::string id;                    // stable, used in saved presets
    std::string name;                  // shown on the knob
    Unit unit = Unit::none;
    float min = 0.0f, max = 1.0f, def = 0.5f;
    float skew = 1.0f;                 // 1 = linear; below 1 gives the low end more travel
    std::vector<std::string> choices;  // for Unit::choice; the value is the index
    bool tempoSync = false;            // a time or rate that can follow the tempo
    float edge = std::numeric_limits<float>::quiet_NaN();    // a gain: soft playing is clean here and hard playing breaks up
    float before = std::numeric_limits<float>::quiet_NaN();  // the default that the rigs of the app were made with
};

struct EffectInfo
{
    std::string id;                    // stable, used in saved presets
    std::string name;                  // our own name for the block
    std::string category;
    std::string reference;             // hardware whose behaviour it follows, empty if none
    std::string note;                  // what is modelled and what is approximated
    Method method = Method::behavioural;
    std::vector<ParamSpec> params;
    bool instrument = false;           // makes a sound of its own from notes; what comes in is passed on beside it
    float inputDb = 0.0f;              // how a block comes: in front of it and taken back behind it, see BlockState::inputDb
    float levelDb = 0.0f;              // and its level
};

// A key, a wheel or a pedal, for the blocks that make a sound of their own.
struct NoteEvent
{
    enum class Kind : unsigned char { on, off, bend, pressure, keyPressure, modulation, breath, sustain, allOff,
                                     keyBend, timbre, keyTimbre };      // takes are kept with these numbers: new ones at the end
    Kind kind = Kind::on; unsigned char note = 60, channel = 0;
    float value = 0.0f;                // on, off: how hard, 0..1; bend: semitones; the others 0..1
                                       // keyBend: semitones of this key alone, until its next on; timbre: 0.5 as it is, above it brighter
    int offset = 0;                    // samples from the start of the block; events come in order
};

struct Transport
{
    double bpm = 120.0;
    double ppq = 0.0;
    bool playing = false;
    const NoteEvent* notes = nullptr;  // on their way to the instruments; a block reads those in Block, which are its own
    int numNotes = 0;
};

struct Block
{
    float* left = nullptr;
    float* right = nullptr;
    int numSamples = 0;
    const float* sidechain = nullptr;  // null when nothing is routed to it
    Transport transport;
    const NoteEvent* notes = nullptr;  // only for blocks with EffectInfo::instrument
    int numNotes = 0;
};

class Effect
{
public:
    virtual ~Effect() = default;

    // Called off the audio thread. The only place allowed to allocate.
    virtual void prepare (double sampleRate, int maxBlock) = 0;

    // The rest runs on the audio thread: no locks, allocation, file access or logging.
    virtual void reset() noexcept = 0;
    virtual void setParameter (int index, float value) noexcept = 0; // in the units of ParamSpec
    virtual void process (Block& block) noexcept = 0;                // in place, stereo

    virtual int    latencySamples() const noexcept { return 0; }
    virtual double tailSeconds() const noexcept    { return 0.0; }

    // Blocks that play a file (NAM model, impulse response). Called on the
    // control thread while process() may be running, so the new resource has to
    // be handed over through an atomic and the old one freed in collectGarbage().
    // On failure the block keeps what it had and `error` says why.
    virtual bool loadResource (const std::string& /*path*/, std::string& error) { error = "This block does not use a file."; return false; }
    virtual void collectGarbage() {}

    // Live values for the display, such as gain reduction in dB. Any thread.
    // Whatever compresses or limits gives its reduction, 0 dB and up, under a name that begins with
    // "Gain reduction"; one with several bands gives the most of them first and then each band. The
    // app shows it on the card and in the chain, and Tests/ReductionTest asks every compressor for it.
    virtual int   numReadouts() const noexcept                 { return 0; }
    virtual const char* readoutName (int) const noexcept       { return ""; }
    virtual float readout (int) const noexcept                 { return 0.0f; }
};

// What a player makes inside an instrument and no dial can hold: steps, a patch, partials, a key map. It is text, kept in the
// rig beside the file (BlockState::data). An instrument that has it derives from this as well; no other effect knows of it.
class OwnWork
{
public:
    virtual ~OwnWork() = default;

    // On the control thread while process() may be running, like loadResource(). An empty text: as the effect comes. What is
    // not known in it is left out. On failure the block keeps what it had and `error` says why.
    virtual bool loadData (const std::string& text, std::string& error) = 0;

    // What the player should know about the file that plays, such as samples that are missing. Empty: nothing.
    virtual std::string remarks() const { return {}; }
};

struct EffectDef
{
    EffectInfo info;
    std::function<std::unique_ptr<Effect>()> create;
};

class Registry
{
public:
    // Returns false for a duplicate id, so a clash shows up in the tests.
    bool add (EffectDef def)
    {
        if (find (def.info.id) != nullptr) return false;
        defs_.push_back (std::make_unique<EffectDef> (std::move (def)));
        return true;
    }

    const EffectDef* find (const std::string& id) const noexcept
    {
        for (const auto& d : defs_) if (d->info.id == id) return d.get();
        return nullptr;
    }

    const std::vector<std::unique_ptr<EffectDef>>& all() const noexcept { return defs_; }

private:
    std::vector<std::unique_ptr<EffectDef>> defs_;
};
} // namespace mr
