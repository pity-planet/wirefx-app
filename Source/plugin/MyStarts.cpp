#include "MyStarts.h"
#include "PluginProcessor.h"
#include "Starts.h"

using namespace juce;

File MyStarts::folder() { return testFolder != File() ? testFolder : RigProcessor::presetFolder().getSiblingFile ("Sounds"); }
MyStarts MyStarts::of (const mr::EffectInfo& info)
{
    MyStarts r; const auto v = JSON::parse (folder().getChildFile (String (info.id) + ".json")); if (! v.isObject()) return r; r.first = v["first"].toString();
    if (const auto* o = v["firsts"].getDynamicObject()) for (const auto& p : o->getProperties()) r.firsts[p.name.toString()] = p.value.toString();
    if (const auto* list = v["sounds"].getArray()) for (const auto& e : *list)
    {
        MyStart m; m.name = e["name"].toString(); m.instrument = e["instrument"].toString(); m.levelDb = jlimit (-60.0f, 12.0f, (float) e["level"]); for (const auto& p : info.params) { const auto x = e["values"][Identifier (p.id)]; m.values.push_back (x.isVoid() ? mr::valueInOldFiles (p) : jlimit (p.min, p.max, (float) x)); } if (m.name.isNotEmpty()) r.all.push_back (std::move (m));
    }
    return r;
}
bool MyStarts::save (const mr::EffectInfo& info) const
{
    Array<var> list; for (const auto& m : all) { auto* o = new DynamicObject(); auto* v = new DynamicObject(); for (size_t i = 0; i < info.params.size() && i < m.values.size(); ++i) v->setProperty (Identifier (info.params[i].id), m.values[i]); o->setProperty ("name", m.name); if (m.instrument.isNotEmpty()) o->setProperty ("instrument", m.instrument); o->setProperty ("level", m.levelDb); o->setProperty ("values", var (v)); list.add (var (o)); }
    auto* o = new DynamicObject(); o->setProperty ("first", first); if (! firsts.empty()) { auto* f = new DynamicObject(); for (const auto& [who, name] : firsts) f->setProperty (Identifier (who), name); o->setProperty ("firsts", var (f)); }
    o->setProperty ("sounds", list); const var whole (o); if (! folder().createDirectory()) return false; TemporaryFile t (folder().getChildFile (String (info.id) + ".json")); return t.getFile().replaceWithText (JSON::toString (whole)) && t.overwriteTargetFileWithTemporary();
}

String MyStarts::firstFor (const String& instrument) const
{
    if (const auto i = firsts.find (instrument); i != firsts.end()) return i->second;
    if (first.isNotEmpty() || instrument.isNotEmpty()) return first;
    return firsts.size() == 1 ? firsts.begin()->second : String();      // nobody said what is playing, and there is only one choice
}
void MyStarts::choose (const String& instrument, const String& name)
{
    if (instrument.isEmpty()) { first = name; return; }
    if (name.isEmpty() && first.isEmpty()) firsts.erase (instrument); else firsts[instrument] = name;
}
const MyStart* MyStarts::find (const String& name, const String& instrument) const
{
    const MyStart* best = nullptr; int rank = 0;
    for (const auto& m : all) if (m.name == name) { const int r = m.instrument == instrument ? 3 : m.instrument.isEmpty() ? 2 : 1; if (r > rank) { best = &m; rank = r; } }
    return best;
}
void MyStarts::keep (MyStart m)
{
    std::erase_if (all, [&] (const MyStart& x) { return x.name == m.name && (x.instrument == m.instrument || x.instrument.isEmpty()); }); all.push_back (std::move (m));
}
void MyStarts::remove (const String& name, const String& instrument)
{
    std::erase_if (all, [&] (const MyStart& m) { return m.name == name && m.instrument == instrument; });
    const auto stands = [&] (const String& who) { return std::any_of (all.begin(), all.end(), [&] (const MyStart& m) { return m.name == name && (who.isEmpty() || m.instrument.isEmpty() || m.instrument == who); }); };
    if (first == name && ! stands ({})) first = {};
    std::erase_if (firsts, [&] (const auto& f) { return f.second == name && ! stands (f.first); });
}

bool MyStarts::begin (const mr::Registry& registry, const mr::EffectInfo& info, const String& instrument, std::vector<float>& values, float& levelDb)
{
    const auto mine = of (info); const auto name = mine.firstFor (instrument); if (name == "Default") return false;
    if (const auto* m = name.isNotEmpty() ? mine.find (name, instrument) : nullptr) { values = m->values; levelDb = m->levelDb; return true; }
    const auto list = startsFor (info.id); const Start* best = nullptr;      // the recommended one comes first
    if (name.isNotEmpty()) for (const auto* s : list) if (best == nullptr && name == String::fromUTF8 (s->name)) best = s;
    for (const auto* s : list) if (best == nullptr && instrument == s->instrument) best = s;
    if (best == nullptr && ! list.empty() && list.front()->first) best = list.front();
    std::string why; if (best == nullptr || ! startValues (registry, *best, values, why)) return false;
    levelDb = best->levelDb; return true;
}
String MyStarts::instrumentOf (const mr::RigState& rig, mr::BlockId id, bool playsNotes, mr::SourceKind kind)
{
    if (playsNotes) return "keys";
    int row = -1, column = 0; for (const auto& b : rig.blocks) if (b.id == id) { row = b.cell.row; column = b.cell.column; }
    for (int steps = 0; row >= 0 && steps < mr::kRows; ++steps)      // a row without an input lives on what another row sends into it
    {
        const auto source = rig.rows[(size_t) row].source; if (source == mr::RowSource::mic) return "voice"; if (source != mr::RowSource::none) break;
        int from = -1; for (const auto& l : rig.links) if (l.toRow == row && l.fromRow != row && l.boundary <= column) { from = l.fromRow; column = l.boundary; break; } row = from;
    }
    return kind == mr::SourceKind::guitar ? "guitar" : kind == mr::SourceKind::bass ? "bass" : kind == mr::SourceKind::microphone ? "voice" : "";
}
