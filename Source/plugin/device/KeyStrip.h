#pragma once
// Keys on the screen and on the computer's keyboard. The same strip stands on the card of an instrument and, over the
// whole width, in the dock at the lower edge of the window (panels/KeysPanel.cpp).
//
// Struck low on a key it is loud, high up it is soft. A is the first key, W the one above it, and so on to P; Z and X
// move them by an octave, C and V make them softer and louder, Shift is the pedal.
#include <juce_audio_utils/juce_audio_utils.h>

#include "../Keys.h"

namespace device
{
// The sixteen letters for notes and the four for octave and strength, as places on the keyboard or as what is printed
// on them. Asked of the keyboard itself and not of the text it types: with a Korean input method A types no a.
struct Letters
{
    enum { notes = 16, lower = 16, higher, softer, louder, all };
    static bool down (int index, bool byPlace);
    static juce::String name (int index, bool byPlace);           // what is printed there
    static int  find (const juce::KeyPress&, bool byPlace);       // -1: none of ours
    static bool pedal();                                          // Shift
    static bool command();                                        // Ctrl or Alt: a short cut and no key
    static void plain (juce::Component&);                         // keys instead of an input method, in its window, until a text field asks for one
    static inline std::function<bool (int)> testing;              // instead of the keyboard; index all: Shift
};

// Turns them into notes. Each one ends the note that it has struck, whatever was moved meanwhile.
class LetterPlayer
{
public:
    explicit LetterPlayer (keys::Desk& d) : desk_ (d) { typed_.fill (kUp); }
    ~LetterPlayer() { letGo(); }
    bool poll (bool active);                                      // true: something has changed
    void letGo();
    bool sustains() const noexcept { return pedal_; }
private:
    static constexpr int kUp = -1, kWaits = -2;                   // kWaits: it was down before the strip was there
    keys::Desk& desk_; std::array<int, Letters::all> typed_ {}; bool active_ = false, pedal_ = false;
};

class KeyStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Host { keys::Desk* desk = nullptr; std::function<void (int, float)> play; std::function<bool (int)> down; std::function<float()> glow; juce::Colour tone; std::function<void()> struck; };      // without a desk only play and down; struck: a key was pressed here
    KeyStrip (Host, bool dock);
    ~KeyStrip() override;
    bool active() const;                                          // the letters play
    bool poll();                                                  // the letters, again
    void tick();                                                  // the same, and drawn again when a key went down or up
    bool takes (const juce::KeyPress&);                           // one of the letters, while they play
    void ready();                                                 // the input method of a text field is put away
    std::function<bool()> lettersOn;                              // for the dock

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void focusGained (FocusChangeType) override; void focusLost (FocusChangeType) override;
    bool keyPressed (const juce::KeyPress& k) override { return takes (k); }
    bool keyStateChanged (bool) override { return poll(); }
private:
    static bool isBlack (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
    int whites() const; int last() const; juce::Rectangle<float> area (int note) const; int at (juce::Point<float>) const;
    void strike (juce::Point<float>); void send (int note, float hard); void shift (int by); void follow(); int base() const;
    struct Part { juce::Rectangle<float> r; juce::String text; int what; }; enum { octaveDown, octaveUp, soft, loud, quiet }; void parts(); int partAt (juce::Point<float>) const; void press (int what);
    Host host_; bool dock_; std::unique_ptr<LetterPlayer> letters_; juce::Rectangle<float> keys_, foot_; std::vector<Part> parts_; juce::String line_; int first_ = 48, mouse_ = -1, over_ = -1, seen_ = -1; std::array<std::uint64_t, 3> drawn_ {};
};
} // namespace device
