// Presets as JSON.
//
//   * "format" rises only when the meaning of something stored changes. A preset
//     with a higher number is still opened: what this version does not know is
//     left out, and `error` says so although a rig is returned.
//   * An effect this version does not have is an ordinary block here, with its
//     values, file and place. Values beyond the parameters of a known effect are
//     kept as well, so nothing is lost by saving again.
//   * NaN cannot be written in JSON. It becomes null, and null reads as NaN: the
//     engine puts the default of the parameter in its place.

#include "Engine.h"
#include "DrumMachine.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace mr
{
namespace
{
using Json = nlohmann::ordered_json;    // keeps the order below, which reads better in a diff
constexpr int kFormat = 3;   // 2: volume knobs of the amps with a new travel; 3: Drive, Tone and Level of four overdrives with the tracks of the real ones, and one shifter in another order, see carryOver()

template <typename Enum> struct Word { Enum value; const char* text; };

constexpr Word<Band> kBands[] { { Band::full, "full" }, { Band::low, "low" }, { Band::high, "high" } };
constexpr Word<RowSource> kSources[] {
    { RowSource::none, "none" }, { RowSource::guitarStereo, "guitarStereo" }, { RowSource::guitarLeft, "guitarLeft" },
    { RowSource::guitarRight, "guitarRight" }, { RowSource::mic, "mic" }, { RowSource::aux, "aux" }, { RowSource::returnStereo, "returnStereo" } };
constexpr Word<RowSink> kSinks[] { { RowSink::none, "none" }, { RowSink::main, "main" }, { RowSink::send, "send" }, { RowSink::both, "both" } };
constexpr Word<Binding::Source> kControls[] {
    { Binding::Source::knob, "knob" }, { Binding::Source::footswitch, "footswitch" }, { Binding::Source::expression, "expression" },
    { Binding::Source::midiCc, "midiCc" }, { Binding::Source::macro, "macro" } };
constexpr Word<Binding::Target> kTargets[] {
    { Binding::Target::parameter, "parameter" }, { Binding::Target::enabled, "enabled" }, { Binding::Target::mix, "mix" },
    { Binding::Target::level, "level" }, { Binding::Target::scene, "scene" }, { Binding::Target::tempoTap, "tempoTap" },
    { Binding::Target::looper, "looper" }, { Binding::Target::drums, "drums" }, { Binding::Target::tuner, "tuner" }, { Binding::Target::keys, "keys" },
    { Binding::Target::preset, "preset" } };

template <typename Enum, size_t N>
const char* textOf (const Word<Enum> (&words)[N], Enum value)
{
    for (const auto& w : words) if (w.value == value) return w.text;
    return words[0].text;
}

// Writes 0.1f as 0.1 and not as 0.10000000149011612, and still reads back the
// same float. The library's own shortest form of a float does the work.
Json number (float v)
{
    if (! std::isfinite (v)) return nullptr;
    using FloatJson = nlohmann::basic_json<std::map, std::vector, std::string, bool, std::int64_t, std::uint64_t, float>;
    const double d = Json::parse (FloatJson (v).dump()).get<double>();
    return (float) d == v ? d : (double) v;
}

Json numbers (const std::vector<float>& values)
{
    Json out = Json::array();
    for (float v : values) out.push_back (number (v));
    return out;
}

// --- reading ---------------------------------------------------------------
struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };

// A JSON object together with its place in the file, for messages that help.
class Reader
{
public:
    Reader (const Json& j, std::string where, bool newer) : j_ (j), where_ (std::move (where)), newer_ (newer)
    {
        if (! j_.is_object()) fail ("is not an object");
    }

    [[noreturn]] void fail (const std::string& what) const { throw Bad (where_ + " " + what + "."); }
    bool newer() const noexcept { return newer_; }

    const Json* find (const char* key) const
    {
        const auto it = j_.find (key);
        return it == j_.end() ? nullptr : &*it;
    }

    void read (const char* key, bool& to) const
    {
        if (const Json* v = find (key)) { if (! v->is_boolean()) wrong (key, "true or false"); to = v->get<bool>(); }
    }
    void read (const char* key, std::string& to) const
    {
        if (const Json* v = find (key)) { if (! v->is_string()) wrong (key, "a text"); to = v->get<std::string>(); }
    }
    void read (const char* key, float& to, float lo, float hi) const
    {
        if (const Json* v = find (key)) { const float f = toFloat (key, *v); if (! std::isnan (f)) to = std::clamp (f, lo, hi); }
    }
    void read (const char* key, int& to) const
    {
        if (const Json* v = find (key)) to = (int) toInteger (key, *v, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
    }
    void readId (const char* key, BlockId& to) const
    {
        if (const Json* v = find (key)) to = (BlockId) toInteger (key, *v, 0, std::numeric_limits<BlockId>::max());
    }
    void read (const char* key, std::vector<float>& to) const
    {
        const Json* v = list (key);
        if (v == nullptr) return;
        to.clear();
        for (const auto& e : *v) to.push_back (toFloat (key, e));
    }
    // False when the word is unknown, which only a newer format may contain.
    template <typename Enum, size_t N>
    bool read (const char* key, const Word<Enum> (&words)[N], Enum& to) const
    {
        const Json* v = find (key);
        if (v == nullptr) return true;
        if (! v->is_string()) wrong (key, "a word");
        const auto& text = v->get_ref<const std::string&>();
        for (const auto& w : words) if (text == w.text) { to = w.value; return true; }
        if (! newer_) fail ("has an unknown \"" + std::string (key) + "\": \"" + text + "\"");
        return false;
    }
    const Json* list (const char* key) const
    {
        const Json* v = find (key);
        if (v != nullptr && ! v->is_array()) wrong (key, "a list");
        return v;
    }
    template <typename Fn>
    void each (const char* key, const char* what, Fn&& fn) const
    {
        const Json* v = list (key);
        if (v == nullptr) return;
        int number = 0;
        for (const auto& e : *v) { ++number; fn (Reader (e, std::string (what) + " " + std::to_string (number), newer_), number - 1); }
    }

private:
    [[noreturn]] void wrong (const char* key, const char* expected) const { fail ("needs " + std::string (expected) + " as \"" + key + "\""); }

    float toFloat (const char* key, const Json& v) const
    {
        if (v.is_null()) return std::numeric_limits<float>::quiet_NaN();
        if (! v.is_number()) wrong (key, "a number");
        const double d = v.get<double>();
        if (std::abs (d) > (double) std::numeric_limits<float>::max()) wrong (key, "a smaller number");
        return (float) d;
    }
    long long toInteger (const char* key, const Json& v, long long lo, long long hi) const
    {
        const bool whole = v.is_number_unsigned() ? v.get<std::uint64_t>() <= (std::uint64_t) std::numeric_limits<long long>::max() : v.is_number_integer();
        if (! whole) wrong (key, "a whole number");
        const long long n = v.get<long long>();
        if (n < lo || n > hi) wrong (key, "a whole number in range");
        return n;
    }

    const Json& j_;
    std::string where_;
    bool newer_;
};

bool onGrid (const Cell& c) noexcept { return c.row >= 0 && c.row < kRows && c.column >= 0 && c.column < kColumns; }

// Nothing for what only a newer version knows.
std::optional<Binding> readBinding (const Reader& r)
{
    Binding b;
    const bool knownSource = r.read ("source", kControls, b.source), knownTarget = r.read ("target", kTargets, b.target);
    r.read ("sourceIndex", b.sourceIndex);
    r.read ("midiChannel", b.midiChannel);
    r.readId ("block", b.block);
    r.read ("param", b.param);
    r.read ("from", b.from, 0.0f, 1.0f);
    r.read ("to", b.to, 0.0f, 1.0f);
    r.read ("latching", b.latching);
    return knownSource && knownTarget ? std::optional<Binding> (b) : std::nullopt;
}
Json jsonOf (const Binding& b)
{
    return { { "source", textOf (kControls, b.source) }, { "sourceIndex", b.sourceIndex }, { "midiChannel", b.midiChannel },
             { "target", textOf (kTargets, b.target) }, { "block", b.block }, { "param", b.param },
             { "from", number (b.from) }, { "to", number (b.to) }, { "latching", b.latching } };
}

// Pots that have the track of the real ones since format 3: the same place on the track is another number on the dial.
void carryOver (RigState& rig)
{
    const auto audio = [] (float v) { const float x = std::clamp (v / 10.0f, 0.0f, 1.0f); return 10.0f * (x < 0.5f ? 0.3f * x : 0.15f + 1.7f * (x - 0.5f)); };          // from an audio track to a straight one
    const auto back = [] (float y) { return y < 0.15f ? y / 0.3f : 0.5f + (y - 0.15f) / 1.7f; };
    const auto bent = [back] (float v) { const float y = std::clamp (v / 10.0f, 0.0f, 1.0f); return 10.0f * (y < 0.5f ? 0.5f * back (2.0f * y) : 1.0f - 0.5f * back (2.0f * (1.0f - y))); };   // from a straight one to an equaliser's
    for (auto& b : rig.blocks)
    {
        const auto each = [&] (size_t dial, const auto& change)
        {
            const auto turn = [&] (std::vector<float>& values) { if (dial < values.size() && std::isfinite (values[dial])) values[dial] = change (values[dial]); };
            turn (b.values); for (auto& s : rig.scenes) for (auto& e : s.entries) if (e.block == b.id) turn (e.values);
        };
        if (b.effectId == "drive.moss")                                      { each (1, bent); each (2, audio); }
        else if (b.effectId == "drive.tansy")                                each (2, audio);
        else if (b.effectId == "drive.maple" || b.effectId == "drive.rowan") each (0, audio);
        else if (b.effectId == "pitch.candy-spiral")
        {
            // Its dials stand in the order of the real one since then. kWhere: the place of a dial now, by its place before.
            static constexpr int kWhere[] { 1, 3, 0, 2, 5, 4 }; constexpr size_t n = std::size (kWhere);
            const auto place = [&] (std::vector<float>& values) { if (values.empty()) return; if (values.size() < n) values.resize (n, std::numeric_limits<float>::quiet_NaN()); const auto old = values; for (size_t i = 0; i < n; ++i) values[(size_t) kWhere[i]] = old[i]; };
            const auto name = [] (int& dial) { if (dial >= 0 && dial < (int) n) dial = kWhere[dial]; };
            place (b.values); for (auto& s : rig.scenes) for (auto& e : s.entries) if (e.block == b.id) place (e.values);
            for (auto& q : b.quickParams) name (q); for (auto& k : rig.bindings) if (k.target == Binding::Target::parameter && k.block == b.id) name (k.param);
        }
    }
}

RigState readRig (const Json& json, std::string& warning)
{
    const Reader top (json, "The preset", false);
    int format = 0;
    if (top.find ("format") == nullptr) top.fail ("has no \"format\" number, so it is not one of ours");
    top.read ("format", format);
    if (format < 1) top.fail ("has an invalid \"format\" number");
    const bool newer = format > kFormat;
    if (newer) warning = "The preset comes from a newer version (format " + std::to_string (format) + "). Settings this version does not know are left out.";

    const Reader in (json, "The preset", newer);
    RigState rig;
    in.read ("name", rig.name);
    if (const Json* v = in.find ("bpm"); v != nullptr && v->is_number()) rig.bpm = std::clamp (v->get<double>(), 20.0, 400.0);
    else if (v != nullptr && ! v->is_null()) in.fail ("needs a number as \"bpm\"");
    if (const Json* v = in.find ("levelDb"); v != nullptr && v->is_number()) rig.levelsDb.fill (std::clamp (v->get<float>(), -24.0f, 24.0f));       // as test14h wrote it
    if (const Json* v = in.find ("levelsDb"); v != nullptr && v->is_array()) for (size_t i = 0; i < rig.levelsDb.size() && i < v->size(); ++i) if ((*v)[i].is_number()) rig.levelsDb[i] = std::clamp ((*v)[i].get<float>(), -24.0f, 24.0f);
    if (const Json* v = in.find ("keysDb"); v != nullptr && v->is_array()) for (size_t i = 0; i < rig.keysDb.size() && i < v->size(); ++i) if ((*v)[i].is_number()) rig.keysDb[i] = std::clamp ((*v)[i].get<float>(), -40.0f, 40.0f);

    in.each ("rows", "Row", [&] (const Reader& r, int index)
    {
        if (index >= kRows) { if (newer) return; r.fail ("is one too many"); }
        RowState& row = rig.rows[(size_t) index];
        r.read ("source", kSources, row.source);
        r.read ("sink", kSinks, row.sink);
        r.read ("inputDb", row.inputDb, -96.0f, 24.0f);
        r.read ("outputDb", row.outputDb, -96.0f, 24.0f);
        r.read ("pan", row.pan, -1.0f, 1.0f);
        r.read ("mute", row.mute);
        r.read ("solo", row.solo);
    });

    in.each ("blocks", "Block", [&] (const Reader& r, int)
    {
        BlockState b;
        r.readId ("id", b.id);
        r.read ("effect", b.effectId);
        r.read ("row", b.cell.row);
        r.read ("column", b.cell.column);
        r.read ("enabled", b.enabled);
        r.read ("mix", b.mix, 0.0f, 1.0f);
        r.read ("levelDb", b.levelDb, -96.0f, 24.0f); r.read ("inputDb", b.inputDb, -24.0f, 12.0f); r.read ("dryStays", b.dryStays);
        r.read ("values", b.values);
        r.read ("resource", b.resource); r.read ("data", b.data);
        if (const Json* quick = r.list ("quickParams"))
            for (size_t i = 0; i < b.quickParams.size() && i < quick->size(); ++i)
            {
                if (! (*quick)[i].is_number_integer()) r.fail ("needs whole numbers as \"quickParams\"");
                b.quickParams[i] = std::clamp ((*quick)[i].get<int>(), -1, 9999);
            }
        b.trails = trailsByDefault (b.effectId);        // presets from before there was a choice
        r.read ("trails", b.trails); r.read ("pinned", b.pinned);
        r.read ("sidechainRow", b.sidechainRow);
        if (b.sidechainRow < 0 || b.sidechainRow >= kRows) b.sidechainRow = -1;
        if (const Json* keys = r.list ("keys"); keys != nullptr && keys->size() >= 4 && std::all_of (keys->begin(), keys->end(), [] (const Json& x) { return x.is_number_integer(); })) b.keys = KeyZone { (*keys)[0].get<int>(), (*keys)[1].get<int>(), (*keys)[2].get<int>(), (*keys)[3].get<int>() }.tidy();

        if (b.id == 0) r.fail ("has no \"id\"");
        if (b.effectId.empty()) r.fail ("has no \"effect\"");
        if (! onGrid (b.cell)) { if (newer) return; r.fail ("lies outside the grid"); }
        for (const auto& other : rig.blocks)
        {
            if (other.id == b.id) r.fail ("has the same \"id\" as another block");
            if (other.cell == b.cell) r.fail ("shares its cell with another block");
        }
        rig.blocks.push_back (std::move (b));
    });

    in.each ("links", "Link", [&] (const Reader& r, int)
    {
        Link l;
        r.read ("boundary", l.boundary);
        r.read ("from", l.fromRow);
        r.read ("to", l.toRow);
        r.read ("gainDb", l.gainDb, -96.0f, 24.0f);
        r.read ("pan", l.pan, -1.0f, 1.0f);
        r.read ("invert", l.invert);
        r.read ("band", kBands, l.band);
        r.read ("crossoverHz", l.crossoverHz, 20.0f, 20000.0f);
        if (l.boundary < 0 || l.boundary > kColumns || l.fromRow < 0 || l.fromRow >= kRows || l.toRow < 0 || l.toRow >= kRows)
        {
            if (newer) return;
            r.fail ("lies outside the grid");
        }
        for (const auto& other : rig.links)
            if (other.boundary == l.boundary && other.fromRow == l.fromRow && other.toRow == l.toRow) r.fail ("exists twice");
        rig.links.push_back (l);
    });

    in.each ("cuts", "Cut", [&] (const Reader& r, int)
    {
        int boundary = -1, row = -1;
        r.read ("boundary", boundary);
        r.read ("row", row);
        if (boundary >= 0 && boundary <= kColumns && row >= 0 && row < kRows) rig.cuts[(size_t) boundary][(size_t) row] = true;
        else if (! newer) r.fail ("lies outside the grid");
    });

    in.each ("scenes", "Scene", [&] (const Reader& r, int index)
    {
        if (index >= kNumScenes) { if (newer) return; r.fail ("is one too many"); }
        SceneState& scene = rig.scenes[(size_t) index];
        r.read ("name", scene.name);
        r.each ("entries", ("Scene " + std::to_string (index + 1) + ", entry").c_str(), [&] (const Reader& e, int)
        {
            SceneState::Entry entry { 0, true, {}, 1.0f, 0.0f };
            e.readId ("block", entry.block);
            e.read ("enabled", entry.enabled);
            e.read ("values", entry.values);
            e.read ("mix", entry.mix, 0.0f, 1.0f);
            e.read ("levelDb", entry.levelDb, -96.0f, 24.0f);
            if (entry.block == 0) e.fail ("names no block");
            scene.entries.push_back (std::move (entry));
        });
    });
    in.read ("activeScene", rig.activeScene);
    rig.activeScene = std::clamp (rig.activeScene, 0, kNumScenes - 1);

    in.each ("bindings", "Binding", [&] (const Reader& r, int)
    {
        if (const auto b = readBinding (r)) rig.bindings.push_back (*b);
    });
    if (format < 3) carryOver (rig);
    return rig;
}
} // namespace

void fillOldValues (RigState& rig, const Registry& registry)
{
    for (auto& b : rig.blocks)
    {
        const EffectDef* def = registry.find (b.effectId);
        if (def == nullptr) continue;
        const auto& params = def->info.params;
        const auto fill = [&] (std::vector<float>& values)
        {
            for (size_t i = 0; i < params.size(); ++i)
                if (i >= values.size()) values.push_back (valueInOldFiles (params[i])); else if (std::isnan (values[i])) values[i] = valueInOldFiles (params[i]);
        };
        fill (b.values);
        // A scene without any value of the effect says nothing about it, and recalling it changes nothing.
        for (auto& s : rig.scenes) for (auto& e : s.entries) if (e.block == b.id && ! e.values.empty()) fill (e.values);
    }
}

std::string toJson (const RigState& rig)
{
    Json out;
    out["format"] = kFormat;
    out["name"] = rig.name;
    out["bpm"] = rig.bpm;
    if (std::any_of (rig.levelsDb.begin(), rig.levelsDb.end(), [] (float x) { return x != 0.0f; })) { Json levels = Json::array(); for (const float x : rig.levelsDb) levels.push_back (number (x)); out["levelsDb"] = levels; }
    if (std::any_of (rig.keysDb.begin(), rig.keysDb.end(), [] (float x) { return x != 0.0f; })) { Json levels = Json::array(); for (const float x : rig.keysDb) levels.push_back (number (x)); out["keysDb"] = levels; }

    Json& rows = out["rows"] = Json::array();
    for (const auto& r : rig.rows)
        rows.push_back ({ { "source", textOf (kSources, r.source) }, { "sink", textOf (kSinks, r.sink) }, { "inputDb", number (r.inputDb) },
                          { "outputDb", number (r.outputDb) }, { "pan", number (r.pan) }, { "mute", r.mute }, { "solo", r.solo } });

    Json& blocks = out["blocks"] = Json::array();
    for (const auto& b : rig.blocks)
    {
        blocks.push_back ({ { "id", b.id }, { "effect", b.effectId }, { "row", b.cell.row }, { "column", b.cell.column }, { "enabled", b.enabled },
                            { "mix", number (b.mix) }, { "levelDb", number (b.levelDb) }, { "inputDb", number (b.inputDb) }, { "values", numbers (b.values) },
                            { "resource", b.resource }, { "quickParams", b.quickParams }, { "trails", b.trails }, { "sidechainRow", b.sidechainRow } });
        if (b.pinned) blocks.back()["pinned"] = true;
        if (b.dryStays) blocks.back()["dryStays"] = true;
        if (b.keys != KeyZone {}) blocks.back()["keys"] = { b.keys.low, b.keys.high, b.keys.shift, b.keys.channel };
        if (! b.data.empty()) blocks.back()["data"] = b.data;      // only where there is something: all other rigs are written as before
    }

    Json& links = out["links"] = Json::array();
    for (const auto& l : rig.links)
        links.push_back ({ { "boundary", l.boundary }, { "from", l.fromRow }, { "to", l.toRow }, { "gainDb", number (l.gainDb) }, { "pan", number (l.pan) },
                           { "invert", l.invert }, { "band", textOf (kBands, l.band) }, { "crossoverHz", number (l.crossoverHz) } });

    Json& cuts = out["cuts"] = Json::array();
    for (size_t c = 0; c < rig.cuts.size(); ++c)
        for (size_t r = 0; r < rig.cuts[c].size(); ++r)
            if (rig.cuts[c][r]) cuts.push_back ({ { "boundary", c }, { "row", r } });

    Json& scenes = out["scenes"] = Json::array();
    for (const auto& s : rig.scenes)
    {
        Json entries = Json::array();
        for (const auto& e : s.entries)
            entries.push_back ({ { "block", e.block }, { "enabled", e.enabled }, { "values", numbers (e.values) }, { "mix", number (e.mix) }, { "levelDb", number (e.levelDb) } });
        scenes.push_back ({ { "name", s.name }, { "entries", std::move (entries) } });
    }
    out["activeScene"] = rig.activeScene;

    Json& bindings = out["bindings"] = Json::array();
    for (const auto& b : rig.bindings) bindings.push_back (jsonOf (b));

    // A name with broken UTF-8 costs its broken characters, not the whole preset.
    return out.dump (2, ' ', false, Json::error_handler_t::replace);
}

std::optional<RigState> rigFromJson (const std::string& text, std::string& error)
{
    error.clear();
    try
    {
        return readRig (Json::parse (text), error);
    }
    catch (const Bad& e)             { error = e.what(); }
    catch (const Json::parse_error& e)
    {
        error = "The file is not a preset: damaged at character " + std::to_string (e.byte) + ".";
    }
    catch (const std::exception& e)  { error = std::string ("The preset could not be read: ") + e.what(); }
    return std::nullopt;
}

// --- pedals ----------------------------------------------------------------
std::string pedalsToJson (const std::vector<Binding>& pedals)
{
    Json out;
    out["format"] = 1;
    Json& all = out["pedals"] = Json::array();
    for (const auto& b : pedals) all.push_back (jsonOf (b));
    return out.dump (2, ' ', false, Json::error_handler_t::replace);
}

std::optional<std::vector<Binding>> pedalsFromJson (const std::string& text, std::string& error)
{
    error.clear();
    try
    {
        const Json json = Json::parse (text);
        int format = 0;
        Reader (json, "The list of pedals", false).read ("format", format);
        const Reader in (json, "The list of pedals", format > 1);
        if (format < 1 || in.list ("pedals") == nullptr) in.fail ("is not whole");
        std::vector<Binding> all;
        in.each ("pedals", "Pedal", [&] (const Reader& r, int) { if (const auto b = readBinding (r)) all.push_back (*b); });
        return all;
    }
    catch (const std::exception& e)  { error = e.what(); }
    return std::nullopt;
}

// --- drums -----------------------------------------------------------------
// Patterns are kept in their own text form (DrumPattern.h), parameters by their ids.
// The song and the selection name patterns by id: a later version may have more.
std::string Engine::drumsToJson()
{
    const DrumMachine& d = drums();
    Json out;
    out["drums"] = 1;
    out["kit"] = DrumMachine::kitInfo (d.selectedKit()).id;
    const auto idOf = [&] (int i) { return i >= 0 && i < d.numPatterns() ? d.patternId (i) : std::string(); };
    out["pattern"] = idOf (d.selectedPattern());
    out["patternNumber"] = d.selectedPattern() - d.numFactoryPatterns();    // of an own one, whose id may exist twice
    out["variation"] = d.variation();
    out["mode"] = (int) d.mode();
    out["clock"] = (int) d.clock();
    out["feel"] = (int) d.feel();
    out["bpm"] = d.tempo();
    out["countIn"] = d.countIn();
    out["intro"] = d.intro();
    out["ending"] = d.ending();
    out["autoFill"] = d.autoFill();
    out["crashAfterFill"] = d.crashAfterFill();
    out["switchAt"] = (int) d.switchAt();
    out["metronome"] = d.metronome();
    out["meter"] = drumMeterToText (d.metronomeMeter());
    out["songLoop"] = d.songLoop();

    Json& mix = out["mix"] = Json::object();
    for (int p = 0; p < (int) DrumParam::count; ++p) mix[DrumMachine::spec ((DrumParam) p).id] = number (d.get ((DrumParam) p));
    Json& sounds = out["sounds"] = Json::object();
    for (int s = 0; s < kNumDrumSounds; ++s)
        for (int p = 0; p < (int) DrumVoiceParam::count; ++p)
        {
            const ParamSpec& spec = DrumMachine::spec ((DrumVoiceParam) p);
            if (const float v = d.get (s, (DrumVoiceParam) p); v != spec.def) sounds[drumSoundId (s)][spec.id] = number (v);
        }
    Json& mutes = out["mutes"] = Json::array(); Json& solos = out["solos"] = Json::array();
    for (int t = 0; t < kDrumTracks; ++t) { if (d.muted (t)) mutes.push_back (t); if (d.soloed (t)) solos.push_back (t); }

    Json& song = out["song"] = Json::array();
    for (const auto& e : d.song())
        song.push_back ({ { "pattern", idOf (e.pattern) }, { "patternNumber", e.pattern - d.numFactoryPatterns() }, { "section", e.section }, { "bars", e.bars }, { "fill", e.fill } });

    Json& edited = out["edited"] = Json::array();
    const auto factory = factoryDrumPatterns();
    for (int i = 0; i < d.numFactoryPatterns() && i < (int) factory.size(); ++i)
        if (const DrumPattern p = d.pattern (i); ! (p == factory[(size_t) i])) edited.push_back (toText (p));
    Json& patterns = out["patterns"] = Json::array();
    for (int i = d.numFactoryPatterns(); i < d.numPatterns(); ++i) patterns.push_back (toText (d.pattern (i)));
    return out.dump (2, ' ', false, Json::error_handler_t::replace);
}

bool Engine::drumsFromJson (const std::string& text, std::string& error)
{
    error.clear();
    DrumMachine& d = drums();
    try
    {
        const Json json = Json::parse (text);
        const Reader in (json, "The drum setting", false);
        if (in.find ("drums") == nullptr) in.fail ("has no \"drums\" number, so it is not one of ours");

        // Everything is read before anything is changed.
        const auto readPatterns = [&] (const char* key)
        {
            std::vector<DrumPattern> found;
            if (const Json* list = in.list (key))
                for (const auto& e : *list)
                {
                    std::string why;
                    if (! e.is_string()) in.fail ("needs texts as \"" + std::string (key) + "\"");
                    auto p = drumPatternFromText (e.get<std::string>(), why);
                    if (! p) in.fail ("has a damaged pattern: " + why);
                    sanitise (*p);
                    found.push_back (std::move (*p));
                }
            return found;
        };
        const auto edited = readPatterns ("edited"), own = readPatterns ("patterns");

        std::string kit, pattern, meterText;
        int patternNumber = -1, variation = 0, mode = 0, clock = 0, feel = 1, countIn = d.countIn(), autoFill = d.autoFill(), switchAt = 0;
        bool intro = d.intro(), ending = d.ending(), crash = d.crashAfterFill(), metronome = d.metronome(), songLoop = d.songLoop();
        in.read ("kit", kit); in.read ("pattern", pattern); in.read ("meter", meterText);
        in.read ("patternNumber", patternNumber); in.read ("variation", variation); in.read ("mode", mode); in.read ("clock", clock); in.read ("feel", feel);
        in.read ("countIn", countIn); in.read ("autoFill", autoFill); in.read ("switchAt", switchAt);
        in.read ("intro", intro); in.read ("ending", ending); in.read ("crashAfterFill", crash); in.read ("metronome", metronome); in.read ("songLoop", songLoop);
        float bpm = (float) d.tempo();
        in.read ("bpm", bpm, 20.0f, 400.0f);

        std::vector<std::pair<int, float>> mix;
        if (const Json* v = in.find ("mix"))
        {
            const Reader r (*v, "The drum mix", false);
            for (int p = 0; p < (int) DrumParam::count; ++p)
            {
                const ParamSpec& s = DrumMachine::spec ((DrumParam) p);
                float value = s.def;
                r.read (s.id.c_str(), value, s.min, s.max);
                mix.push_back ({ p, value });
            }
        }
        std::array<std::array<float, (size_t) DrumVoiceParam::count>, kNumDrumSounds> voices {};
        const Json none = Json::object();
        const Json* sounds = in.find ("sounds");
        const Reader all (sounds != nullptr ? *sounds : none, "The drum sounds", false);
        for (int s = 0; s < kNumDrumSounds; ++s)
        {
            const Json* one = all.find (drumSoundId (s));
            const Reader r (one != nullptr ? *one : none, drumSoundName (s), false);
            for (int p = 0; p < (int) DrumVoiceParam::count; ++p)
            {
                const ParamSpec& spec = DrumMachine::spec ((DrumVoiceParam) p);
                float& value = voices[(size_t) s][(size_t) p] = spec.def;
                r.read (spec.id.c_str(), value, spec.min, spec.max);
            }
        }
        const auto readTracks = [&] (const char* key)
        {
            std::array<bool, kDrumTracks> on {};
            if (const Json* list = in.list (key))
                for (const auto& e : *list) if (e.is_number_integer()) if (const int t = e.get<int>(); t >= 0 && t < kDrumTracks) on[(size_t) t] = true;
            return on;
        };
        const auto mutes = readTracks ("mutes"), solos = readTracks ("solos");
        struct Part { std::string id; int number = -1; DrumSongEntry entry; };
        std::vector<Part> parts;
        in.each ("song", "Song part", [&] (const Reader& r, int)
        {
            Part p;
            r.read ("pattern", p.id); r.read ("patternNumber", p.number); r.read ("section", p.entry.section); r.read ("bars", p.entry.bars); r.read ("fill", p.entry.fill);
            p.entry.section = std::clamp (p.entry.section, 0, kNumDrumSections - 1);
            p.entry.bars = std::clamp (p.entry.bars, 0, 255);
            if ((int) parts.size() < DrumMachine::kMaxSongEntries) parts.push_back (std::move (p));
        });

        // From here on nothing can fail.
        while (d.numPatterns() > d.numFactoryPatterns() && d.removeLastPattern()) {}
        const auto factory = factoryDrumPatterns();
        for (int i = 0; i < d.numFactoryPatterns() && i < (int) factory.size(); ++i)
            if (! (d.pattern (i) == factory[(size_t) i])) d.restorePattern (i);
        for (const auto& p : edited) if (const int i = d.findPattern (p.id); i >= 0 && i < d.numFactoryPatterns()) d.setPattern (i, p);
        for (const auto& p : own) d.addPattern (p);

        const auto indexOf = [&] (int number, const std::string& id)
        {
            const int i = number >= 0 ? d.numFactoryPatterns() + number : d.findPattern (id);
            return i >= 0 && i < d.numPatterns() ? i : 0;
        };
        d.selectPattern (indexOf (patternNumber, pattern));
        d.setVariation (std::clamp (variation, 0, kDrumVariations - 1));
        if (const int k = DrumMachine::findKit (kit); k >= 0) d.selectKit (k);
        d.setMode ((DrumMachine::Mode) std::clamp (mode, 0, 2));
        d.setClock ((DrumMachine::Clock) std::clamp (clock, 0, 2));
        d.setFeel ((DrumMachine::Feel) std::clamp (feel, 0, 2));
        d.setTempo (bpm);
        d.setCountIn (std::clamp (countIn, 0, 4));
        d.setIntro (intro);
        d.setEnding (ending);
        d.setAutoFill (std::max (0, autoFill));
        d.setCrashAfterFill (crash);
        d.setSwitchAt ((DrumMachine::SwitchAt) std::clamp (switchAt, 0, 1));
        d.setMetronome (metronome);
        if (DrumMeter meter; drumMeterFromText (meterText, meter)) d.setMetronomeMeter (meter);
        d.setSongLoop (songLoop);
        for (const auto& [p, value] : mix) d.set ((DrumParam) p, value);
        for (int s = 0; s < kNumDrumSounds; ++s)
            for (int p = 0; p < (int) DrumVoiceParam::count; ++p) d.set (s, (DrumVoiceParam) p, voices[(size_t) s][(size_t) p]);
        for (int t = 0; t < kDrumTracks; ++t) { d.setMute (t, mutes[(size_t) t]); d.setSolo (t, solos[(size_t) t]); }
        std::vector<DrumSongEntry> song;
        for (auto& p : parts) { p.entry.pattern = indexOf (p.number, p.id); song.push_back (p.entry); }
        d.setSong (song);
        return true;
    }
    catch (const Bad& e)               { error = e.what(); }
    catch (const Json::parse_error& e) { error = "The drum setting is damaged at character " + std::to_string (e.byte) + "."; }
    catch (const std::exception& e)    { error = std::string ("The drum setting could not be read: ") + e.what(); }
    return false;
}
} // namespace mr
