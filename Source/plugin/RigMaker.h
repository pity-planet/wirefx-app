#pragma once
// How the starter rigs are written: StarterRigs.cpp, ArtistRigs.cpp and AmbientRigs.cpp.
//
// Every rig is described by block ids and parameter ids, not by positions, so a
// block that gains a parameter keeps its rigs. What the registry does not have
// is left out: Make::add() then returns 0, and 0 is ignored everywhere.
//
// Rows    0 the instrument, 1 and 2 its parallel paths, 3 the voice, 4 its effects.
// Scenes  0 verse, 1 chorus, 2 solo. The blocks themselves are set as in scene 0.
// Trim    in dB: the whole rig, then what the second and the third scene get on top.
//         They bring the rigs to one loudness: StarterRigsTest --table proposes them.

#include "StarterRigs.h"
#include "Place.h"
#include "Touch.h"
#include "../dsp/effects/amp/Model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

void artistRigs  (const mr::Registry&, std::vector<StarterRig>&);
void ambientRigs (const mr::Registry&, std::vector<StarterRig>&);
void slowdiveRigs (const mr::Registry&, std::vector<StarterRig>&);
void songRigs    (const mr::Registry&, std::vector<StarterRig>&);
void jrockRigs   (const mr::Registry&, std::vector<StarterRig>&);
void bassRigs    (const mr::Registry&, std::vector<StarterRig>&);
void keysRigs    (const mr::Registry&, std::vector<StarterRig>&);
void demoRigs    (const mr::Registry&, std::vector<StarterRig>&);
void radioheadSongs (const mr::Registry&, std::vector<StarterRig>&);
void macDeMarcoSongs (const mr::Registry&, std::vector<StarterRig>&);
void kingKruleSongs (const mr::Registry&, std::vector<StarterRig>&);
void johnMayerSongs (const mr::Registry&, std::vector<StarterRig>&);
void hyukohSongs (const mr::Registry&, std::vector<StarterRig>&);
void menITrustSongs (const mr::Registry&, std::vector<StarterRig>&);
void parasolSongs (const mr::Registry&, std::vector<StarterRig>&);
void hendrixVaughanSongs (const mr::Registry&, std::vector<StarterRig>&);
void nirvanaStrokesSongs (const mr::Registry&, std::vector<StarterRig>&);
void arcticSilicaSongs (const mr::Registry&, std::vector<StarterRig>&);
void templateRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace rigs
{
using namespace mr;
struct Set { const char* id; float value; };
using Sets = std::vector<Set>;

struct Change { BlockId block = 0; int enabled = -1; Sets sets {}; float levelDb = 1000.0f; };
inline Change on  (BlockId b, Sets s = {}) { return { b, 1, std::move (s) }; }
inline Change off (BlockId b)              { return { b, 0 }; }
inline Change set (BlockId b, Sets s)      { return { b, -1, std::move (s) }; }
inline Change lift (BlockId b, float db)   { return { b, -1, {}, db }; }

// Positions in the list of note values that the delays and modulations share.
constexpr float k16 = 4, k8T = 5, k16D = 6, k8 = 7, k4T = 8, k8D = 9, k4 = 10, k4D = 12, k2 = 13, k1 = 16;

struct Trim { float all = 0.0f, second = 0.0f, third = 0.0f; };

// Ids that the registry does not have. The test sets it; in the app it stays empty.
inline void (*unknownId) (const char* rig, const char* effect, const char* param) = nullptr;

class Make
{
public:
    Make (const Registry& registry, const char* group, const char* name, const char* description, double bpm, Trim trimDb)
        : reg (registry), trim (trimDb)
    {
        out.group = group;
        out.name = name;
        out.description = description;
        out.rig.name = name;
        out.rig.bpm = bpm;
        const std::string g (group); pads = g != "Shoegaze" && g != "Keys" && out.name != "Glide and Blur";
        out.plays = g.starts_with ("Bass") || g == "Famous Bass" ? Plays::bass : g == "Vocal" || g == "Instrument + Vocal" ? Plays::voice : g == "Keys" ? Plays::keys : Plays::guitar;
    }
    // For a preset whose group does not say it: the bass or the keys of a song. ways: see StarterRigs.h.
    void plays (Plays p, const char* ways = "") { out.plays = p; out.ways = ways; }

    void row (int r, RowSource source, float db = 0.0f, float pan = 0.0f)
    {
        out.rig.rows[(size_t) r] = { source, RowSink::main, 0.0f, db + trim.all, pan, false, false };
    }
    void tags (const char* words)          { out.tags = words; }
    void instrument (float db = 0.0f, float pan = 0.0f)  { row (0, RowSource::guitarLeft, db, pan); }
    void voice (int r, float db = 0.0f)    { row (r, RowSource::mic, db); }
    void path (int r, float db = 0.0f, float pan = 0.0f) { row (r, RowSource::none, db, pan); }

    BlockId add (int r, int column, const char* id, const Sets& sets = {}, bool enabled = true, float levelDb = 0.0f, float mix = 1.0f)
    {
        const EffectDef* def = reg.find (id);
        if (def == nullptr)
        {
            if (unknownId != nullptr) unknownId (out.name.c_str(), id, "");
            return 0;
        }
        BlockState b;
        b.id = next++;
        b.effectId = id;
        b.cell = { r, column };
        b.enabled = enabled;
        b.mix = mix;
        b.levelDb = levelDb; if (pads) b.inputDb = def->info.inputDb;
        b.trails = trailsByDefault (b.effectId);   // echoes ring on when a scene switches them off
        for (const auto& p : def->info.params) b.values.push_back (std::isnan (p.before) ? p.def : p.before);
        apply (b.effectId, b.values, sets); if (pads) steady (b.effectId, b.values, sets);
        for (size_t i = 0; i < b.quickParams.size(); ++i)
            if (i >= b.values.size()) b.quickParams[i] = -1;
        out.rig.blocks.push_back (b);
        return b.id;
    }
    // An instrument that MIDI, the screen or the computer's keys play: first in a row without an input.
    BlockId synth (const char* id, float db, const Sets& sets) { pads = false; path (0); plays (Plays::keys); return add (0, 0, id, sets, true, db); }      // keys do not come from a string: their amps were set for them
    // The part of the keys in a preset for a guitar, a bass or a voice: the instrument stands first in row r, which has no
    // input, and behind all other blocks, so that those keep their ids. own: the level of the instrument, then what the second
    // and the third scene get on top. The trims of the preset were measured with the strings and do not hold in this row.
    // dry: the level of the row where it leaves the rig. What its links send into a room of the preset does not follow it.
    BlockId keys (int r, const char* id, Trim own, const Sets& sets, float dry = 0.0f)
    {
        out.rig.rows[(size_t) r] = { RowSource::none, RowSink::main, 0.0f, dry, 0.0f, false, false };
        keysRow = r; keysTrim = own; return add (r, 0, id, sets, true, own.all);
    }
    BlockId spare (int r, int column, const char* id, const Sets& sets = {}) { return add (r, column, id, sets, false); }

    // Boundary c lies in front of column c.
    void link (int boundary, int from, int to, float db = 0.0f, Band band = Band::full, float hz = 250.0f, float pan = 0.0f)
    {
        Link l;
        l.boundary = boundary; l.fromRow = from; l.toRow = to;
        l.gainDb = db; l.band = band; l.crossoverHz = hz; l.pan = pan;
        out.rig.links.push_back (l);
    }
    void cut (int boundary, int r) { out.rig.cuts[(size_t) boundary][(size_t) r] = true; }

    // The row keeps what lies under the crossover, the other row gets the rest.
    void split (int boundary, int lowRow, int highRow, float hz)
    {
        cut (boundary, lowRow);
        link (boundary, lowRow, lowRow, 0.0f, Band::low, hz);
        link (boundary, lowRow, highRow, 0.0f, Band::high, hz);
    }

    void scene (int index, const char* name, const std::vector<Change>& changes = {})
    {
        SceneState s;
        s.name = name;
        for (const auto& b : out.rig.blocks)
        {
            SceneState::Entry e { b.id, b.enabled, b.values, b.mix, b.levelDb };
            for (const auto& c : changes)
                if (c.block == b.id)
                {
                    if (c.enabled >= 0) e.enabled = c.enabled == 1;
                    if (c.levelDb < 999.0f) e.levelDb = c.levelDb;
                    apply (b.effectId, e.values, c.sets);
                }
            s.entries.push_back (std::move (e));
        }
        balance (s, index);
        out.rig.scenes[(size_t) index] = std::move (s);
    }

    void song (const std::vector<Change>& chorus, const std::vector<Change>& solo) { song ("Verse", "Chorus", chorus, "Solo", solo); }
    void song (const char* first, const char* second, const std::vector<Change>& two, const char* third, const std::vector<Change>& three)
    {
        scene (0, first);
        scene (1, second, two);
        scene (2, third, three);
    }

    // Macro 1 to 6 moves a parameter between two values; without them over its whole travel.
    void macro (int number, BlockId block, const char* param)                     { bind (Binding::Source::macro, number - 1, block, param, nullptr); }
    void macro (int number, BlockId block, const char* param, float a, float b)   { const float ends[] { a, b }; bind (Binding::Source::macro, number - 1, block, param, ends); }
    // The same for a block that has no name here: the first of this effect.
    void macro (int number, const char* effect, const char* param)                    { macro (number, first (effect), param); }
    void macro (int number, const char* effect, const char* param, float a, float b)  { macro (number, first (effect), param, a, b); }
    // The expression pedal: wahs, bends.
    void pedal (BlockId block, const char* param)                                 { bind (Binding::Source::expression, 0, block, param, nullptr); }
    void pedal (BlockId block, const char* param, float a, float b)               { const float ends[] { a, b }; bind (Binding::Source::expression, 0, block, param, ends); }
    // Footswitch 1 to 3: a press goes from one value to the other, or stays there only for as long as it is held.
    void foot (int number, BlockId block, const char* param, float a, float b, bool held = false) { const float ends[] { a, b }; bind (Binding::Source::footswitch, number - 1, block, param, ends); if (! out.rig.bindings.empty()) out.rig.bindings.back().latching = ! held; }

    StarterRig done() { if (out.plays == Plays::guitar && pads) place (out.rig, reg, next); touch (out.rig, out.name, reg); return std::move (out); }

private:
    // The leveler that presses little makes a string up to 11 dB louder, and the amp behind it does not know a clean sound any more: it
    // gives back what it adds, unless the preset says how loud it is to be. Measured at -12 dBFS for every step of its dial.
    void steady (const std::string& id, std::vector<float>& values, const Sets& sets) const
    {
        if (id != "dynamics.optical-leveler" || std::any_of (sets.begin(), sets.end(), [] (const Set& s) { return std::string (s.id) == "gain" || std::string (s.id) == "level"; })) return;
        const auto& ps = reg.find (id)->info.params; float press = 4.0f; for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == "peakReduction") press = values[i];
        constexpr float adds[] { 11.8f, 10.8f, 7.2f, 4.9f, 3.1f, 0.2f, -2.8f }; const float at = std::clamp (press, 0.0f, 5.99f); const int k = (int) at; const float boost = adds[k] + (at - (float) k) * (adds[k + 1] - adds[k]);
        for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == "level") values[i] = std::clamp (-boost, ps[i].min, ps[i].max);
    }
    BlockId first (const char* effect) const { for (const auto& b : out.rig.blocks) if (b.effectId == effect) return b.id; return 0; }
    void bind (Binding::Source source, int index, BlockId block, const char* param, const float* ends)
    {
        for (const auto& b : out.rig.blocks)
            if (b.id == block)
            {
                const auto& params = reg.find (b.effectId)->info.params;
                for (size_t i = 0; i < params.size(); ++i)
                    if (params[i].id == param)
                    {
                        Binding x;
                        x.source = source; x.sourceIndex = index; x.block = block; x.param = (int) i;
                        if (ends != nullptr) { x.from = travel (params[i], ends[0]); x.to = travel (params[i], ends[1]); }
                        out.rig.bindings.push_back (x);
                        return;
                    }
                if (unknownId != nullptr) unknownId (out.name.c_str(), b.effectId.c_str(), param);
            }
    }
    // Where a value lies along the knob, as the engine counts it.
    static float travel (const ParamSpec& s, float value)
    {
        if (! (s.max > s.min)) return 0.0f;
        const float x = std::clamp ((value - s.min) / (s.max - s.min), 0.0f, 1.0f);
        return s.skew == 1.0f || s.skew <= 0.0f ? x : std::pow (x, s.skew);
    }

    // The last block of every row that sounds in this scene carries the scene's trim.
    void balance (SceneState& s, int index) const
    {
        for (int r = 0; r < kRows; ++r)
        {
            const Trim& t = r == keysRow ? keysTrim : trim; const float db = index == 1 ? t.second : index == 2 ? t.third : 0.0f; if (db == 0.0f) continue;
            SceneState::Entry* last = nullptr; int column = -1;
            for (size_t i = 0; i < s.entries.size(); ++i)
                if (const auto& b = out.rig.blocks[i]; b.cell.row == r && s.entries[i].enabled && b.cell.column > column) { last = &s.entries[i]; column = b.cell.column; }
            if (last != nullptr) last->levelDb += db;
        }
    }

    void apply (const std::string& effect, std::vector<float>& values, const Sets& sets) const
    {
        const EffectDef* def = reg.find (effect);
        if (def == nullptr) return;
        const auto& params = def->info.params;
        for (const auto& s : sets)
        {
            bool found = false;
            for (size_t i = 0; i < params.size() && i < values.size(); ++i)
                if (params[i].id == s.id) { values[i] = std::clamp (amp::knobFor (effect, s.id, s.value), params[i].min, params[i].max); found = true; }
            if (! found && unknownId != nullptr) unknownId (out.name.c_str(), effect.c_str(), s.id);
        }
    }

    const Registry& reg;
    Trim trim, keysTrim;
    int keysRow = -1;
    StarterRig out;
    BlockId next = 1;
    bool pads = true;            // amplifiers and drives see the volts that a new one sees; the presets whose sound was approved as it is do not have it
};
} // namespace rigs
