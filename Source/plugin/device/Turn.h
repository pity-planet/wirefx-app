#pragma once
// The one way in which a value is changed, the same for every dial of the app (DESIGN_V5 2-3):
//
//   the hand      200 px are the whole way, up or to the right, with Shift a tenth of it. Nothing jumps when it is
//                 pressed, and until the hand has moved 4 px nothing happens at all.
//   the wheel     2 % a step, with Shift a tenth of it
//   the keys      arrows 2 %, with Shift a tenth of it; Page up and down 10 %; Home and End the ends; Delete the default
//   the number    a click on it, or Return, opens a field to type in; twice pressed anywhere else it is the default
//   Esc           while the hand holds it: as it was before
#include "../../dsp/core/Effect.h"
#include "../Theme.h"

#include <functional>
#include <optional>

namespace device
{
// What somebody has typed, in the unit of the parameter: "1.2k", "1,5 s" for a time in milliseconds, "-inf", the name of a
// choice. Nothing: there was no value in it. What lies outside the range becomes its end.
std::optional<double> parse (const mr::ParamSpec&, const juce::String&);

// A field over a number. Return and a click elsewhere take what was typed, Esc leaves everything as it was.
class NumberField : public juce::TextEditor
{
public:
    NumberField();
    void open (juce::Component& over, juce::Rectangle<int>, const juce::String& now, const juce::String& range, std::function<void (const juce::String&)> take, juce::Component* back);
    bool isOpen() const noexcept { return open_; }
    void paint (juce::Graphics&) override;
private:
    void close (bool take);
    bool open_ = false; juce::String was_; std::function<void (const juce::String&)> take_; juce::Component::SafePointer<juce::Component> back_;
};

class Turn : public juce::Slider
{
public:
    static constexpr float kWay = 200.0f, kDead = 4.0f;
    Turn();
    std::function<void()> onMenu;                                   // the right button
    juce::String range;                                             // said in the empty field
    // Opens the field over the number, or over `area` of another component where the same number stands. Text boxes that JUCE makes open themselves.
    virtual void type (juce::Component* over = nullptr, juce::Rectangle<int> area = {});
    bool typing() const                                             { return field_ != nullptr && field_->isOpen(); }

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override                       { repaint(); }

protected:
    virtual juce::Rectangle<float> number() const                   { return {}; }     // where the value stands; empty: it does not
    virtual void turned (float /*part*/) {}                         // by how much of the whole way
    virtual void held (bool /*on*/) {}                              // the hand takes it and lets it go
    void turnBy (float part);                                       // every way of turning goes through here
    void go (double value);
    bool inHand() const noexcept                                    { return down_; }
private:
    void oneStop();                                                 // the Tab key stops here once, not again at the text box inside
    bool pulled() const                                             { return isRotary() || isBar(); }      // the others are pressed where they shall be
    bool down_ = false, moved_ = false; juce::Point<float> last_; double before_ = 0.0; std::unique_ptr<NumberField> field_;
};
} // namespace device
