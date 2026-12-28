#include "Relevance.h"
#include "Reaction.h"

using namespace juce;

namespace
{
struct Row { const char* id; const char* gate; int value; const char* asleep; };
const Row rows[] {
#include "../RelevanceTable.inc"
    { "", "", 0, "" } };
struct Rule { int gate; int value; bool channel; std::vector<int> asleep; };

const std::multimap<std::string, const Row*>& byId() { static const auto all = [] { std::multimap<std::string, const Row*> m; for (const auto& r : rows) if (*r.id != 0) m.insert ({ r.id, &r }); return m; }(); return all; }

// The rules of one effect, by the places of its parameters. A card may have one more than its tile, so the number of them counts.
const std::vector<Rule>& rulesOf (const std::string& id, const std::vector<mr::ParamSpec>& ps)
{
    static std::map<std::pair<std::string, size_t>, std::vector<Rule>> kept; const auto key = std::make_pair (id, ps.size()); if (const auto i = kept.find (key); i != kept.end()) return i->second; auto& r = kept[key];
    const auto place = [&] (const String& name) { for (size_t k = 0; k < ps.size(); ++k) if (name == String (ps[k].id)) return (int) k; return -1; };
    for (auto [i, end] = byId().equal_range (id); i != end; ++i)
    {
        const auto& row = *i->second; Rule rule { place (row.gate), row.value, false, {} }; if (rule.gate < 0) continue; { const auto& g = ps[(size_t) rule.gate]; const int at = rule.value - roundToInt (g.min); const auto says = isPositiveAndBelow (at, (int) g.choices.size()) ? String (g.choices[(size_t) at]) : String(); rule.channel = g.unit == mr::Unit::choice && ! says.equalsIgnoreCase ("off") && ! says.equalsIgnoreCase ("none"); }
        for (const auto& w : StringArray::fromTokens (row.asleep, " ", "")) if (const int k = place (w); k >= 0) rule.asleep.push_back (k); r.push_back (std::move (rule));
    }
    return r;
}
}

bool relevance::knows (const std::string& id) { return byId().find (id) != byId().end(); }
std::vector<uint8> relevance::of (const std::string& id, const std::vector<mr::ParamSpec>& ps, const float* values)
{
    std::vector<uint8> s (ps.size(), awake); for (const auto& r : rulesOf (id, ps)) if (roundToInt (values[r.gate]) == r.value) for (const int k : r.asleep) s[(size_t) k] = jmax (s[(size_t) k], (uint8) (r.channel && ! ps[(size_t) k].tempoSync ? away : quiet));      // a time that follows the beat rests, and stays in sight
    // A card without a single dial would say nothing.
    bool any = false, left = false; for (size_t k = 0; k < s.size(); ++k) if (device::isDial (ps[k])) { any = true; left = left || s[k] != away; } if (any && ! left) for (auto& x : s) if (x == away) x = quiet; return s;
}
int relevance::leading (const std::string& id, const std::vector<mr::ParamSpec>& ps, const float* values, int usual)
{
    if (! isPositiveAndBelow (usual, (int) ps.size()) || ! knows (id)) return usual; const auto s = of (id, ps, values); if (s[(size_t) usual] != away) return usual;
    // The same dial of the channel that plays: by the last word of its name, then by what drives, then the first one that is awake.
    const auto may = [&] (size_t k) { return s[k] != away && device::isDial (ps[k]); }; const auto word = [] (const std::string& n) { return String::fromUTF8 (n.c_str()).upToFirstOccurrenceOf (" (", false, false).fromLastOccurrenceOf (" ", false, false).toLowerCase(); }; const auto wanted = word (ps[(size_t) usual].name);
    for (size_t k = 0; k < ps.size(); ++k) if (may (k) && word (ps[k].name) == wanted) return (int) k;
    for (const char* w : { "gain", "drive", "volume", "time", "decay", "rate" }) for (size_t k = 0; k < ps.size(); ++k) if (may (k) && String::fromUTF8 (ps[k].name.c_str()).containsIgnoreCase (w)) return (int) k;
    for (size_t k = 0; k < ps.size(); ++k) if (may (k)) return (int) k; return usual;
}
int relevance::channelOf (const std::string& id, const std::vector<mr::ParamSpec>& ps)
{
    static std::map<std::pair<std::string, size_t>, int> kept; const auto key = std::make_pair (id, ps.size()); if (const auto i = kept.find (key); i != kept.end()) return i->second; int& found = kept[key]; found = -1;
    const auto few = [&] (size_t k) { return ps[k].unit == mr::Unit::choice && ps[k].choices.size() >= 2 && ps[k].choices.size() <= 6; }; const auto family = theme::familyOf (id);
    if (family == "amp" || family == "drive" || family == "fuzz") for (size_t k = 0; k < ps.size(); ++k) if (few (k) && (ps[k].id == "channel" || ps[k].id == "channels")) return found = (int) k;
    // Elsewhere: what puts at least two dials away, and whose words say by themselves what they are. Off is no channel, nor is a number.
    const auto says = [&] (size_t k) { for (const auto& c : ps[k].choices) { const auto w = device::text (c); if (w.length() < 3 || CharacterFunctions::isDigit (w[0]) || w.equalsIgnoreCase ("off") || w.containsIgnoreCase ("bypass") || w.containsIgnoreCase ("mute")) return false; } return true; };
    for (const auto& r : rulesOf (id, ps)) if (r.channel && few ((size_t) r.gate) && std::count_if (r.asleep.begin(), r.asleep.end(), [&] (int k) { return device::isDial (ps[(size_t) k]) && ! ps[(size_t) k].tempoSync; }) >= 2 && says ((size_t) r.gate)) return found = r.gate;
    return found;
}
bool relevance::ofChannel (const std::string& id, const std::vector<mr::ParamSpec>& ps, int channel, int param) { for (const auto& r : rulesOf (id, ps)) if (r.gate == channel && std::find (r.asleep.begin(), r.asleep.end(), param) != r.asleep.end()) return true; return false; }
int relevance::leading (const mr::EffectInfo& info, const std::vector<float>& values) { const int usual = device::Reaction::readsOf (info).main; return values.size() < info.params.size() ? usual : leading (info.id, info.params, values.data(), usual); }
