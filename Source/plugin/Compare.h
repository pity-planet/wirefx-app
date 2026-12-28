#pragma once
// Two rigs on one phrase. The player plays once, the phrase goes round, and two rigs are heard on it in turn: A is
// what is set now, B a preset or the same rig with another effect in it. Both are rendered beside the rig, each on
// an engine of its own, over the same samples from the same start, and only then heard. The rig that plays is never
// touched: no loading, no step of undo. Only when B is applied does it become the rig. (06_PRODUCT 2)
//
// Loudness is matched for listening only, by turning B, and the amount is shown.
#include "../engine/Engine.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

namespace compare
{
constexpr int kInputs = 3;                                 // instrument left and right, microphone: as they enter the rig
constexpr double kLongest = 20.0, kShortest = 1.0;         // seconds of a phrase

struct Phrase
{
    double rate = 48000.0;
    std::array<std::vector<float>, kInputs> in;
    std::vector<mr::NoteEvent> notes;                      // keys, their offsets counted from the start of the phrase
    int length() const noexcept { return (int) in[0].size(); }
};
// The keys of a phrase that goes round, for n samples from `at`. Where it begins again every key is let go.
int notesOf (const Phrase&, int at, int n, mr::NoteEvent* to, int most) noexcept;

struct Sound
{
    std::array<std::vector<float>, 2> side;                // as long as the phrase; its end runs into its start
    float loudness = -99.0f, peak = 0.0f;                  // LUFS, and the highest sample
    int length() const noexcept { return (int) side[0].size(); }
};
// Integrated loudness after ITU-R BS.1770-4 of a sound that goes round.
float loudness (const std::array<std::vector<float>, 2>&, double rate);

// The phrase through a rig, off line: the master level and the limiter are left out, for they belong to the listening.
// What rings on from the end of the phrase is in its beginning, as it is when it goes round. Empty when goOn said no.
Sound render (const mr::Registry&, const mr::RigState&, mr::GlobalSettings, const Phrase&, const std::function<bool (float)>& goOn = {});
// What a rig needs and this computer does not have: an effect or a file. Empty: nothing is missing.
juce::String missing (const mr::Registry&, const mr::RigState&);

// How far B is turned so that it is as loud as A.
struct Match
{
    enum class Is { equal, aSilent, bSilent, noRoom } is = Is::equal;
    float db = 0.0f;                                       // what B is turned by
    float off = 0.0f;                                      // noRoom: by so much B stays quieter than A
};
Match match (const Sound& a, const Sound& b, float masterDb);

enum class Side { a, b };
enum class Ear { a, b, live, rig };                        // live: the instrument through the rig, as without all this; rig: the phrase through it, and whoever plays comes first
enum class Stage { off, waiting, taking, taken, looping }; // for the first note, while it is played, on its way, going round
enum class Trouble { none, missing, memory, silent };

class Booth : private juce::Thread
{
public:
    explicit Booth (const mr::Registry&);
    ~Booth() override;

    // --- audio thread: no locks, no allocation -------------------------------------------------
    // before() stands between the input and the rig: it takes the phrase, and as long as A is not rendered the
    // phrase goes through the rig itself. after() puts the loop in place of what the rig plays.
    void before (const float* const*& inputs, const mr::NoteEvent*& notes, int& numNotes, int n) noexcept;
    void after (float* const* out, int n) noexcept;

    // --- while no sound runs -------------------------------------------------------------------
    void prepare (double rate) noexcept;                   // another rate ends the comparison

    // --- message thread ------------------------------------------------------------------------
    bool listen (double rate);                             // waits for the first note. false: no memory
    void loopNow() noexcept;                               // the phrase ends here and goes round
    bool give (Phrase);                                    // one that comes from a file
    void set (Side, const mr::RigState&, const mr::GlobalSettings&);     // renders it; what was heard of that side stays until then
    void drop();                                           // there is no B
    void hear (Ear) noexcept;
    void setMaster (float db) noexcept;
    void stop();                                           // back to the instrument; phrase and sounds are let go
    void tick();                                           // about thirty times a second

    Stage stage() const noexcept                           { return stage_.load(); }
    bool running() const noexcept                          { return stage() != Stage::off; }
    bool broken() const noexcept                           { return broken_.load(); }      // the sample rate has changed
    bool tooShort() noexcept                               { return std::exchange (tooShort_, false); }
    Ear  chosen() const noexcept                           { return ear_.load(); }
    Ear  heard() const noexcept;                           // what sounds in truth: A as long as B is not ready
    bool ready (Side s) const noexcept                     { return ready_[(size_t) s] && ! loading (s); }
    bool loading (Side s) const noexcept                   { return want_[(size_t) s] != have_[(size_t) s]; }
    bool has (Side s) const noexcept                       { return ready_[(size_t) s]; }
    float progress (Side s) const noexcept                 { return progress_[(size_t) s].load(); }
    Trouble trouble (Side s) const noexcept                { return trouble_[(size_t) s]; }
    juce::String why (Side s) const                        { return why_[(size_t) s]; }
    const Match& matched() const noexcept                  { return match_; }
    std::shared_ptr<const Phrase> phrase() const           { return phraseNow_; }
    std::shared_ptr<const Sound> sound (Side s) const      { return sounds_[(size_t) s]; }
    double length() const noexcept                         { return phraseNow_ != nullptr ? phraseNow_->length() / phraseNow_->rate : 0.0; }
    double position() const noexcept;                      // seconds: of what is being taken, or in the loop
    bool   own() const noexcept                            { return own_.load(); }         // Ear::rig: the player plays, and the phrase waits
    float  level() const noexcept                          { return level_.load(); }       // peak of the loop, 0 while the instrument is heard

private:
    // Something made on the message thread and played on the audio thread: it goes over through `next`, the one before
    // comes back through `trash`, and nobody waits.
    template <typename T> struct Handed
    {
        std::atomic<T*> next { nullptr }, trash { nullptr }; T* now = nullptr;
        ~Handed() { delete next.load(); delete trash.load(); delete now; }
        bool waiting() const noexcept { return next.load() != nullptr && trash.load() == nullptr; }
        void swap() noexcept          { trash.store (now); now = next.exchange (nullptr); }
        void put (std::unique_ptr<T> t) { collect(); delete next.exchange (t.release()); }
        void collect()                { delete trash.exchange (nullptr); }
    };
    using Played = std::shared_ptr<const Sound>;
    using Score = std::shared_ptr<const Phrase>;
    struct Job { juce::uint32 number = 0; mr::RigState rig; mr::GlobalSettings globals; Score phrase; };
    struct Done { juce::uint32 number = 0; Played sound; Trouble trouble = Trouble::none; juce::String why; };

    void run() override;
    void capture (const float* const*, const mr::NoteEvent*, int, int) noexcept;
    void begin (Phrase);
    void leave() noexcept;                                 // stage off, and no block of sound is inside any more
    void rematch(); void forget (size_t side);

    const mr::Registry& registry_;
    std::atomic<Stage> stage_ { Stage::off };
    std::atomic<bool> broken_ { false }, inside_ { false }, finish_ { false }, own_ { false };
    std::atomic<Ear> ear_ { Ear::a };
    std::atomic<double> rate_ { 0.0 };
    std::atomic<float> master_ { 1.0f }, turn_ { 1.0f }, level_ { 0.0f };
    std::atomic<int> shown_ { 0 }, taken_ { 0 }, numNotes_ { 0 };

    // The phrase while it is taken. The audio thread writes while waiting or taking, the message thread reads once it is taken.
    std::array<std::vector<float>, kInputs> room_, ahead_; // ahead_: the moment before the first note
    std::vector<mr::NoteEvent> keys_;
    int filled_ = 0, aheadAt_ = 0, lastLoud_ = 0, held_ = 0, waited_ = 0; float loudest_ = 0.0f, ringing_ = 0.0f;      // ringing_: what still sounds from before

    // Playing.
    Handed<Score> phrase_; std::array<Handed<Played>, 2> sound_;
    std::array<std::vector<float>, kInputs> fed_; std::array<const float*, mr::kNumInputs> to_ {}; std::array<mr::NoteEvent, 512> sent_ {};
    int loudFor_ = 0, softFor_ = 0;                        // samples: how long the player has played, and since when no more
    int pos_ = 0; float feed_ = 0.0f, live_ = 1.0f, heardA_ = 0.0f, heardB_ = 0.0f, gain_ = 1.0f, turned_ = 1.0f, hold_ = 1.0f; bool fedBefore_ = false;

    // Rendering.
    std::mutex mutex_; std::array<std::optional<Job>, 2> jobs_; std::array<std::optional<Done>, 2> done_;
    std::array<std::atomic<juce::uint32>, 2> latest_ {}; std::array<std::atomic<float>, 2> progress_ {};

    // The message thread's side.
    juce::uint32 number_ = 0; std::array<juce::uint32, 2> want_ {}, have_ {};
    std::array<bool, 2> ready_ {}; std::array<Trouble, 2> trouble_ {}; std::array<juce::String, 2> why_; std::array<Played, 2> sounds_;
    Score phraseNow_; Match match_; float masterDb_ = 0.0f; bool tooShort_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Booth)
};
} // namespace compare
