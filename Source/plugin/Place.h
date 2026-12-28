#pragma once
#include "StarterRigs.h"
#include "../dsp/core/Effect.h"

#include <algorithm>
#include <cmath>

// Where the layers of a preset for a guitar stand between left and right. A second guitar goes to the other side in the scenes in
// which it sounds, and only in those: alone, a guitar stands in the middle. Strings and organs out of the same hand stand less far
// out, keys a little to the right, and what is only room or low end stays where it is. The dry sound is placed in front of the
// echoes and rooms of its row, so that those stay wide. The pan of a row, which lowers the far side only (35 % are 1.4 dB), is
// taken as what was meant and done here instead.
namespace rigs
{
enum class Layer { none, room, low, bed, guitar, keys };

inline bool family (const std::string& id, const char* f) { return id.rfind (f, 0) == 0; }
inline Layer layerOf (const mr::RigState& rig, int row, const mr::Registry& reg)
{
    bool guitar = false, bed = false, any = false, low = false;
    for (const auto& b : rig.blocks) if (b.cell.row == row)
    {
        any = true; const auto& id = b.effectId; if (const auto* d = reg.find (id); d != nullptr && d->info.instrument) return Layer::keys;
        if (id == "pitch.stair-sub" || (family (id, "cab.") && id.find ("-b") != std::string::npos)) low = true;
        if (family (id, "amp.") || family (id, "cab.") || family (id, "drive.") || family (id, "fuzz.") || id.find ("acoustic") != std::string::npos || id == "filter.guitar-recast") guitar = true;
        if (family (id, "pitch.")) bed = true;
    }
    if (! any) return Layer::none; if (low) return Layer::low;
    for (const auto& l : rig.links) if (l.toRow == row && l.fromRow != row && l.band != mr::Band::full) return Layer::room;       // a row that has only the top or the bottom of another belongs to it
    return row == 0 || guitar ? Layer::guitar : bed ? Layer::bed : Layer::room;
}
// Does row r sound in this scene: a volume that is shut keeps it out.
inline bool sounds (const mr::RigState& rig, int row, size_t scene)
{
    for (const auto& b : rig.blocks) if (b.cell.row == row && b.effectId == "utility.volume") for (const auto& e : rig.scenes[scene].entries) if (e.block == b.id && ! e.values.empty() && e.values[0] < 25.0f) return false;
    return true;
}
inline void place (mr::RigState& rig, const mr::Registry& reg, mr::BlockId& next)
{
    using namespace mr; const auto* def = reg.find ("utility.pan"); if (def == nullptr) return;
    std::array<Layer, (size_t) kRows> what {}; std::array<float, (size_t) kRows> meant {}; int others = 0; bool said = false;
    for (int r = 0; r < kRows; ++r)
    {
        const auto& row = rig.rows[(size_t) r]; what[(size_t) r] = row.sink == RowSink::main ? layerOf (rig, r, reg) : Layer::none; meant[(size_t) r] = 90.0f * row.pan; said = said || row.pan != 0.0f;
        if (r > 0 && (what[(size_t) r] == Layer::guitar || what[(size_t) r] == Layer::bed || (what[(size_t) r] == Layer::room && row.pan != 0.0f))) ++others;
    }
    if (what[0] != Layer::guitar) return; int side = 0;
    for (int r = 0; r < kRows; ++r)
    {
        const auto w = what[(size_t) r]; if (w == Layer::none || w == Layer::low || (w == Layer::room && meant[(size_t) r] == 0.0f) || (r == 0 && others == 0)) continue;
        float at = meant[(size_t) r]; if (! said) at = r == 0 ? 0.0f : w == Layer::keys ? 22.0f : (side++ % 2 == 0 ? 1.0f : -1.0f) * (w == Layer::guitar ? 45.0f : 35.0f);
        if (r > 0 && at == 0.0f) continue; rig.rows[(size_t) r].pan = 0.0f;
        // Behind the last block that makes the sound and behind what is sent to another layer, in front of the echoes; where no column is free, at the end.
        int core = -1; for (const auto& b : rig.blocks) if (b.cell.row == r) if (! family (b.effectId, "reverb.") && ! family (b.effectId, "delay.") && ! family (b.effectId, "modulation.")) core = std::max (core, b.cell.column);
        const auto taken = [&] (int c) { return std::any_of (rig.blocks.begin(), rig.blocks.end(), [&] (const BlockState& b) { return b.cell.row == r && b.cell.column == c; }); };
        int column = core + 1; for (const auto& l : rig.links) if (l.fromRow == r && l.toRow != r) column = std::max (column, l.boundary); while (column < kColumns && taken (column)) ++column; if (column >= kColumns) continue;
        BlockState b; b.id = next++; b.effectId = "utility.pan"; b.cell = { r, column }; b.trails = false; for (const auto& p : def->info.params) b.values.push_back (p.def);
        for (size_t i = 0; i < b.quickParams.size(); ++i) if (i >= b.values.size()) b.quickParams[i] = -1;
        const auto dial = [&] (std::vector<float>& v, float pan)
        {
            for (size_t i = 0; i < v.size(); ++i)
            {
                const auto& id = def->info.params[i].id; if (id == "pan") v[i] = std::round (pan); if (id == "mode") v[i] = 1.0f;
                if (id == "level") { const double a = 1.5707963 * std::abs (pan) / 100.0, near = 1.0 + std::sin (a), far = std::cos (a); v[i] = (float) (-10.0 * std::log10 (0.5 * (near * near + far * far))); }
            }
        };
        for (size_t s = 0; s < rig.scenes.size(); ++s)
        {
            auto& scene = rig.scenes[s]; if (scene.entries.empty()) continue; float pan = at;
            if (r == 0)
            {
                // The first guitar steps aside for the others that sound, to the side they leave free.
                float weight = 0.0f; for (int o = 1; o < kRows; ++o) { const auto x = what[(size_t) o]; if ((x == Layer::guitar || x == Layer::bed || (x == Layer::room && meant[(size_t) o] != 0.0f)) && sounds (rig, o, s)) weight = std::max (weight, x == Layer::bed ? 25.0f : 40.0f); }
                pan = weight == 0.0f ? 0.0f : said ? at : -weight;
            }
            SceneState::Entry e { b.id, true, b.values, 1.0f, 0.0f }; dial (e.values, pan); if (s == 0) b.values = e.values; scene.entries.push_back (std::move (e));
        }
        rig.blocks.push_back (std::move (b));
    }
}
}
