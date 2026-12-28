#pragma once
// Parts of the panels of machines with a screen, and what only one of them has: a screen's picture, the buttons that choose its page, the data
// wheel, a joystick, a list to press, the contacts of the LYRA-8, the five voltages of the Buchla.
#include "Front.h"

#include "../../dsp/effects/synth/WestPatch.h"

namespace device
{
// A drawing in its place. beat: a number made of the readouts; when it is another one, the picture is drawn again.
class Picture final : public Spot
{
public:
    using Draw = std::function<void (Front&, juce::Graphics&, juce::Rectangle<float>)>; using Beat = std::function<float (Front&)>;
    Picture (Front& f, Draw d, Beat b = {}) : Spot (f), draw_ (std::move (d)), beat_ (std::move (b)) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override { if (draw_) draw_ (f, g, getLocalBounds().toFloat()); } bool moves (float) override { if (! beat_ || theme::still) return false; const float n = beat_ (f); return std::abs (std::exchange (seen_, n) - n) > 1.0e-4f; } void read() override { repaint(); } bool solid() const override { return true; }
private:
    Draw draw_; Beat beat_; float seen_ = 0.0f;
};

// Buttons side by side or one below the other; the one whose page is open is bright.
class PageKeys final : public Spot
{
public:
    PageKeys (Front&, juce::StringArray names, int columns, juce::uint32 tint = 0);
    void words (std::vector<Print>&) override; void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over_ = -1; repaint(); } void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }
    juce::Rectangle<float> key (int) const;                       // on the sheet
private:
    void open (int); juce::StringArray names_; int columns_, over_ = -1; juce::uint32 tint_;
};

// The one wheel or slider for everything on a machine with a screen: it turns what was touched last.
class DataWheel final : public Spot
{
public:
    DataWheel (Front&, const char* first, bool slider, const char* name);
    void words (std::vector<Print>&) override; void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; bool keyPressed (const juce::KeyPress&) override; void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); } bool moves (float) override;
    Piece* piece() const;                                         // what it turns just now
private:
    void turn (float part); void step (int by); Print label() const; const char *first_, *name_; bool slider_, down_ = false, moved_ = false; juce::Point<float> last_; float seen_ = -1.0f; Piece* was_ = nullptr;
};

// Two values in one hand. The stick goes with the hand; where the sound is just now is a ring when there is a readout for it. Up is 1 when the upper end is the larger value.
class Stick final : public Spot
{
public:
    struct Ends { const char *left, *up, *right, *down; };
    Stick (Front&, const char* x, const char* y, float up, Ends, const char* readX = nullptr, const char* readY = nullptr);
    std::vector<const char*> covers() const override { return { x_, y_ }; }
    void words (std::vector<Print>&) override; bool moves (float) override; void read() override { repaint(); } void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { down_ = false; repaint(); } void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }
private:
    juce::Rectangle<float> field() const; std::vector<Print> printed() const; void by (float x, float y); const char *x_, *y_, *readX_, *readY_; float up_; Ends ends_; bool down_ = false, moved_ = false; juce::Point<float> last_, live_;
};

// The choices of one parameter as a list on the screen, or as buttons. One press takes one.
class Names final : public Spot
{
public:
    Names (Front&, const char* param, int columns, bool screen, juce::uint32 tint = 0);
    std::vector<const char*> covers() const override { return { param_ }; }
    void words (std::vector<Print>&) override; void read() override { repaint(); } void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over_ = -1; repaint(); } bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }
private:
    int count() const; juce::Rectangle<float> cell (int) const; const char* param_; int columns_, over_ = -1; bool screen_; juce::uint32 tint_;
};

// The contacts of the LYRA-8: two plates for each voice, touched together. How far a voice is open is how bright its lamp is.
class Contacts final : public Spot
{
public:
    explicit Contacts (Front& f) : Spot (f) { setMouseCursor (juce::MouseCursor::PointingHandCursor); } ~Contacts() override { let(); }
    void words (std::vector<Print>&) override; bool moves (float) override; void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { let(); } void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over_ = -1; repaint(); }
    int keyOf (int voice) const;                                  // the key that touches this voice, as the instrument is set just now
private:
    int at (juce::Point<float>) const; void touch (int); void let(); int over_ = -1, held_ = -1, key_ = -1; std::array<float, 8> open_ {};
};

// The sequential voltage source: five sliders, over each the switch that lets the step strike, below how many of them there are and what steps them on.
class FiveSteps final : public Spot
{
public:
    explicit FiveSteps (Front&);
    void words (std::vector<Print>&) override; bool moves (float) override; void read() override; void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { held_ = -1; repaint(); } void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over_ = -1; repaint(); } bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }
private:
    juce::Rectangle<float> part (int what, int i) const; std::vector<Print> printed() const; int at (juce::Point<float>) const; void press (int); void volts (int step, double to, bool drag); void keep (bool drag = false);      // what: 0 the slider, 1 the switch over it, 2 the buttons for three to five, 3 what steps it
    mr::synth::west::Patch patch_; int held_ = -1, over_ = -1, chosen_ = 0, seen_ = -1; bool moved_ = false; juce::Point<float> last_;
};

// --- what the pictures show
namespace pictures
{
void algorithm (Front&, juce::Graphics&, juce::Rectangle<float>);           // DX7: who bends whom, as the voice is wired just now
void touched (Front&, juce::Graphics&, juce::Rectangle<float>);             // the parameter that was touched last, in words
void square (Front&, juce::Graphics&, juce::Rectangle<float>);              // Wavestation: the square, the points and where it is
void lists (Front&, juce::Graphics&, juce::Rectangle<float>);               // Wavestation: how loud each of the four is, and the step of its list
void table (Front&, juce::Graphics&, juce::Rectangle<float>);               // PPG: where in the 64 waves both are
void structures (Front&, juce::Graphics&, juce::Rectangle<float>, const char* of);      // D-50: the seven ways of two partials, the chosen one bright
void recording (Front&, juce::Graphics&, juce::Rectangle<float>);           // Fairlight: the recording, its part and its loop
void partials (Front&, juce::Graphics&, juce::Rectangle<float>);            // K5000S: 64 partials of both sources
void pipe (Front&, juce::Graphics&, juce::Rectangle<float>);                // VL1: the breath and the column
void cloud (Front&, juce::Graphics&, juce::Rectangle<float>);               // GR-MEGA: the grains around the place in the sound
}
} // namespace device
