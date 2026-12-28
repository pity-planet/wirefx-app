#pragma once
// Light and surfaces for everything that is drawn as an object. One light, above
// and a little to the left: a raised part is lighter at the top and throws a
// shadow down, a recess is the other way round. Textures are computed from height
// fields. All objects are our own designs, not drawings of existing products.
#include "../../dsp/core/Effect.h"
#include "../Theme.h"

namespace material
{
enum class Finish { enamel, hammered, brushed, grained, woven, wood };
const juce::Image& relief (Finish);                      // seamless 256 x 256, white and black with alpha

struct Skin
{
    juce::Colour body, accent, cap, print;               // surface, light and value colour, knob, lettering
    Finish finish = Finish::enamel;
    int shape = 0;                                       // a variant of the form, 0..3
};
Skin skinFor (const mr::EffectInfo&);                    // a family palette, chosen by the block's id

void shadow (juce::Graphics&, const juce::Path&, float height);
void body   (juce::Graphics&, juce::Rectangle<float>, float radius, const Skin&, float height = 10.0f);
void plate  (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour, Finish);
void recess (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour floor);
void glass  (juce::Graphics&, juce::Rectangle<float>, float radius);
void screw  (juce::Graphics&, juce::Point<float>, float radius, float turn);
void lamp   (juce::Graphics&, juce::Point<float>, float radius, juce::Colour, float brightness);
void cap    (juce::Graphics&, juce::Point<float>, float radius, float angle, const Skin&, float lift);
void button (juce::Graphics&, juce::Point<float>, float radius, float pressed);

inline float ease (float t) { return t * t * (3.0f - 2.0f * t); }

// A damped spring that overshoots a little: things arrive, they do not just stop.
struct Spring
{
    float value = 0.0f, target = 0.0f, velocity = 0.0f, stiffness = 420.0f, damping = 24.0f;
    void snap (float v) noexcept { value = target = v; velocity = 0.0f; }
    bool moving() const noexcept { return std::abs (target - value) > 0.001f || std::abs (velocity) > 0.01f; }
    void step (float dt) noexcept
    {
        if (theme::still) { snap (target); return; }
        for (float left = juce::jmin (dt, 0.05f); left > 0.0f; left -= 0.004f)
        {
            const float h = juce::jmin (left, 0.004f);
            velocity += (stiffness * (target - value) - damping * velocity) * h;
            value += velocity * h;
        }
        if (! moving()) snap (target);
    }
};
} // namespace material
