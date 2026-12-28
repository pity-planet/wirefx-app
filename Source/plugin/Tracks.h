#pragma once
// A small studio on one time line: up to eight tracks of audio files, played together, and one of them
// recorded at a time. What is recorded is the rig alone, or the plain input: never the backing, the drums,
// the loops or the click. Files are read from the disk as they are needed, so that long ones cost no more
// memory than short ones, and none is ever written again: cutting and moving only changes where they stand.
#include <juce_audio_utils/juce_audio_utils.h>

#include "NoteTracks.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

struct TakeWriter;

namespace song
{
constexpr int kTracks = 8;
using Frame = juce::int64;                                                    // all places are counted in samples of the song
struct Clip { int file = -1; Frame from = 0, at = 0, length = 0; float gainDb = 0.0f; int fadeIn = 0, fadeOut = 0; bool operator== (const Clip&) const = default; Frame end() const { return at + length; } };
// Several takes of one place. The chosen one lies on the track among the clips, the others rest here. (SongEdit.h)
struct Version { juce::String name; std::vector<Clip> clips; bool operator== (const Version&) const = default; };
struct Choice { Frame from = 0, to = 0; int chosen = 0; std::vector<Version> versions; bool operator== (const Choice&) const = default; };
struct Track { juce::String name; float gainDb = 0.0f, pan = 0.0f; bool mute = false, solo = false, through = false; std::vector<Clip> clips; NotePart notes;      // through: it is not heard as it is but goes into the rig, in place of the instrument
    int input = 0; std::vector<Choice> choices;                               // input: what this track records, in the order of Tracks::From
    bool operator== (const Track&) const = default; };
struct Audio { juce::String name, title; Frame length = 0; int channels = 2; bool dry = false; juce::String from; bool operator== (const Audio&) const = default; };      // name: in the folder Audio of the song. dry: the plain input, no rig on it. from: "drums", "loop 1".. when it came from there
struct State
{
    double rate = 48000.0, bpm = 120.0; int beats = 4; std::vector<Audio> files; std::array<Track, kTracks> tracks;
    float masterDb = 0.0f; bool withDrums = false, withLoops = false;         // the drum machine and the loops start and stop with the song
    Frame length() const { Frame n = 0; for (const auto& t : tracks) for (const auto& c : t.clips) n = juce::jmax (n, c.end()); for (const auto& t : tracks) if (t.notes.is) n = juce::jmax (n, t.notes.frozen ? t.notes.renderAt + t.notes.renderLength : t.notes.end()); return n; }
    bool operator== (const State&) const = default;
};
juce::String toJson (const State&);
std::optional<State> fromJson (const juce::String&, juce::String& error);
// Puts a clip on a track. What lies below it is cut away around it, which Undo brings back: nothing on one track sounds at once.
void place (Track&, Clip);
bool split (Track&, int clip, Frame at);                                      // false: not inside of it
}

class Tracks
{
public:
    enum class From { rig, input, drums, loops, mic };                        // what is recorded, each by itself; input: the plain instrument, mic: the plain microphone. Only add at the end
    using Sides = const float* const*;
    Tracks();
    ~Tracks();

    // --- audio thread: no locks, no allocation, no files -------------------------------------
    // begin() before the rig, end() behind it, with the same number of samples, at most kMost. In between send() is what
    // goes into the rig in place of the instrument, two sides, or nullptr. sources: in the order of From, each may be nullptr.
    static constexpr int kMost = 8192;
    // The samples that were done. whole: all of them; else it stops where time jumps, so that whatever follows the clock is never beside it.
    int begin (int n, bool whole = true) noexcept; Sides send() const noexcept; const float* sendMic() const noexcept;      // a plain take of the microphone goes where the microphone goes
    // The one clock: the place of the song at the first sample of what begin() has just done, for the drums, the loops and the effects. False: it stands still.
    bool clock (mr::Transport&) const noexcept;
    // Between begin() and the rig: the keys that are played go in, what the rig is to play comes out. Tracks with an instrument of their own are rendered here.
    void notes (const mr::NoteEvent* live, int count, const mr::NoteEvent*& out, int& outCount, const mr::NoteEvent* taken = nullptr, int takenCount = 0) noexcept;      // taken: what a take is to have instead of live
    void end (float* const* out, int outs, const Sides* sources, int n) noexcept;

    // --- message thread ----------------------------------------------------------------------
    // All places are in the samples of the song. A device with another rate plays it at its own pitch: the loader changes
    // the rate of what it reads, and a take is written at the rate of the song.
    void prepare (double sampleRate);
    double rate() const noexcept;                                             // of the device
    bool converts() const noexcept;                                           // the device has another rate than the song
    bool create (const juce::File& folder, juce::String& error);              // an empty song in a new folder
    bool open (const juce::File& folder, juce::String& error);
    bool save (juce::String& error);                                          // a second file first, the one before goes to Backups
    bool isOpen() const noexcept; juce::File folder() const; bool changed() const noexcept;
    const song::State& state() const noexcept;
    void edit (const std::function<void (song::State&)>&, bool join = false); // one step of undo; join: goes on with the one before, for a fader that is moved
    bool canUndo() const noexcept; bool canRedo() const noexcept; void undo(); void redo();

    // Copies the file into the song, at its sample rate; a slow one belongs into another thread. Then place() puts it on a track.
    static bool bring (const juce::File& from, const juce::File& songFolder, double rate, song::Audio& made, juce::String& error, const std::function<bool()>& stop = {});
    void place (const song::Audio&, int track, song::Frame at);               // where nothing is in the way: there or as near as it fits. Never over another clip
    // Files that are not in the folder of the song keep their place and their length. One that is put back is found by itself.
    bool lost (int file) const; std::vector<int> lostFiles() const; void reconnect (int file, const song::Audio& made);

    // silence: seconds in front of it, for what is to start with it on the bar
    void play (bool on, double silence = 0.0); bool playing() const noexcept; song::Frame position() const noexcept; void seek (song::Frame); bool buffered() const;
    void setCycle (song::Frame from, song::Frame to); std::pair<song::Frame, song::Frame> cycle() const noexcept;      // 0, 0: off
    void setClick (bool on); bool click() const noexcept; void setCountIn (int beats); int countIn() const noexcept; double lead() const noexcept;      // lead: the beats that are still to be counted before the song runs
    // Starts to play as well. start, until: only that part is taken, what is in front of it is heard first, and it stops by itself. latency: how much later than the backing the take comes in, in samples of the device.
    // What lay there stays as another take. A part that ends early changes nothing that is heard: what there is of it waits beside the old one.
    bool record (int track, From, song::Frame latency, juce::String& error, song::Frame until = 0, song::Frame start = 0, double silence = 0.0); bool recording() const noexcept; int recordingOn() const noexcept; double recorded() const noexcept;
    struct Taken { int track = -1, choice = -1; bool used = true, early = false, dry = false; }; Taken takeTaken();      // the last take, once; choice: when there are others of that place
    // Notes of what is played, onto a track for notes; the same rules as record(). A new take is a layer of its own.
    bool recordNotes (int track, song::Frame latency, juce::String& error, song::Frame until = 0, song::Frame start = 0, double silence = 0.0);
    static std::function<std::unique_ptr<mr::Effect> (const juce::String& id)> makeInstrument;      // set once by the app; nullptr for one that is not there
    bool missing (int track) const;                                           // its instrument is not there: the render is heard, if there is one
    void listen (int track) noexcept;                                         // the keys go to this track's own instrument; -1: to the rig
    void letGo() noexcept;                                                    // before the rig is changed: every key of the song is released
    using Play = std::function<void (const mr::NoteEvent*, int, float*, float*, int)>;      // plays n samples from silence
    bool freeze (int track, juce::String& error, const Play& rig = {}, int late = 0); void unfreeze (int track);      // rig: for a track without an instrument of its own, late: the latency of what it plays through
    // The same in two steps, so that nobody waits for a long track: render() on any thread, frozen() when it is done. False: the notes are no longer those.
    struct Render { song::Audio audio; song::Frame at = 0; };
    static bool render (const song::NotePart&, double rate, double bpm, const juce::File& audioFolder, const juce::String& name, const Play& rig, int late, Render&, juce::String& error, const std::function<bool (float)>& goOn = {});
    bool frozen (int track, const song::NotePart& of, const Render&);
    void retune (int track);                                                  // the settings of its own instrument were changed: they are heard at once, nothing starts anew
    bool stop();                                                              // also finishes a take; false: the disk did not take all of it
    void tick();                                                              // about ten times a second: finishes a take that ended by itself, frees what is no longer used

    float level (int track) noexcept;                                         // highest since it was last asked for
    float master() noexcept;                                                  // the same of the whole mix, behind its fader
    juce::StringArray takeRecovered();                                        // names of takes that a crash had left behind and open() has put back, once
    int missed() const noexcept;                                              // pieces that came too late from the disk
    std::vector<float> peaks (int file, song::Frame from, song::Frame length, int points) const;      // 0..1, empty while the file is still being looked through
    // The whole song or a part of it into one file. Never the click, the count-in, the rig that is played just now.
    bool mixdown (const juce::File& to, song::Frame from, song::Frame length, juce::String& error, const std::function<bool (float)>& goOn = {}) const;
    // The same in steps: what goes in is taken down once, looked through for its highest peak, and written. Any thread, one at a time.
    struct Mix; struct Extra { int track = 0; juce::File file; song::Frame at = 0, length = 0; };      // Extra: a track that was rendered for this, in place of what is on it
    std::shared_ptr<Mix> mix (song::Frame from, song::Frame length, juce::String& error, unsigned tracks = 0xff, bool asHeard = true, const std::vector<Extra>& = {}) const;      // asHeard: mute and solo count
    static std::optional<float> peak (const Mix&, const std::function<bool (float)>& goOn = {});      // 1: full scale, nothing: stopped
    static bool write (const Mix&, const juce::File& to, float gainDb, juce::String& error, const std::function<bool (float)>& goOn = {});
    static bool read (const Mix&, int track, song::Frame at, int n, float* l, float* r);      // one track by itself, for sending it through the rig
private:
    struct Impl; std::unique_ptr<Impl> impl_;
};
