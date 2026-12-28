#pragma once
// The equalisers, to be played by hand.
//
// Graphic ones are a row of faders, each where its band lies in frequency, and one stroke across them draws a whole
// curve. The others are points on their own curve. The shape of what is taken hold of says where it goes: a lying one
// up and down, a standing one sideways, a round one both ways. The curve is what the effect really does with these
// settings, measured on a copy of it (Context::picture), so it is allowed to differ from where the faders stand.
#include "Stage.h"

namespace device
{
// What an equaliser is made of: which of its parameters belong together, and where a band lies that has no frequency of its own.
struct EqBand
{
    enum class Way { level, both, across, whole } way = Way::level;  // whole: the level of everything, at the right edge
    int gain = -1, freq = -1, width = -1, on = -1;
    float hz = 1000.0f;                                   // when freq is -1
    juce::String name;
    bool cutsLow = false, cutsHigh = false;
};
struct EqPlan
{
    bool faders = false;
    std::vector<EqBand> bands;
    float most = 15.0f;                                   // dB of a control at its end that does not count in dB, and of the axis
    float zero = 0.0f;                                    // where such a control does nothing
    static EqPlan of (const mr::EffectInfo&);             // empty when the effect is not known here
};
float hertzOf (const Context&, const EqBand&);            // where it lies just now
float decibelsOf (const EqPlan&, const mr::ParamSpec&, float value);     // what it says it does
} // namespace device
