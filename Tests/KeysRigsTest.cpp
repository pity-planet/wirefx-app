// Every preset for the instruments, those of songs included, is played, in each of its scenes, with a phrase that suits it: a bass line, chords,
// a lead... The first word of its tags says which.
//
//   KeysRigsTest                                    checks, prints failures only
//   KeysRigsTest --table [part of a name] [threads] what was measured, as tools/dev/preset-trims.js reads it, and the trims that would fit
//
// Loudness is measured and aimed at as in StarterRigsTest: -20 LUFS, the second scene 0.8 and the third 1.6 dB more.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/engine/Engine.h"
#include "AllRigs.h"
#include "KeysPhrases.h"

#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>

using namespace mr;

namespace
{
constexpr int kBlock = 128;
constexpr double kBefore = 0.4;                                   // seconds before the first key: nothing may sound
constexpr double kLongest = 30.0;                                 // seconds after the last key in which a rig has to fall silent
constexpr double kSilent = -70.0;                                 // dBFS
constexpr double kSettling = -50.0;                               // dBFS: a valve tremolo behind the keys of a song finds its bias in the first moment
constexpr double kLoud = -20.0, kSecond = 0.8, kThird = 1.6, kNear = 1.0;
constexpr double kPeak = -1.0;                                    // dBFS
constexpr double kBehind = -5.0;                                  // delays and reverbs together against the dry sound, dB; clouds are free

int failed = 0;
void fail (const std::string& rig, const char* what, double got) { ++failed; std::printf ("FAIL  %-44s %s (%.2f)\n", rig.c_str(), what, got); }

// A scene of a song may drown in its space; the two presets of an instrument have to show the instrument.
bool showsInstrument (const StarterRig& s) { return s.group == "Keys"; }

struct Result { double loud = -99, peak = -99, before = -99, wet = -99, silent = 99, bright = 0; bool finite = true; };
using Sound = std::array<std::vector<float>, 2>;

// until: seconds after the last key at which to stop at the latest; it stops when a second was silent
Sound render (const Registry& registry, const RigState& rig, int scene, const Phrase& p, int up, bool space, double until, double& ended, size_t& lastOff)
{
    Engine engine (registry); GlobalSettings globals; globals.limiter = false; engine.setGlobals (globals); engine.prepare (kRate, kBlock); engine.load (rig); if (scene > 0) engine.recallScene (scene);
    // Without space: every delay and reverb stays in the row, turned down. Some color what goes through them.
    if (! space) for (const auto& b : rig.blocks) if (b.effectId.starts_with ("delay.") || b.effectId.starts_with ("reverb."))
    {
        const auto& params = registry.find (b.effectId)->info.params; int amount = -1;
        for (const char* id : { "level", "wet", "mix" }) for (size_t i = 0; i < params.size(); ++i) if (params[i].id == id) amount = (int) i;
        if (amount >= 0) engine.setParameter (b.id, amount, params[(size_t) amount].min);
    }
    struct At { size_t at; NoteEvent e; }; std::vector<At> all; const double beat = 60.0 / rig.bpm; const int times = std::max (1, (int) std::ceil (4.5 / (p.beats * beat))); lastOff = 0;
    for (int k = 0; k < times; ++k) for (const auto& n : p.notes)
    {
        const double start = kBefore + (k * p.beats + n.at) * beat; NoteEvent e; e.note = (unsigned char) (n.key + up); e.value = n.hard; all.push_back ({ (size_t) (start * kRate), e });
        e.kind = NoteEvent::Kind::off; e.value = 0.5f; all.push_back ({ (size_t) ((start + n.length * beat) * kRate), e }); lastOff = std::max (lastOff, all.back().at);
    }
    std::stable_sort (all.begin(), all.end(), [] (const At& a, const At& b) { return a.at < b.at || (a.at == b.at && a.e.kind == NoteEvent::Kind::off && b.e.kind != NoteEvent::Kind::off); });
    const size_t total = lastOff + (size_t) (until * kRate); Sound out; std::vector<float> none (kBlock, 0.0f), send (kBlock); size_t next = 0, quietFrom = 0; ended = until; std::vector<NoteEvent> now;
    for (size_t at = 0; at + kBlock <= total; at += kBlock)
    {
        for (auto& o : out) o.resize (at + kBlock); now.clear(); for (; next < all.size() && all[next].at < at + kBlock; ++next) { auto e = all[next].e; e.offset = (int) (all[next].at - at); now.push_back (e); }
        const float* ins[] { none.data(), none.data(), none.data(), none.data(), none.data(), none.data() }; float* outs[] { &out[0][at], &out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; io.notes = now.data(); io.numNotes = (int) now.size(); engine.process (io);
        if (at % (kBlock * 40) == 0) engine.collectGarbage();
        double top = 0; for (size_t i = at; i < at + kBlock; ++i) top = std::max ({ top, (double) std::abs (out[0][i]), (double) std::abs (out[1][i]) });
        if (! (top < 1e6)) return out;
        if (top > dsp::dbToGain (kSilent) || at < lastOff) quietFrom = at + kBlock; else if (at > quietFrom + (size_t) kRate && at > lastOff + (size_t) (2.0 * kRate)) { ended = ((double) quietFrom - (double) lastOff) / kRate; break; }
    }
    return out;
}

Result play (const Registry& registry, const StarterRig& s, int scene)
{
    Result r; const std::string kind = s.tags.substr (0, s.tags.find (' ')); const auto p = phrase (kind); if (p.notes.empty()) return r;
    double ended = 0, skip = 0; size_t off = 0; const int up = s.tags.find (" high ") != std::string::npos ? 12 : 0;
    const auto x = render (registry, s.rig, scene, p, kind == "hold" ? up : 0, true, kLongest, ended, off);
    const size_t first = (size_t) (kBefore * kRate), last = std::min (x[0].size(), off + (size_t) (2.0 * kRate)); double peak = 0, before = 0, energy = 0, slope = 0;
    for (size_t i = 0; i < x[0].size(); ++i) for (const auto& side : x) { const double v = side[i]; r.finite = r.finite && std::isfinite (v); (i < first ? before : peak) = std::max (i < first ? before : peak, std::abs (v)); if (i > first && i < last) { energy += v * v; const double d = v - side[i - 1]; slope += d * d; } }
    if (! r.finite) return r;
    r.loud = Loudness (x, first, last).gated(); r.peak = 20.0 * std::log10 (peak + 1e-9); r.before = 20.0 * std::log10 (before + 1e-9); r.silent = ended; r.bright = std::sqrt (slope / (energy + 1e-20)) * kRate / (2.0 * dsp::kPi);
    // The same once more with delays and reverbs turned down. What of the sound is not in there is the space.
    const auto dry = render (registry, s.rig, scene, p, kind == "hold" ? up : 0, false, 0.0, skip, off); double xy = 0, xx = 0, wet = 0; const size_t n = std::min (x[0].size(), dry[0].size());
    for (size_t c = 0; c < 2; ++c) for (size_t i = first; i < n; ++i) { xy += (double) x[c][i] * dry[c][i]; xx += (double) dry[c][i] * dry[c][i]; }
    const double g = xx > 0 ? xy / xx : 0.0; for (size_t c = 0; c < 2; ++c) for (size_t i = first; i < n; ++i) { const double d = x[c][i] - g * dry[c][i]; wet += d * d; }
    r.wet = 10.0 * std::log10 (wet / (g * g * xx + 1e-20) + 1e-12); return r;
}
} // namespace

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "--table") == 0; const std::string part = argc > 2 ? argv[2] : "";
    Registry registry; registerAll (registry); std::vector<StarterRig> all;
    rigs::unknownId = [] (const char* rig, const char* effect, const char* param) { ++failed; std::printf ("FAIL  %-44s unknown: %s %s\n", rig, effect, param); };
    all = starterRigs (registry); std::erase_if (all, [] (auto& s) { return s.plays != Plays::keys; }); rigs::unknownId = nullptr;

    std::set<std::string> names; std::vector<std::pair<std::string, int>> each; int instruments = 0;
    for (const auto& d : registry.all()) if (d->info.instrument) { ++instruments; each.push_back ({ d->info.id, 0 }); }
    for (const auto& s : all)
    {
        if (! names.insert (s.name).second) fail (s.name, "name used twice", 0);
        size_t letters = 0; for (const char c : s.description) letters += ((unsigned char) c & 0xc0) != 0x80;
        if (letters > 46) fail (s.name, "description too long", (double) letters);
        if (phrase (s.tags.substr (0, s.tags.find (' '))).notes.empty()) fail (s.name, "the first tag is no way of playing", 0);
        std::set<std::pair<int, int>> cells; int macros = 0, scenes = 0;
        for (const auto& b : s.rig.blocks) { if (! cells.insert ({ b.cell.row, b.cell.column }).second || b.cell.column >= kColumns) fail (s.name, "two blocks in one cell, or none there: column", b.cell.column); if (s.group == "Keys") for (auto& e : each) e.second += e.first == b.effectId; }
        for (int i = 0; i < 3; ++i) { macros += std::any_of (s.rig.bindings.begin(), s.rig.bindings.end(), [&] (const Binding& b) { return b.source == Binding::Source::macro && b.sourceIndex == i; }); scenes += ! s.rig.scenes[(size_t) i].entries.empty() && ! s.rig.scenes[(size_t) i].name.empty(); }
        if (macros < 3) fail (s.name, "macros 1 to 3 bound", macros);
        if (scenes < 3) fail (s.name, "three scenes with a name", scenes);
        std::string why; if (! rigFromJson (toJson (s.rig), why)) fail (s.name, "cannot be saved and read", 0);
    }
    for (const auto& e : each) if (e.second != 2) fail (e.first, "two presets for each instrument", e.second);

    std::vector<std::array<Result, 3>> results (all.size()); std::atomic<size_t> next { 0 };
    const auto work = [&] { for (size_t i; (i = next++) < 3 * all.size();) if (all[i / 3].name.find (part) != std::string::npos || all[i / 3].group == part) results[i / 3][i % 3] = play (registry, all[i / 3], (int) (i % 3)); };
    std::vector<std::thread> crew; for (unsigned i = 0; i < (argc > 3 ? (unsigned) std::max (1, std::atoi (argv[3])) : std::clamp (std::thread::hardware_concurrency() / 4, 1u, 4u)); ++i) crew.emplace_back (work);
    for (auto& t : crew) t.join();

    if (table) std::puts ("group|name|scene|LUFS|peak|space against dry|silent after s|center Hz|trim that fits");
    const double want[] { kLoud, kLoud + kSecond, kLoud + kThird };
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (all[i].name.find (part) == std::string::npos && all[i].group != part) continue;
        for (size_t k = 0; k < 3; ++k)
        {
            const auto& r = results[i][k]; const auto name = all[i].name + ", " + all[i].rig.scenes[k].name;
            if (table) { std::printf ("%s|%s|%d|%.2f|%.1f|%.1f|%.1f|%.0f|%.1f\n", all[i].group.c_str(), all[i].name.c_str(), (int) k, r.loud, r.peak, r.wet, r.silent, r.bright, want[k] - r.loud - (k > 0 ? want[0] - results[i][0].loud : 0.0)); continue; }
            if (! r.finite) { fail (name, "not finite", 0); continue; }
            if (r.loud < -45.0) { fail (name, "does not sound, LUFS", r.loud); continue; }
            if (r.before > (showsInstrument (all[i]) ? kSilent : kSettling)) fail (name, "sounds before the first key, dBFS", r.before);
            if (r.silent >= kLongest) fail (name, "not silent after the last key, seconds", r.silent);
            if (std::abs (r.loud - want[k]) > kNear) fail (name, "loudness, LUFS", r.loud);
            if (r.peak > kPeak) fail (name, "peak, dBFS", r.peak);
            if (r.wet > kBehind && showsInstrument (all[i]) && (" " + all[i].tags + " ").find (" cloud ") == std::string::npos) fail (name, "delay and reverb against the dry sound, dB", r.wet);
        }
    }
    if (! table) std::printf ("%s: %d presets for %d instruments, %d failures\n", failed == 0 ? "PASS" : "FAIL", (int) all.size(), instruments, failed);
    return failed == 0 ? 0 : 1;
}
