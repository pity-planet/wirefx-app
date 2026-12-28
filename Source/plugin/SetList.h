#pragma once
// The songs of an evening in their order. A song names a preset or a saved session, its tempo, the
// scene it begins with and what the player wants to remember. The next song is read and checked
// while this one plays, so that the change is only the engine's own: the old rig rings out.
#include "PluginProcessor.h"

class Panel;
class RigEditor;

namespace setlist
{
struct Song
{
    juce::String title, notes, source;            // source: a preset file, or the folder of a session
    double bpm = 0.0;                             // 0: as it was saved
    int scene = -1;                               // -1: as it was saved
    bool operator== (const Song&) const = default;
};
struct List { juce::String name { "Set list" }; std::vector<Song> songs; int at = -1; bool operator== (const List&) const = default; };   // at: the song that plays, -1: none yet

// Written beside the file, read back, then put in its place; the one before stays as "(last good)".
bool write (const juce::File&, const List&, juce::String& error);
enum class Came { whole, fromBackup, nothing, lost };          // lost: both files are damaged. They are kept.
Came read (const juce::File&, List&);
juce::File fileFor();                             // in the app's folder under Documents, or where a test wants it
inline juce::File testFolder;

// The rig as the song begins: the scene is laid into it, so that no knob travels after the change.
void begin (mr::RigState&, const Song&);

class Player
{
public:
    explicit Player (RigProcessor&);

    const List& list() const noexcept             { return list_; }
    const Song* now() const                       { return song (list_.at); }
    const Song* song (int i) const                { return juce::isPositiveAndBelow (i, (int) list_.songs.size()) ? &list_.songs[(size_t) i] : nullptr; }
    juce::uint32 revision() const noexcept        { return revision_; }

    // Every change is saved at once and can be undone.
    bool change (const std::function<void (List&)>&);
    void undo();
    bool canUndo() const noexcept                 { return ! before_.empty(); }

    bool go (int index);                          // false: the old rig plays on, and said() has the reason
    bool next()                                   { return step (1); }
    bool previous()                               { return step (-1); }
    void prepare();                               // reads the song that comes next. go() does it by itself
    bool ready() const                            { return prepared_.index >= 0 && prepared_.index == list_.at + 1 && prepared_.rig.has_value(); }
    juce::String trouble() const                  { return prepared_.index == list_.at + 1 ? prepared_.why : juce::String(); }    // with the song that comes next

    // From the audio thread: a program change takes the song of that number, and a controller that was
    // learned goes on or back. Only a number is left here; tick() does the work.
    void midi (const juce::uint8* data, int bytes) noexcept;
    void tick();
    enum class Pedal { next, previous };
    void learn (Pedal p)                          { learning_ = (int) p; heard_ = -1; }
    bool learning() const noexcept                { return learning_ >= 0; }
    void stopLearning()                           { learning_ = -1; }
    int  pedal (Pedal p) const noexcept           { return pedals_[(size_t) p]; }    // controller number, -1: none
    bool takes (int cc) const noexcept            { return ! list_.songs.empty() && (cc == pedals_[0].load() || cc == pedals_[1].load()); }     // it goes on or back here, so nobody else need do it
    void press (int by) noexcept                  { steps_.fetch_add (by); }         // as such a pedal does, from elsewhere: tick() goes there
    void setPedal (Pedal, int cc);

    juce::String said();                          // the last message, once
    Came came() const noexcept                    { return came_; }

private:
    struct Prepared { int index = -1; Song song; juce::Time stamp; std::optional<mr::RigState> rig; bool session = false; juce::String why; };
    Prepared read (int index) const;
    bool step (int by);
    void save();

    RigProcessor& rig_;
    List list_; std::vector<List> before_; Prepared prepared_;
    Came came_ = Came::nothing; juce::String said_; juce::uint32 revision_ = 1;
    std::array<std::atomic<int>, 2> pedals_ { -1, -1 }; std::array<bool, 128> pressed_ {};
    std::atomic<int> program_ { -1 }, steps_ { 0 }, heard_ { -1 }, learning_ { -1 };
};

// One for each processor, for as long as somebody holds it: the page does, and the processor for MIDI without a window.
std::shared_ptr<Player> playerFor (RigProcessor&);
bool key (RigProcessor&, const juce::KeyPress&);  // Page Down and Page Up, which is also what page-turning pedals send
}

std::unique_ptr<Panel> makeSetListPanel (RigEditor&, std::function<void()> close);   // a sheet over the stage page
