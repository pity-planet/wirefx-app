#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "../dsp/Catalog.h"
#include "../engine/DrumMachine.h"
#include "../engine/Engine.h"
#include "../engine/InputSetup.h"
#include "../engine/Looper.h"
#include "Brand.h"
#include "Keys.h"
#include "Recorder.h"
#include "Tracks.h"
#include "Along.h"
#include "Chime.h"

// What only the desktop app can do. Empty inside a DAW.
struct StandaloneApp
{
    std::function<void()> audioSettings;
    std::function<bool()> inputMuted;
    std::function<void (bool)> muteInput;
    std::function<juce::String()> deviceName;
    juce::AudioDeviceManager* devices = nullptr;
    std::function<void()> save;                  // the choice of device survives a restart
    std::function<bool()> firstRun;              // the player has not been asked yet what is plugged in where
    std::function<void()> welcomed;
    std::function<bool (const juce::String&)> firstTime;     // true when it is asked about this for the first time, and never again: what is said only once
    int brokeOff = 0;                            // how many runs before this one did not come to an end
    std::function<void()> bringBack;             // after two of them: the rig that was put aside
};

// Which input channel carries what. Channels count from 0, -1: not used.
struct GateChoice { bool on = false; float thresholdDb = -70.0f, releaseMs = 200.0f; };
struct InputChoice
{
    GateChoice instrumentGate { true, -70.0f, 200.0f }, micGate { false, -55.0f, 250.0f };   // built in, in front of everything, the same for every preset
    int instrument = 0; bool stereo = false; mr::SourceKind kind = mr::SourceKind::guitar; float instrumentDb = 0.0f; bool instrumentCut = false;
    int mic = -1; float micDb = 0.0f; bool micCut = true;
};
StandaloneApp& standaloneApp();

// Connects the engine to the host or to the app's audio device.
//
// Everything that edits the engine goes through edit(), which holds one lock:
// hosts may ask for the state from a thread of their own. The audio thread never
// takes that lock.
namespace setlist { class Player; }
namespace compare { class Booth; }
class RigProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    RigProcessor();
    ~RigProcessor() override;

    template <typename Fn>
    auto edit (Fn&& fn)
    {
        const juce::ScopedLock lock (control_);
        // Another rig: the keys that the song holds down on its instruments are released.
        struct Watch { RigProcessor& r; decltype (engine_.rigNumber()) was; ~Watch() { if (r.engine_.rigNumber() == was) return; r.levelPreset(); if (r.studio_ != nullptr) r.studio_->letGo(); } } watch { *this, engine_.rigNumber() };
        return fn (engine_);
    }

    const mr::Registry& registry() const noexcept { return shared_->registry; }
    void ahead() { shared_->ahead(); }                   // see Shared
    const mr::Meters& meters() const noexcept     { return engine_.meters(); }

    Recorder recorder;
    Tracks& studio();                             // the small studio: made when it is first asked for, so that a plug-in carries nothing of it
    Tracks* studioIfAny() const noexcept          { return studio_.get(); }
    compare::Booth& booth();                      // two rigs on one phrase: made when it is first asked for
    compare::Booth* boothIfAny() const noexcept   { return booth_.get(); }
    int rigLatency()                              { return edit ([] (mr::Engine& e) { return e.latencySamples(); }); }
    Along along { *this };                        // what plays along with the song of the studio: the drums and the loops
    std::atomic<bool> monitor { true };           // off: the rig is recorded but not heard here, for an interface that plays the instrument back by itself
    std::atomic<int> recordHalf { 0 };            // the half of the page Record that was open last

    // --- settings outside a rig ----------------------------------------------
    void setInputPreset (mr::InputPreset);
    void setInputs (const InputChoice&);
    const InputChoice& inputs() const noexcept    { return choice_; }
    void setFollowHost (bool on) noexcept         { followHost_ = on; }
    bool followsHost() const noexcept             { return followHost_; }
    std::atomic<bool> library { libraryAtStart };        // the list of effects is open beside the rig
    std::atomic<bool> helpLine { true };                 // what the thing under the pointer does stands at the foot
    std::atomic<bool> editBuiltIns { false };            // Save writes over a preset of the app as over one's own
    void useCores (bool on);                             // rows of the rig that do not depend on each other are played at the same time
    bool usesCores() const noexcept               { return engine_.cores() > 0; }
    std::atomic<bool> librarySmall { false };            // the same in a window below Library::kBeside, where it takes a third of the rig
    std::atomic<bool> showCpu { true };                  // the load of the audio thread stands at the top right
    static inline bool libraryAtStart = true;
    std::atomic<bool> withCab { true };                  // an amp from the list brings its cabinet
    std::atomic<bool> keepTempo { false };               // the lock beside the tempo: presets do not bring their own
    std::atomic<bool> sameLevel { true };                // presets are equally loud, however hard is played (Loudness.h)
    std::atomic<float> playedDb { -12.0f };              // where the peaks of the instrument usually lie
    void levelPreset();                                  // sets the level that belongs to the preset that plays now
    std::atomic<bool> loopTempo { false };               // locked by itself, from the first recording of a loop until all are empty
    std::atomic<float> zoom { 1.0f };                    // size of the whole interface, in the app
    static bool standalone() noexcept             { return juce::JUCEApplicationBase::isStandaloneApp(); }

    // --- rigs ----------------------------------------------------------------
    static juce::File presetFolder();
    // Presets of the app that the player has changed, one file each. They take the place of the ones that are built in. With the switch editBuiltIns Save writes
    // them. Meant for the time until version 1.
    static juce::File builtInFolder();
    static juce::File builtInFile (const juce::String& group, const juce::String& name);
    bool saveRig (const juce::File&, juce::String& error, const juce::String& name = {});       // name: when it is not that of the file
    bool loadRig (const juce::File&, juce::String& error);
    mr::Beside addRig (mr::RigState);      // in the free rows of the one that plays, as loud as it would be alone
    std::optional<mr::RigState> readRig (const juce::String& json, std::string& why) const;   // older ones are brought up to date
    // Everything that plays into a folder and back: the rig with its scenes, the drums with what was changed in them, the
    // loops with their sound. Written beside what is there and put in its place, so that a session is whole or the old one.
    bool keepSession (const juce::File& folder, juce::String& error);
    bool bringSession (const juce::File& folder, juce::String& error);
    void loadStarter (int index);
    static juce::StringArray starterNames();

    // The next MIDI controller that moves is bound to this: a parameter, a switch, a scene...
    // It stops waiting when the effect is removed or replaced.
    void learnMidi (const mr::Binding&);
    void learnMidi (mr::BlockId, int param);      // block 0: no more waiting
    bool learning() const noexcept                { return learning_; }
    std::array<float, mr::kNumScenes> wantedLevels (const mr::RigState&) const;      // how much louder this rig is played, scene by scene
    std::array<float, mr::kNumScenes> wantedKeys (const mr::RigState&) const;        // and its instruments besides: they do not follow the hand on the strings
    int  learned() const noexcept                 { return learned_; }          // how many controllers have been taken so far
    const mr::Binding& lastLearned() const noexcept { return learn_; }          // the last of them, until the next one is waited for

    // --- the pedals of the player ----------------------------------------------
    // A job for the stage (scene, tap, tuner, looper, drums, keys, another preset) belongs to the player: it works in every
    // preset and has a file of its own, which every window and every start reads. What moves an effect stays in the preset.
    // Where older presets hold jobs for the stage, these go on working there and come first.
    std::vector<mr::Binding> pedals() const;
    std::vector<mr::Binding> pedalsFor (mr::Binding::Target, int param) const;       // of the player and of this preset
    std::vector<mr::Binding> onlyHere() const;                                       // jobs for the stage that only this preset has
    int  adoptPedals();                                                              // makes them the player's; how many
    std::function<void()> dropPedal (const mr::Binding&);                            // wherever it is. What comes back puts it there again
    juce::String pedalTrouble()                   { return std::exchange (pedalTrouble_, {}); }      // what went wrong with their file, once
    // The lists of presets are in the window: it takes the presses for the next and the previous one. Without a window they do nothing.
    struct Window { explicit Window (RigProcessor& p) : r (p) { ++r.windows_; } ~Window() { if (--r.windows_ == 0) r.presetSteps_ = 0; } RigProcessor& r; };
    int  takePresetSteps() noexcept               { return std::exchange (presetSteps_, 0); }
    // A knob of an effect follows a macro from now on, and nothing jumps: the first one gives
    // the macro its value, another one starts where the macro stands.
    void assignMacro (int macro, mr::BlockId, int param);

    // --- keys for the instruments ------------------------------------------------
    keys::Desk keys;                              // who plays, with what, and what is made of it: Keys.h
    void playKey (const mr::NoteEvent& e)         { keys.send (e, keys::From::screen); }      // from the window; a keyboard on MIDI comes in by itself
    bool keyDown (int note) const noexcept        { return keys.down (note); }

    // --- what is going on ------------------------------------------------------
    juce::uint32 blocksPlayed() const noexcept    { return blocksPlayed_; }  // stands still when no device runs
    float socket (int channel) const noexcept     { return juce::isPositiveAndBelow (channel, 2) ? sockets_[(size_t) channel].load() : 0.0f; }     // peak at an input of the device, in front of everything
    int sockets() const noexcept                  { return deviceInputs_; }
    void chime();                                        // two plucked strings on the outputs, behind the rig and not in any recording: Chime.h
    float gateLevel (bool mic) const noexcept     { return inputs_.gateLevel (mic ? 2 : 0); }                 // dB in front of the gate
    float gateOpen (bool mic) const noexcept      { return inputs_.gateOpen (mic ? 2 : 0); }
    double hostTempo() const noexcept             { return followHost_ ? hostTempo_.load() : 0.0; }     // 0: the rig plays at its own

    // --- AudioProcessor ------------------------------------------------------
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }
    const juce::String getName() const override                 { return brand::name; }
    bool acceptsMidi() const override                           { return true; }
    bool producesMidi() const override                          { return false; }
    double getTailLengthSeconds() const override                { return 10.0; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return {}; }
    void changeProgramName (int, const juce::String&) override  {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    // Some effects work out tables when the first of their kind is made, up to half a second for the sounds of an instrument. That
    // is done ahead, in the background, as soon as there is a window: then no change of preset has to wait for it.
    struct Shared : private juce::Thread
    {
        Shared() : juce::Thread ("Tables") { mr::registerAll (registry); }
        // It is waited for, however long the work in hand takes: a thread that is killed in the middle of it takes the app down with it, at the very end.
        ~Shared() override { stopThread (-1); }
        void ahead() { if (! begun_.exchange (true)) startThread (juce::Thread::Priority::low); }
        void run() override;
        mr::Registry registry;
    private:
        std::atomic<bool> begun_ { false };
    };

    void timerCallback() override;
    void listenToPlaying();                              // keeps playedDb
    float playedTop_ = 0.0f; int playedTicks_ = 0, playedTimes_ = 0;
    void readMacros();
    mr::RigState starter (int index) const;

    juce::SharedResourcePointer<Shared> shared_;
    juce::CriticalSection control_;
    mr::Engine engine_;
    mr::InputStage inputs_;
    InputChoice choice_;
    void applyInputs();
    std::atomic<bool> followHost_ { true };
    std::atomic<int> deviceInputs_ { 2 };
    int maxBlock_ = 512, wiredFor_ = -1;
    std::vector<float> spare_; std::array<std::vector<float>, 6> taps_; std::unique_ptr<Tracks> studio_; std::atomic<Tracks*> heard_ { nullptr };

    std::array<juce::AudioParameterFloat*, 6> macros_ {};
    std::array<float, 6> macroSeen_ {};

    keys::Beat beatFor (const mr::AudioIO&) const noexcept;       // the one beat that arpeggio and steps go by
    std::unique_ptr<juce::MidiDeviceListConnection> keyboards_;   // one that is pulled out lets go of its keys

    // Controller messages on their way from the audio thread to the timer.
    juce::AbstractFifo midiFifo_ { 512 };
    std::array<std::array<juce::uint8, 3>, 512> midi_ {};
    mr::Binding learn_;
    bool learning_ = false; std::atomic<int> learned_ { 0 };
    std::string learnEffect_;
    void lookAfter();                             // these two with the lock. The second one takes what has come in since the last time
    void hearMidi();
    void stepPresets();                           // without it: a song or a preset may be read from the disk
    bool changePedals (const std::function<void (std::vector<mr::Binding>&)>&);     // false: they are not on the disk
    void readPedals();
    std::vector<mr::Binding> fresh_; juce::String pedalTrouble_; int pedalsSeen_ = 0, windows_ = 0, pressedSteps_ = 0, presetSteps_ = 0, hearing_ = -1;      // fresh_: learned and not on the disk yet; hearing_: the controller that is worked on
    std::string effectIn (mr::BlockId) const;     // its id, empty: there is no such block

    std::atomic<juce::uint32> blocksPlayed_ { 0 }, playerInputs_ { ~0u };
    std::atomic<double> hostTempo_ { 0.0 };
    std::atomic<bool> followsDaw_ { false };              // the DAW sets the tempo, not a song of ours

    std::unique_ptr<compare::Booth> booth_; std::atomic<compare::Booth*> boothHeard_ { nullptr }; std::array<std::atomic<float>, 2> sockets_ {};
    Chime chime_;
    std::shared_ptr<setlist::Player> songs_; std::atomic<setlist::Player*> songsHeard_ { nullptr };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigProcessor)
};
