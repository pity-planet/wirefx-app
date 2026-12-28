#pragma once
// How loud the reverb of each block is, in one place, so that they can be set side by
// side. Measured with a plucked phrase (Tests/ReverbTestLoudness.cpp).
//
//   db    on the reverb alone, at every place of its control
//   top   what the upper end of a level or wet knob adds: nothing at 0, a quarter of a
//         decibel or two around the middle, all of it at the end stop

#include <string_view>

namespace mr::reverb
{
struct Strength { std::string_view id; float db, top; };

inline constexpr Strength kStrength[]
{
    { "reverb.open-hall", 0.0f, 6.0f },      { "reverb.mellow-hall", 3.0f, 6.0f },    { "reverb.swirl-hall", 0.0f, 6.0f },
    { "reverb.motion-hall", 4.3f, 0.0f },    { "reverb.big-space", 4.2f, 0.0f },      { "reverb.long-space", 3.0f, 6.5f },
    { "reverb.orbit-hall", 3.8f, 0.0f },     { "reverb.sky-wash", 3.4f, 0.0f },       { "reverb.deep-cavern", 3.8f, 0.0f },
    { "reverb.warm-room", 0.0f, 5.0f },      { "reverb.off-mic", 0.0f, 4.0f },        { "reverb.motion-room", 5.7f, 0.0f },
    { "reverb.near-air", 1.4f, 0.0f },       { "reverb.small-space", 1.0f, 6.0f },    { "reverb.echo-chamber", 0.5f, 0.0f },
    { "reverb.stairwell", 3.5f, 0.0f },      { "reverb.tiled-bath", 4.2f, 0.0f },     { "reverb.bright-sheet", 0.0f, 4.0f },
    { "reverb.motion-plate", 2.6f, 0.0f },   { "reverb.studio-plate", 3.6f, 0.0f },   { "reverb.twin-loop", 2.9f, 0.0f },
    { "reverb.quick-sheet", 1.0f, 6.0f },    { "reverb.two-spaces", 3.0f, 0.0f },     { "reverb.drip-tank", -2.4f, 0.0f },
    { "reverb.boxed-springs", 1.9f, 0.0f },  { "reverb.loose-coil", 1.0f, 0.0f },     { "reverb.slow-bloom", 5.1f, 0.0f },
    { "reverb.glint-bloom", 5.2f, 0.0f },    { "reverb.shaped-tail", 1.3f, 0.0f },    { "reverb.repeat-haze", 1.6f, 0.0f },
    { "reverb.grain-pad", 2.6f, 0.0f },      { "reverb.twin-voice", 0.0f, 4.0f },     { "reverb.halo", 2.2f, 0.0f },
    { "reverb.interval-tank", 2.6f, 0.0f },  { "reverb.octave-haze", 3.7f, 0.0f },    { "reverb.overtone", 1.5f, 6.0f },
    { "reverb.combo-spring", 0.0f, 0.0f },   { "reverb.brown-tank", 0.0f, 0.0f },     { "reverb.event-horizon", 0.0f, 0.0f },
    { "reverb.scatter-cave", 0.0f, 0.0f },   { "reverb.gated-burst", 0.0f, 0.0f },    { "reverb.vast-nave", 0.0f, 0.0f },
    { "reverb.cumulus", 1.0f, 0.0f },        { "reverb.night-drift", 5.2f, 0.0f }
};
// Whether a block has been set beside the others in this way.
constexpr bool levelled (std::string_view id) noexcept
{
    for (const auto& s : kStrength) if (s.id == id) return true;
    return false;
}
constexpr Strength strengthOf (std::string_view id) noexcept
{
    for (const auto& s : kStrength) if (s.id == id) return s;
    return { id, 0.0f, 0.0f };
}
} // namespace mr::reverb
