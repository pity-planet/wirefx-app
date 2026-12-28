#pragma once
// A picture that is played. It stands on the card in the place of the large scale where a picture says more than one
// number: the bands of an equaliser (EqFaders) and the microphones in front of a cabinet (MicStage).
//
// It turns the same values as the dials and in the same way: the dials move along, the sound follows at once, and
// whatever one hold of the hand does is one step of undo. What the hand is on is white, as whatever is chosen.
#include "Device.h"
#include "Reaction.h"

namespace device
{
class Stage : public juce::Component, public juce::TooltipClient
{
public:
    static std::unique_ptr<Stage> make (DeviceView&);     // nothing for an effect that has no such picture
    explicit Stage (DeviceView&);
    ~Stage() override;

    // The one light of the card, in the coordinates of this picture: it lies where the sound is made.
    struct Glow { juce::Point<float> at; float radius = 0.0f, rest = 0.40f; };
    virtual Glow glow() const = 0;
    virtual bool advance (float dt, const Reaction&) = 0; // the next moment; whether anything moves
    juce::String getTooltip() override { return known_ ? juce::String() : tip_; }      // until something has been pulled for the first time
    virtual bool showsCurve() const { return false; }     // the small picture at the left would say the same again
    virtual bool shortNames() const { return false; }     // its dials have names that fit under small ones

protected:
    // Something that can be taken hold of, as the keyboard and a screen reader meet it. The mouse goes past it to the picture.
    class Grip : public juce::Component
    {
    public:
        Grip();
        std::function<bool (const juce::KeyPress&)> onKey;
        std::function<void()> onFocus;
        std::function<juce::String()> says;               // its values in words
        std::function<int()> leads;                       // the parameter a screen reader turns, -1: none
        bool keyPressed (const juce::KeyPress& k) override { return onKey && onKey (k); }
        void focusGained (FocusChangeType) override;
        void focusLost (FocusChangeType) override;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        DeviceView* owner = nullptr;
    };

    void hold();                                          // the hand is on it: from here to letGo() everything is one step of undo
    void letGo();
    void put (int param, float value);                    // within its range; the dial goes along
    void home (int param);
    float now (int param) const { return param < 0 ? 0.0f : o_.ctx.get (param); }
    float part (int param) const { return param < 0 ? 0.0f : partOf (spec (param), now (param)); }
    const mr::ParamSpec& spec (int param) const { return o_.ctx.params()[(size_t) param]; }
    // Values side by side, flush right: a small name over a number in dots. Returns how much room they took.
    float numbers (juce::Graphics&, juce::Rectangle<float>, const std::vector<int>& params, const juce::StringArray& names, float lit) const;

    DeviceView& o_;
    bool held_ = false;
    juce::String tip_;

private:
    static inline bool known_ = false;
};

std::unique_ptr<Stage> makeEqFaders (DeviceView&);
std::unique_ptr<Stage> makeMicStage (DeviceView&);
} // namespace device
