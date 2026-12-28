#pragma once
// What lies on the time line of the studio, and the head of each track at its left. Clips are moved, trimmed and faded
// with the mouse; several of them go together. Where one would lie over another one that is shown before it is let go,
// and so is the nearest place where it fits.
#include "../PluginEditor.h"
#include "../SongEdit.h"

class TracksBoard : public juce::Component, public juce::TooltipClient
{
public:
    using Frame = song::Frame;
    static constexpr int kHead = 236, kRuler = 30;
    explicit TracksBoard (RigEditor&);

    std::function<void (const juce::String& text, const juce::String& action, std::function<void()> go)> say;
    std::function<void()> changed;
    std::function<void (int track)> openRoll, openSound, freeze, again;       // again: the chosen clip goes through the rig as it is now
    std::function<void (int file)> find;                                      // one that is not in the folder of the song

    int here = 0; bool arms = true, snap = true;                              // here: the track that is worked on; arms: Record goes there
    std::array<float, song::kTracks> levels {}; float mix = 0.0f, mixTop = 0.0f;      // mixTop: the highest since it was cleared
    std::vector<song::Where> chosen;

    Tracks& t() const { return o_.rig.studio(); }
    double rate() const { return t().isOpen() ? t().state().rate : juce::jmax (8000.0, o_.rig.getSampleRate()); }
    double beat() const { return rate() * 60.0 / (t().isOpen() ? t().state().bpm : 120.0); }
    double bar() const { return beat() * t().state().beats; }
    float xOf (Frame f) const { return (float) kHead + (float) ((double) (f - left_) / each_); }
    Frame frameAt (float x) const { return juce::jmax ((Frame) 0, left_ + (Frame) ((double) (x - (float) kHead) * each_)); }
    double grid() const { return beat() * (each_ > beat() / 14.0 ? (double) t().state().beats : 1.0); }      // what things snap to: beats, or bars when they are too narrow
    Frame near (Frame f, bool free) const { if (! snap || free) return f; const double b = grid(); return (Frame) std::llround (std::round ((double) f / b) * b); }
    float rowHeight() const { return juce::jlimit (40.0f, 84.0f, ((float) getHeight() - (float) kRuler) / (float) song::kTracks); }
    juce::Rectangle<float> row (int i) const { return { 0.0f, (float) kRuler + rowHeight() * (float) i, (float) getWidth(), rowHeight() }; }
    int rowAt (float y) const { const int i = (int) std::floor ((y - (float) kRuler) / rowHeight()); return y >= (float) kRuler && juce::isPositiveAndBelow (i, song::kTracks) ? i : -1; }

    void zoom (double by, float x);
    void showAll();
    void follow();
    void removeChosen(); void splitHere(); void doubleIt(); void chooseAll();
    void nudge (int way, const juce::ModifierKeys&);                          // the arrow keys: chosen clips, or the line when none is chosen
    void nudgeTrack (int way);
    void nextTake();                                                          // of the place where the line or the chosen clip is
    void releaseSolo(); bool solos() const;
    const song::Clip* clipOf (const song::Where&) const;
    const song::Clip* one() const { return chosen.size() == 1 ? clipOf (chosen[0]) : nullptr; }
    void setDrop (int row, Frame at, Frame length) { if (row != drop_ || at != dropAt_ || length != dropLong_) { drop_ = row; dropAt_ = at; dropLong_ = length; repaint(); } }
    void done() { if (changed) changed(); repaint(); }

    juce::String getTooltip() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { hover_ = {}; repaint(); }
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // For tests: where things are on the page.
    enum Zone { none, arm, mute, solo, keys, gain, pan, name, lane, ruler, body, edgeL, edgeR, fadeL, fadeR, takes, mixGain, mixPeak, release };
    juce::Rectangle<float> clipArea (const song::Where&) const;
    juce::Point<float> handle (const song::Where&, bool start) const;         // of a fade
    juce::Rectangle<float> badge (int track, int choice) const;               // empty: no room for it

private:
    struct Drag { Zone zone = none; int track = -1, clip = -1, choice = -1; Frame start = 0; song::Clip was; juce::Point<float> from; bool moved = false, began = false, copy = false; Frame by = 0; int tracks = 0; std::optional<Frame> goal; juce::Rectangle<float> net; };
    struct Head { juce::Rectangle<float> name, arm, mute, solo, keys, gain, pan; };      // keys: the track holds notes
    Head headOf (int) const; Drag zoneAt (juce::Point<float>) const; juce::Rectangle<float> mixArea() const, mixText() const, soloArea() const;
    bool isChosen (int track, int clip) const { return std::find (chosen.begin(), chosen.end(), song::Where { track, clip }) != chosen.end(); }
    void choose (int track, Frame at);
    void pickTake (int track, int choice); void takeMenu (juce::PopupMenu&, int track, int choice) const; void playTake (int track, int choice, int version);
    void menu(); void trackMenu (int); void noteMenu (int track, int item, const juce::String& id); void rename (int); void setFade (bool in, double seconds);
    void paintRuler (juce::Graphics&, float bottom); void paintClip (juce::Graphics&, int track, int clip, bool ghostly); void paintGhosts (juce::Graphics&); void paintNotes (juce::Graphics&, const song::Track&, int); void paintTake (juce::Graphics&, juce::Rectangle<float>); void paintHead (juce::Graphics&, int); void paintMix (juce::Graphics&);

    RigEditor& o_; double each_ = 480.0; Frame left_ = 0, dropAt_ = 0, dropLong_ = 0; int drop_ = -1; Drag drag_, hover_; float last_ = 0.0f;
};
