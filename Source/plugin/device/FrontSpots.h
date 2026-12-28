#pragma once
// What a table of a panel cannot say: lamps that count, step keys, a patch bay with cords. Each of them works on a part of the sheet of its own.
#include "Front.h"

#include "../../dsp/effects/synth/AcidSteps.h"

namespace device
{
// A row of lamps, as many lit as voices sound. Our addition, everywhere under Added.
class Voices final : public Spot
{
public:
    Voices (Front& f, int most) : Spot (f), most_ (most) { setInterceptsMouseClicks (true, false); setTooltip ("How many voices sound just now"); }
    void words (std::vector<Print>&) override; bool moves (float) override; void paint (juce::Graphics&) override;
private:
    Print word() const; int most_, now_ = 0;
};

// A rocker that lets a source of the mixer in and keeps it out. It has no value of its own: out is a volume of nothing, in is the volume it had.
class LetIn final : public Spot
{
public:
    LetIn (Front&, const char* param, juce::uint32 tint);
    std::vector<const char*> covers() const override { return { param_ }; }
    void paint (juce::Graphics&) override; juce::String getTooltip() override; void mouseDown (const juce::MouseEvent&) override; void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); } void read() override { repaint(); }
private:
    void turn(); const char* param_; juce::uint32 tint_; float had_ = -1.0f;
};

// The keys of the TB-303: an octave in two rows, a lamp over each, beside them what a step does. A key writes the note of the chosen step and goes on to the next.
class StepKeys final : public Spot
{
public:
    explicit StepKeys (Front&);
    void words (std::vector<Print>&) override; bool moves (float) override; void read() override; void paint (juce::Graphics&) override; juce::String getTooltip() override;
    void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override; bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }
    int chosen() const { return at_; } juce::Rectangle<float> key (int note) const;      // on this spot
private:
    enum { clear, run, back, next, note, tie, rest, down, up, accent, slide, all };
    struct Rows { float bar, bottom, high, one, two, names, low; }; Rows rows() const; juce::Rectangle<float> step (int) const, button (int) const; std::vector<Print> printed() const; int which() const, length() const; mr::synth::AcidPattern now() const; void change (const std::function<void (mr::synth::AcidPattern&)>&); void press (int what); void strike (int note); static int shiftOf (int note) { return note < 0 ? -1 : note > 12 ? 1 : 0; }
    mr::synth::AcidEdits edits_; int at_ = 0, seen_ = -1, over_ = -1, played_ = 1;      // over_: 0.. a step, 100.. a key, 200.. a button
};

// The patch bay of the MS-20, every jack where it is. A cord is pulled from jack to jack, taken by either end, and let go of where there is none.
class PatchBay final : public Spot
{
public:
    explicit PatchBay (Front&);
    void words (std::vector<Print>&) override; void paint (juce::Graphics&) override; bool hitTest (int, int) override; juce::String getTooltip() override; std::vector<const char*> covers() const override; void read() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override; bool keyPressed (const juce::KeyPress&) override; void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { carried_ = -1; cord_ = -1; repaint(); }
    juce::Point<float> jack (bool from, int index) const;         // on this spot; index as in the list of the parameter, without "No cord"
private:
    int at (juce::Point<float>) const; juce::Point<float> middle (int i) const; float r() const; int cordAt (bool from, int index) const; void plug (int cord, int from, int to); void take (int jack); void put (int jack);
    int cord_ = -1, carried_ = -1, over_ = -1, cursor_ = 0; bool fromHere_ = true; juce::Point<float> mouse_;      // cord_: the one in the hand; carried_: the jack its other end is in; fromHere_: that one is an output
};

// The sign of the amplifier, where its field on the MS-20 has no knobs.
class AmpSign final : public Spot { public: explicit AmpSign (Front& f) : Spot (f) { setInterceptsMouseClicks (false, false); } void words (std::vector<Print>&) override; void paint (juce::Graphics&) override; };
} // namespace device
