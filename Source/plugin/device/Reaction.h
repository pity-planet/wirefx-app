#pragma once
// How the light of an effect answers what is played. One rule for every surface of the app: a light in
// the colour of its kind, resting; each kind answers in its own way, so that it is known by its
// movement as well as by its colour. The card in the chain and the large one use the same.
#include "../Light.h"
#include "../../dsp/core/Effect.h"

namespace device
{
class Reaction
{
public:
    enum class Way { burst,      // drive: flares up with the pick, hard and short
                     bloom,      // amp: opens, sags a little and closes slowly
                     air,        // cabinet, microphone: pushes like a cone
                     squeeze,    // compressor: pressed flat by the gain reduction
                     door,       // gate: a slit that opens
                     sweep,      // EQ, wah, filter: stands where the filter stands
                     sway,       // modulation: swings with its rate and depth
                     repeat,     // delay: every echo is a flash further to the right
                     spread,     // reverb: grows as it dies away
                     reverse,    // swells up and breaks off
                     lift,       // pitch, synth: a second light above or below
                     scatter,    // grains
                     plain };
    struct Reads { Way way = Way::plain; light::Hue hue = light::Hue::steel; int main = -1, rate = -1, depth = -1, time = -1, feedback = -1, decay = -1, place = -1, across = -1, up = -1; bool pulse = false; };
    static const Reads& readsOf (const mr::EffectInfo&);           // which of its parameters say how it moves; found once

    // values: one per parameter. extra: the gain a compressor or a gate has just set, in dB, if the effect says so, otherwise NaN.
    bool step (float dt, const mr::EffectInfo&, const float* values, float in, float out, float extra);     // whether anything moves

    struct Lamp { float x = 0, y = 0, sx = 1, sy = 1, power = 0; };          // place in half sizes, size and strength; the first is always there
    std::array<Lamp, 3> lamps {};
    float needle = 0, active = 0, level = 0, age = 99.0f;                   // the needle 0..1; seconds since the last note
private:
    struct Hit { float age = 99, power = 0; }; std::array<Hit, 6> hits_ {}; int next_ = 0;
    float fast_ = 0, slow_ = 0, energy_ = 0, first_ = 0, sag_ = 0, phase_ = 0, wait_ = 0, seenNeedle_ = 0; std::array<Lamp, 3> seen_ {}; juce::Random random_;
    static constexpr float kFlashes = 3.0f;                      // a second, at most: more can harm people with photosensitive epilepsy
    std::array<float, 3> flashes_ { -9.0f, -9.0f, -9.0f }; float clock_ = 0.0f, trough_ = 0.0f, crest_ = 0.0f; bool risen_ = false;
};

// The light itself. centre and radius: where it rests. rest: how bright it is without sound (0.42, chosen 0.65).
void shine (juce::Graphics&, juce::Point<float> centre, float radius, light::Hue, const Reaction&, float rest, float alpha = 1.0f, bool still = false);      // still: only brighter and darker, for the small cards

// Numbers along a parameter's way.
float partOf (const mr::ParamSpec&, float value);                            // 0..1
float valueAt (const mr::ParamSpec&, float part);
}
