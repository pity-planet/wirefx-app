// Another rig beside the one that plays: a synth under a guitar, a voice beside both. Its rows go into rows that are free,
// with everything that belongs to them; nothing of what is there already moves or changes its sound.
#include "Engine.h"

#include <algorithm>

namespace mr
{
namespace
{
std::array<bool, kRows> usedRows (const RigState& rig)
{
    std::array<bool, kRows> used {}; for (int r = 0; r < kRows; ++r) used[(size_t) r] = rig.rows[(size_t) r].source != RowSource::none;
    for (const auto& b : rig.blocks) used[(size_t) b.cell.row] = true; for (const auto& l : rig.links) used[(size_t) l.fromRow] = used[(size_t) l.toRow] = true; return used;
}
bool ofBlock (const Binding& b) { using T = Binding::Target; return b.target == T::parameter || b.target == T::enabled || b.target == T::mix || b.target == T::level; }
bool sameHand (const Binding& a, const Binding& b) { return a.source == b.source && a.sourceIndex == b.sourceIndex && (a.source != Binding::Source::midiCc || a.midiChannel == 0 || b.midiChannel == 0 || a.midiChannel == b.midiChannel); }
} // namespace

Beside layBeside (const RigState& from, RigState& to, const std::array<float, kRows>& gainDb, BlockId next)
{
    Beside r; const auto need = usedRows (from), used = usedRows (to); std::array<int, kRows> place; place.fill (-1);
    for (int i = 0; i < kRows; ++i) { r.needs += need[(size_t) i]; r.free += ! used[(size_t) i]; } if (r.needs == 0 || r.needs > r.free) return r;
    for (int i = 0, at = 0; i < kRows; ++i) if (need[(size_t) i]) { while (used[(size_t) at]) ++at; place[(size_t) i] = at++; r.rows.push_back (place[(size_t) i]); }
    const auto rowOf = [&] (int row) { return row >= 0 && row < kRows ? place[(size_t) row] : -1; };

    for (int i = 0; i < kRows; ++i) if (const int at = place[(size_t) i]; at >= 0)
    {
        auto& row = to.rows[(size_t) at] = from.rows[(size_t) i]; if (row.sink != RowSink::none) row.outputDb = std::clamp (row.outputDb + gainDb[(size_t) i], -96.0f, 24.0f);
        for (size_t c = 0; c < to.cuts.size(); ++c) to.cuts[c][(size_t) at] = from.cuts[c][(size_t) i];
    }
    for (auto l : from.links) { l.fromRow = rowOf (l.fromRow); l.toRow = rowOf (l.toRow); to.links.push_back (l); }

    // The scenes of the rig that is there stay what they are, and in each of them the new part is as it comes. Where there
    // were none, those of the new part come along.
    const auto old = to.blocks; std::vector<std::pair<BlockId, BlockId>> ids; const auto idOf = [&] (BlockId id) { for (const auto& [a, b] : ids) if (a == id) return b; return BlockId (0); };
    std::vector<const BlockState*> order; for (const auto& b : from.blocks) order.push_back (&b); std::sort (order.begin(), order.end(), [] (auto* a, auto* b) { return a->cell.row != b->cell.row ? a->cell.row < b->cell.row : a->cell.column < b->cell.column; });
    for (const auto* p : order) { BlockState b = *p; b.id = next++; ids.push_back ({ p->id, b.id }); if (r.first == 0) r.first = b.id; b.cell.row = rowOf (b.cell.row); b.sidechainRow = rowOf (b.sidechainRow); b.pinned = false; to.blocks.push_back (std::move (b)); }
    const auto entry = [] (const BlockState& b) { return SceneState::Entry { b.id, b.enabled, b.values, b.mix, b.levelDb }; }; const auto stored = [] (const SceneState& s) { return ! s.entries.empty(); };
    if (std::any_of (to.scenes.begin(), to.scenes.end(), stored)) { for (auto& s : to.scenes) if (stored (s)) for (size_t i = old.size(); i < to.blocks.size(); ++i) s.entries.push_back (entry (to.blocks[i])); }
    else if (std::any_of (from.scenes.begin(), from.scenes.end(), stored))
    {
        to.activeScene = from.activeScene;
        for (size_t i = 0; i < to.scenes.size(); ++i) if (stored (from.scenes[i])) { auto& s = to.scenes[i]; s.name = from.scenes[i].name; for (const auto& b : old) s.entries.push_back (entry (b)); for (auto e : from.scenes[i].entries) if ((e.block = idOf (e.block)) != 0) s.entries.push_back (std::move (e)); }
    }

    // What moves the new part: a macro that is taken gives way to one that is free, a pedal or a knob that has work already keeps to it.
    std::array<int, kNumMacros> macro; macro.fill (-1); std::array<bool, kNumMacros> taken {}; using Source = Binding::Source; const auto macros = [] (const Binding& b) { return b.source == Source::macro && b.sourceIndex >= 0 && b.sourceIndex < kNumMacros; };
    for (const auto& b : to.bindings) if (macros (b)) taken[(size_t) b.sourceIndex] = true;
    std::array<bool, kNumMacros> wanted {}; for (const auto& b : from.bindings) if (macros (b) && ofBlock (b)) wanted[(size_t) b.sourceIndex] = true;
    for (size_t i = 0; i < macro.size(); ++i) if (wanted[i] && ! taken[i]) { macro[i] = (int) i; taken[i] = true; }
    for (size_t i = 0; i < macro.size(); ++i) if (wanted[i] && macro[i] < 0) for (size_t k = 0; k < taken.size(); ++k) if (! taken[k]) { macro[i] = (int) k; taken[k] = true; break; }
    const auto before = to.bindings;
    for (auto b : from.bindings)
    {
        if (! ofBlock (b) || (b.block = idOf (b.block)) == 0) continue;
        if (macros (b)) { if ((b.sourceIndex = macro[(size_t) b.sourceIndex]) < 0) continue; } else if (std::any_of (before.begin(), before.end(), [&] (const Binding& o) { return sameHand (o, b); })) continue;
        to.bindings.push_back (b);
    }
    r.done = true; return r;
}
} // namespace mr
