#include "CabPath.h"
#include "Kinds.h"

#include <algorithm>
#include <array>
#include <set>

Speaker speakerOf (const std::string& id)
{
    if (id == "cab.file-loader" || id == "file.impulse") return Speaker::ownFile;
    if (id == "amp.three-and-room") return Speaker::cabinet;      // it carries its loudspeakers
    if (id == "file.capture" || kindOf (id).name == "Rotary Speaker") return Speaker::maybe;
    return id.rfind ("cab.", 0) == 0 && id.rfind ("cab.mic-", 0) != 0 ? Speaker::cabinet : Speaker::none;
}

std::vector<CabNotice> cabNotices (const mr::Registry& registry, const mr::RigState& rig, bool realCabinet)
{
    // What a row carries at one place: the cabinets last passed on the ways that lead there, and amps still without one.
    struct Signal { bool live = false; std::set<mr::BlockId> cabs, amps; void add (const Signal& s) { live = live || s.live; cabs.insert (s.cabs.begin(), s.cabs.end()); amps.insert (s.amps.begin(), s.amps.end()); } };
    std::array<Signal, mr::kRows> now; for (size_t r = 0; r < now.size(); ++r) now[r].live = rig.rows[r].source != mr::RowSource::none;
    const auto find = [&] (mr::BlockId id) { return std::find_if (rig.blocks.begin(), rig.blocks.end(), [&] (const mr::BlockState& b) { return b.id == id; }); };
    std::vector<CabNotice> found; std::set<mr::BlockId> heard;      // amps that pass a speaker on one way at least
    for (int c = 0; c <= mr::kColumns; ++c)
    {
        const auto before = now;
        for (size_t r = 0; r < now.size(); ++r) if (rig.cuts[(size_t) c][r]) now[r] = {};
        for (const auto& l : rig.links) if (l.boundary == c) now[(size_t) l.toRow].add (before[(size_t) l.fromRow]);
        for (const auto& b : rig.blocks)
        {
            if (b.cell.column != c || ! b.enabled) continue;
            auto& s = now[(size_t) b.cell.row]; if (const auto* def = registry.find (b.effectId); def != nullptr && def->info.instrument) s.live = true;
            if (! s.live) continue;
            if (! cabinetFor (b.effectId).empty()) { s.amps.insert (b.id); continue; }
            const auto speaker = speakerOf (b.effectId); if (speaker == Speaker::none) continue;
            heard.insert (s.amps.begin(), s.amps.end()); s.amps.clear(); if (speaker == Speaker::maybe) continue;
            const bool own = speaker == Speaker::ownFile;
            if (realCabinet) found.push_back ({ CabNotice::What::secondCabinet, b.id, 0, own });
            else if (! s.cabs.empty()) { const auto first = *s.cabs.begin(); found.push_back ({ CabNotice::What::secondCabinet, b.id, first, own || speakerOf (find (first)->effectId) == Speaker::ownFile }); }
            s.cabs = { b.id };
        }
    }
    std::set<mr::BlockId> bare; for (size_t r = 0; r < now.size(); ++r) if (rig.rows[r].sink != mr::RowSink::none) bare.insert (now[r].amps.begin(), now[r].amps.end());
    if (! realCabinet) for (const auto id : bare) if (! heard.contains (id)) found.push_back ({ CabNotice::What::noCabinet, id, 0, false });
    return found;
}
