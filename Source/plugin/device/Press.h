#pragma once
// How hard a compressor, a limiter or a gate presses just now, for every effect that says so
// (Effect::readoutName): as a picture of the last seconds on the large card, as one line of marks
// where the picture belongs to something else, and as marks that light up from the right in the chain.
#include "../Light.h"
#include "Device.h"

namespace device
{
int pressOf (const mr::Effect&);                             // which of its readouts is the whole of it, -1: it does not press
float pressPart (float db);                                  // 0..1 along the way: 3 dB lie at a quarter, 10 dB in the middle, 40 dB at the end

class PressMeter
{
public:
    explicit PressMeter (const Context&);
    bool any() const noexcept     { return ! parts_.empty(); }
    int  parts() const noexcept   { return (int) parts_.size(); }
    bool step (float dt, const Context&, bool on);           // whether there is something new to draw
    void paint (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float lit) const;          // the last seconds: what comes out from below, what is taken away from above
    void paintLine (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float lit) const;      // one line of marks, its number beside it
    juce::String words() const;
    bool moved() const noexcept   { return moved_; }         // it has pressed since the card was opened: before that there is nothing to say
private:
    static constexpr int kKept = 128; static constexpr float kEach = 1.0f / 15.0f;                // columns kept, seconds in each
    struct Part { const char* readout; const char* name; bool gate; float now = 0, shown = 0, wait = 0; float rest = std::numeric_limits<float>::quiet_NaN(); std::array<float, kKept> past {}; };
    std::vector<Part> parts_; std::array<float, kKept> loud_ {}; int at_ = 0; float left_ = kEach, quiet_ = 99.0f; bool moved_ = false;
};
}
