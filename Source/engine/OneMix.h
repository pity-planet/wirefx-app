#pragma once
// Every echo and every room has one Mix, whatever dials the original has.
//
//   own      the device has such a dial: that one is it
//   levels   it has one level for what goes in and one or two for the effect: the Mix moves them together.
//            At 50 % both stand equally high; below that the dry sound stays full, above it the effect does.
//   around   neither makes sense: the mix around the whole block
//
// Nothing of it is stored. Where it stands is read from the levels, so it is right whoever has moved them,
// and turning it goes on from there without a jump.
#include "../dsp/core/Effect.h"

#include <utility>
#include <vector>

namespace mr
{
constexpr int kOneMix = 1000;      // in Binding::param: the Mix of an effect that has no dial of its own for it

struct OneMix
{
    enum class Kind { none, own, levels, around };
    using Values = std::vector<float>;
    Kind kind = Kind::none;
    int own = -1;                  // own: which parameter
    int dry = -1, gate = -1;       // levels: the dry sound, and a switch that can cut it off
    bool kills = false;            // that switch cuts while it is on, not while it is off
    std::vector<int> wet;          // levels: the effect

    static OneMix of (const EffectInfo&);
    bool any() const noexcept      { return kind != Kind::none; }
    bool moves (int param) const noexcept;                     // one of its levels
    bool cut (const Values& v) const noexcept { return gate >= 0 && (size_t) gate < v.size() && (v[(size_t) gate] < 0.5f) != kills; }
    // 0..1; `around` is BlockState::mix.
    float read (const EffectInfo&, const Values&, float around) const noexcept;
    // Which parameters have to stand where for that Mix. Nothing for Kind::around.
    std::vector<std::pair<int, float>> set (const EffectInfo&, const Values&, float mix) const;
};
} // namespace mr
