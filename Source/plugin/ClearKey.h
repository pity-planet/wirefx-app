#pragma once
// The cross at the end of a search field: there as long as something stands in it, and gone with it.
#include "Theme.h"

class ClearKey : public juce::Button, private juce::TextEditor::Listener
{
public:
    explicit ClearKey (juce::TextEditor& t) : Button ("Clear the search"), text_ (t)
    {
        setTitle ("Clear the search"); setTooltip ("Clear the search"); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::PointingHandCursor); text_.addListener (this); setVisible (! text_.isEmpty());
        onClick = [this] { text_.setText ({}, true); setVisible (false); text_.grabKeyboardFocus(); };
    }
    ~ClearKey() override { text_.removeListener (this); }
    // At the right end of the field; the words end in front of it.
    void place (juce::Rectangle<int> field) { setBounds (field.removeFromRight (field.getHeight()).withSizeKeepingCentre (28, 28)); setVisible (! text_.isEmpty()); }
    static constexpr int kRoom = 32;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto c = getLocalBounds().toFloat().getCentre(); const float r = 8.5f, d = 3.1f; g.setColour (juce::Colours::white.withAlpha (down ? 0.42f : over ? 0.32f : 0.20f)); g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c));
        g.setColour (theme::ink); g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, 1.6f); g.drawLine (c.x - d, c.y + d, c.x + d, c.y - d, 1.6f);
    }

private:
    // Also when the words are set by the program without telling anybody: looked at whenever the field is drawn anew (place) or changed.
    void textEditorTextChanged (juce::TextEditor&) override { setVisible (! text_.isEmpty()); }
    juce::TextEditor& text_;
};
