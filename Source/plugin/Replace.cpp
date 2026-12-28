#include "Replace.h"
#include "PluginEditor.h"
#include "device/Relevance.h"

#include <set>

using namespace juce;
using ui::text;

const mr::BlockState* cabinetBehind (const std::vector<mr::BlockState>& blocks, mr::BlockId amp)
{
    const auto at = std::find_if (blocks.begin(), blocks.end(), [amp] (auto& b) { return b.id == amp; });
    if (at == blocks.end()) return nullptr;
    const mr::BlockState* next = nullptr;
    for (const auto& b : blocks)
        if (b.cell.row == at->cell.row && b.cell.column > at->cell.column && b.effectId.starts_with ("cab.") && ! b.effectId.starts_with ("cab.mic-") && (next == nullptr || b.cell.column < next->cell.column)) next = &b;
    return next;
}

namespace
{
// What a dial does, by its name; empty: nothing that can be compared.
String does (const mr::ParamSpec& s)
{
    if (s.unit == mr::Unit::choice || s.unit == mr::Unit::onOff) return {}; const auto n = text (s.name).toLowerCase().upToFirstOccurrenceOf ("(", false, false).trim().trimCharactersAtEnd ("0123456789i&+, ").trim(); const auto ends = [&n] (const char* w) { return n == w || n.endsWith (String (" ") + w); };
    static const std::vector<std::pair<const char*, std::vector<const char*>>> all { { "predelay", { "pre-delay", "pre delay", "predelay" } }, { "lowcut", { "low cut", "low-cut" } }, { "highcut", { "high cut", "high-cut" } }, { "treble", { "treble" } }, { "middle", { "middle", "mid", "mids" } }, { "bass", { "bass" } }, { "presence", { "presence" } }, { "tone", { "tone" } }, { "mix", { "mix" } }, { "repeats", { "repeats", "feedback" } }, { "rate", { "rate", "speed" } }, { "depth", { "depth" } }, { "decay", { "decay" } }, { "time", { "time", "delay" } } };
    for (const auto& [word, names] : all) for (const auto* w : names) if (ends (w)) return word;
    return {};
}
}
Follow followed (const mr::EffectInfo& from, const std::vector<float>& set, const mr::EffectInfo& to, const std::vector<float>& start)
{
    Follow f; f.values.assign (from.params.size(), -1); if (set.size() < from.params.size() || start.size() < to.params.size()) { f.controls = f.values; return f; }
    const auto a = relevance::of (from.id, from.params, set.data()), b = relevance::of (to.id, to.params, start.data()); const auto up = [] (const auto& s, size_t i) { return i >= s.size() || s[i] != relevance::away; }; const bool near = theme::familyOf (from.id) == theme::familyOf (to.id);
    std::set<int> taken; for (size_t i = 0; i < from.params.size(); ++i)
    {
        const auto w = does (from.params[i]); if (w.isEmpty() || ! up (a, i) || (! near && w != "mix" && w != "tone")) continue;
        for (size_t k = 0; k < to.params.size(); ++k) if (up (b, k) && ! taken.contains ((int) k) && does (to.params[k]) == w && (to.params[k].unit == from.params[i].unit || w != "time")) { f.values[i] = (int) k; taken.insert ((int) k); break; }
    }
    f.controls = f.values; if (const int l = relevance::leading (from, set), n = relevance::leading (to, start); near && isPositiveAndBelow (l, (int) f.controls.size()) && n >= 0 && f.controls[(size_t) l] < 0) f.controls[(size_t) l] = n; return f;
}

Swap swapOf (const RigEditor& o, mr::BlockId id, const std::string& to)
{
    Swap s; s.block = id; s.to = to;
    s.cost = o.rig.edit ([id] (mr::Engine& e) { return e.costOfReplacing (id); });
    // What finds its place on the new effect is not lost.
    if (const auto *b = o.block (id), *none = (const mr::BlockState*) nullptr; b != none) if (const auto *was = o.def (b->effectId), *now = to.empty() ? nullptr : o.def (to); was != nullptr && now != nullptr)
    {
        std::vector<float> start; for (const auto& p : now->info.params) start.push_back (p.def); const auto f = followed (was->info, b->values, now->info, start); const auto finds = [&] (const std::vector<int>& to_, int i) { return isPositiveAndBelow (i, (int) to_.size()) && to_[(size_t) i] >= 0; };
        std::erase_if (s.cost.bindings, [&] (auto& x) { return finds (f.controls, x.param); }); s.cost.scenes = 0; for (const auto& scene : o.state.scenes) for (const auto& e : scene.entries) if (e.block == id && e.values.size() == b->values.size()) for (size_t i = 0; i < e.values.size(); ++i) if (e.values[i] != b->values[i] && ! finds (f.values, (int) i)) { ++s.cost.scenes; break; }
    }
    const auto cab = to.empty() || ! o.rig.withCab ? std::string() : cabinetFor (to);
    if (cab.empty() || o.def (cab) == nullptr) return s;
    s.cabinetTo = cab;
    // A file of the player's own stays.
    if (const auto* next = cabinetBehind (o.state.blocks, id); next != nullptr && next->effectId != cab && next->effectId != "cab.file-loader")
    {
        s.cabinet = next->id; const auto more = o.rig.edit ([next] (mr::Engine& e) { return e.costOfReplacing (next->id); });
        s.cost.bindings.insert (s.cost.bindings.end(), more.bindings.begin(), more.bindings.end()); s.cost.scenes = jmax (s.cost.scenes, more.scenes); if (s.cost.resource.empty()) s.cost.resource = more.resource;
    }
    return s;
}

namespace words
{
String control (const mr::Binding& b)
{
    using S = mr::Binding::Source; const auto n = String (b.sourceIndex + 1);
    switch (b.source)
    {
        case S::macro:      return "Macro " + n;
        case S::midiCc:     return "CC " + String (b.sourceIndex);
        case S::expression: return "Pedal " + n;
        case S::footswitch: return "Switch " + n;
        case S::knob:       break;
    }
    return "Knob " + n;
}
String givenUp (const mr::ReplaceCost& c)
{
    StringArray all; for (const auto& b : c.bindings) all.addIfNotAlreadyThere (control (b));
    if (all.size() > 4) { const int more = all.size() - 3; all.removeRange (3, more); all.add (String (more) + " more controls"); }
    if (! c.resource.empty()) all.add ("its file");
    if (c.scenes > 0) all.add ("sound in " + String (c.scenes) + (c.scenes == 1 ? " scene" : " scenes"));
    return all.joinIntoString (", ");
}
String before (const RigEditor& o, const Swap& s)
{
    const auto name = [&o] (const std::string& id) { const auto* d = o.def (id); return d != nullptr ? fullName (d->info) : String ("this effect"); };
    const auto* b = o.block (s.block); if (b == nullptr) return {};
    if (s.to == b->effectId) return "This one is in the rig";
    String t = s.to.empty() ? "Click to replace " + name (b->effectId) : name (b->effectId) + String::fromUTF8 (" → ") + name (s.to);
    if (s.cabinet != 0) t << "\nCabinet changes to " << name (s.cabinetTo);
    if (const auto g = givenUp (s.cost); g.isNotEmpty()) t << "\nYou lose: " << g;
    return t;
}
String after (const mr::ReplaceCost& c, const String& old)
{
    const auto g = givenUp (c); return g.isEmpty() ? "Replaced " + old : "Replaced. Lost: " + g;      // short enough to stand above the rig
}
}
