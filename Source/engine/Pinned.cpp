// Effects that the player has pinned stay when another rig is loaded: with their settings, at the same
// end of the chain. A compressor or a tuner that stood in front of the amp stands in front of the new
// one, a reverb behind it stands behind it. Where the new rig brings the same effect, the pinned one
// takes its place, so that nothing is heard twice.
#include "Engine.h"

#include <algorithm>

namespace mr
{
namespace
{
bool startsWith (const std::string& s, const char* w) { return s.rfind (w, 0) == 0; }
// What a chain turns around: in front of it is something else than behind it.
bool isMiddle (const std::string& id) { for (const char* f : { "amp.", "cab.", "file.", "drive.", "fuzz.", "mic." }) if (startsWith (id, f)) return true; return false; }
bool belongsBehind (const std::string& id) { for (const char* f : { "delay.", "reverb.", "modulation.", "texture.", "grain." }) if (startsWith (id, f)) return true; return false; }

bool isFront (const RigState& rig, const BlockState& b)
{
    bool left = false, right = false;
    for (const auto& o : rig.blocks) if (! o.pinned && o.cell.row == b.cell.row && isMiddle (o.effectId)) (o.cell.column < b.cell.column ? left : right) = true;
    return left ? false : right ? true : ! belongsBehind (b.effectId);
}
bool isVoice (const RigState& rig, int row) { return rig.rows[(size_t) row].source == RowSource::mic; }
// Where a row gets its sound from in the end.
int origin (const RigState& rig, int row)
{
    for (int step = 0; step < kRows && rig.rows[(size_t) row].source == RowSource::none; ++step)
    {
        const auto l = std::find_if (rig.links.begin(), rig.links.end(), [row] (const Link& x) { return x.toRow == row; }); if (l == rig.links.end()) break; row = l->fromRow;
    }
    return row;
}
// Where it goes to in the end.
int goal (const RigState& rig, int row)
{
    for (int step = 0; step < kRows && rig.rows[(size_t) row].sink == RowSink::none; ++step)
    {
        const Link* last = nullptr; for (const auto& l : rig.links) if (l.fromRow == row && (last == nullptr || l.boundary > last->boundary)) last = &l; if (last == nullptr) break; row = last->toRow;
    }
    return row;
}
bool taken (const RigState& rig, Cell c) { return std::any_of (rig.blocks.begin(), rig.blocks.end(), [c] (const BlockState& b) { return b.cell == c; }); }

// Everything from this column on moves one to the right; the rows stay beside each other.
bool shift (RigState& rig, int column)
{
    for (const auto& b : rig.blocks) if (b.cell.column >= kColumns - 1) return false;
    for (const auto& l : rig.links) if (l.boundary >= kColumns) return false;
    for (auto& b : rig.blocks) if (b.cell.column >= column) ++b.cell.column;
    for (auto& l : rig.links) if (l.boundary >= column) ++l.boundary;
    for (int c = kColumns; c > column; --c) rig.cuts[(size_t) c] = rig.cuts[(size_t) c - 1];
    if (column == 0) rig.cuts[0].fill (false);
    return true;
}
} // namespace

int carryPinned (const RigState& from, RigState& to)
{
    for (auto& b : to.blocks) b.pinned = false;           // a pin belongs to the player and not to a preset
    std::vector<const BlockState*> pinned; for (const auto& b : from.blocks) if (b.pinned) pinned.push_back (&b);
    if (pinned.empty()) return 0;
    std::stable_sort (pinned.begin(), pinned.end(), [] (const auto* a, const auto* b) { return a->cell.column < b->cell.column; });

    BlockId next = 1; for (const auto& b : from.blocks) next = std::max (next, b.id + 1); for (const auto& b : to.blocks) next = std::max (next, b.id + 1);
    int left = 0, inFront = 0;
    for (const auto* p : pinned)
    {
        const bool voice = isVoice (from, origin (from, p->cell.row)), front = isFront (from, *p);
        int row = -1; for (int r = 0; r < kRows && row < 0; ++r) if (const auto s = to.rows[(size_t) r].source; s != RowSource::none && isVoice (to, r) == voice) row = r;
        if (row < 0) { ++left; continue; }                // no such instrument in this preset

        BlockState b = *p; b.id = next++; if (b.sidechainRow >= 0) b.sidechainRow = -1;
        const int end = goal (to, row); bool placed = false;
        for (auto& o : to.blocks)
            if (! o.pinned && o.effectId == b.effectId && (o.cell.row == row || o.cell.row == end))
            {
                // Its scenes and knobs go with it: what is pinned does not change with the scene.
                const BlockId gone = o.id; b.cell = o.cell; o = b; placed = true;
                for (auto& s : to.scenes) std::erase_if (s.entries, [gone] (const auto& e) { return e.block == gone; });
                std::erase_if (to.bindings, [gone] (const Binding& x) { return x.block == gone && x.target <= Binding::Target::level; }); break;
            }
        if (! placed && front)
        {
            if (! shift (to, inFront)) { ++left; continue; }
            b.cell = { row, inFront++ }; to.blocks.push_back (b); placed = true;
        }
        if (! placed)
        {
            int at = 0; for (const auto& o : to.blocks) if (o.cell.row == end) at = std::max (at, o.cell.column + 1);
            for (const auto& l : to.links) if (l.fromRow == end || l.toRow == end) at = std::max (at, l.boundary);
            if (at >= kColumns || taken (to, { end, at })) { ++left; continue; }
            b.cell = { end, at }; to.blocks.push_back (b);
        }
        // Pedals and MIDI knobs that move it still do. The macros belong to the presets.
        for (auto x : from.bindings) if (x.block == p->id && x.target <= Binding::Target::level && x.source != Binding::Source::macro && x.source != Binding::Source::knob) { x.block = b.id; to.bindings.push_back (x); }
    }
    return left;
}
} // namespace mr
