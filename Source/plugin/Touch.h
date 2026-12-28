#pragma once
#include "StarterRigs.h"
#include "../dsp/core/Effect.h"

#include <cmath>
#include <cstring>

// How far the gains of a preset are turned down so that it answers the hand. The presets were written for softer strings than
// the app asks for by now (peaks at -12 dBFS): what was meant to be clean was driven flat, and a soft touch sounded like a hard
// one. The factors are found by playing (tools/PresetTouch.cpp, with what each scene is meant to be in tools/dev/preset-touch.txt).
namespace rigs
{
// pad: dB less in front of every amp and drive, taken back behind it, in all scenes. k, for each scene: 1 is as it was written; other than
// that drives are no louder than what goes in, and every dial of gain stands at this part of its way.
struct Touch { const char* name; float pad; float k[3]; };
inline const Touch kTouch[] {
#include "Touch.inc"
    { "", 0, { 1, 1, 1 } } };
inline bool touchOff = false;                              // for the tool that finds the factors

// The dials that decide how much a block breaks up: those with an edge, or the usual names where none was measured.
inline bool drives (const std::string& id) { return id.rfind ("drive.", 0) == 0 || id.rfind ("fuzz.", 0) == 0; }
inline bool isGain (const mr::EffectInfo& info, size_t p)
{
    if (! std::isnan (info.params[p].edge)) return true; for (const auto& s : info.params) if (! std::isnan (s.edge)) return false;
    const auto& id = info.params[p].id; return id == "gain" || id == "drive" || id == "volume" || id == "fuzz" || id == "volumeb" || id == "distortion";
}
inline void soften (const mr::EffectInfo& info, std::vector<float>& values, float& levelDb, float k)
{
    if (k == 1.0f || ! (drives (info.id) || info.id.rfind ("amp.", 0) == 0)) return; if (drives (info.id)) levelDb += std::min (0.0f, info.levelDb);
    for (size_t p = 0; p < info.params.size() && p < values.size(); ++p) if (isGain (info, p)) values[p] = std::min (info.params[p].max, info.params[p].min + k * (values[p] - info.params[p].min));
}
inline void touch (mr::RigState& rig, const mr::Registry& reg, float pad, const float (&k)[3])
{
    for (auto& b : rig.blocks) if (const auto* d = reg.find (b.effectId))
    {
        if (pad != 0.0f && (drives (d->info.id) || d->info.id.rfind ("amp.", 0) == 0)) b.inputDb = std::max (-24.0f, b.inputDb + pad);
        // What an amp hums by itself comes up with what is taken back behind it, so there is less of it from the start.
        const auto still = [&] (std::vector<float>& v) { if (pad < 0.0f && d->info.id.rfind ("amp.", 0) == 0) for (size_t p = 0; p < v.size() && p < d->info.params.size(); ++p) if (d->info.params[p].id == "ripple" || d->info.params[p].id == "hum") v[p] *= 0.05f; };
        still (b.values); for (auto& s : rig.scenes) for (auto& e : s.entries) if (e.block == b.id) still (e.values);
        soften (d->info, b.values, b.levelDb, k[0]);
        for (size_t s = 0; s < rig.scenes.size() && s < 3; ++s) for (auto& e : rig.scenes[s].entries) if (e.block == b.id) soften (d->info, e.values, e.levelDb, k[s]);
    }
}
inline void touch (mr::RigState& rig, const std::string& name, const mr::Registry& reg) { if (! touchOff) for (const auto& t : kTouch) if (name == t.name) { touch (rig, reg, t.pad, t.k); return; } }
}
