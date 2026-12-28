// Presets for a guitar or a bass that hold an instrument as well, because the song or the sound they are named after has
// one: the organ, the piano, the pad. Each is played here by keys alone, in each of its scenes, as loud as the app plays it.
//
//   KeysInSongsTest                                    checks, prints failures only
//   KeysInSongsTest --table [part of a name] [threads] what was measured; load: percent of a core, all of the preset, played by keys
//
// Checked: the instrument stands first in a row without an input and behind all other blocks; nothing sounds before the
// first key, something does within a second of it, nothing does for good; every scene is as loud with keys as with strings;
// and as long as no key is pressed the strings sound, sample for sample, as if the instrument were not there. So what
// Source/plugin/Loudness.cpp knows of these presets stays true.
#include "bench/Signals.h"

#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/engine/Engine.h"
#include "AllRigs.h"
#include "KeysPhrases.h"
#include "../Source/plugin/Loudness.cpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

using namespace mr;

namespace
{
// What the hands play in each of them.
struct Hands { const char* preset; const char* phrase; };
constexpr Hands kHands[] {
    { "Spanish Air", "pad" }, { "Erik's Song", "pad" }, { "Sing", "ostinato" }, { "Falling Ashes", "chords" }, { "shanty", "pad" }, { "prayer remembered", "pad" }, { "andalucia plays", "pad" }, { "chained to a cloud", "arpeggio" },
    { "Karma Police", "chords" }, { "Fake Plastic Trees", "pad" }, { "(Nice Dream)", "pad" }, { "Exit Music (For a Film)", "pad" }, { "How to Disappear Completely", "lead" }, { "The National Anthem", "lead" }, { "Reckoner", "pad" }, { "Faust Arp", "chords" }, { "Myxomatosis", "riff" }, { "Lotus Flower", "bass" },
    { "EVERYTHING", "pad" }, { "Lovesong", "chords" }, { "Toumei Ningen", "chords" }, { "Sparkle (movie ver.)", "arpeggio" },
    { "Night Organ", "pad" }, { "Strings Without Players", "pad" }, { "Satellite Garden", "pad" }, { "Guitar as Synth", "chords" },
    { "Cellar Octave", "bass" }, { "Rubber Mothership", "riff" }, { "Neon Upper Lip", "lead" },
};
constexpr int kBlock = 128;
constexpr double kBefore = 0.4, kStrings = 3.0;                   // seconds before the first key; seconds of strings
constexpr double kLongest = 45.0;                                 // seconds after the last key: a cloud of these may hang for half a minute
constexpr double kSilent = -65.0, kHeard = -45.0;                 // dBFS: the amps of the strings hum at -70 by themselves
constexpr double kSettling = -45.0;                               // dBFS: what an amp of the strings does in its first moment, with keys or without
constexpr double kWant[] { -20.0, -19.2, -18.4 }, kNear = 2.0;    // LUFS, as StarterRigsTest wants it from the strings; dB
constexpr double kPeak = -0.3;                                    // dBFS

int failed = 0;
void fail (const std::string& rig, const char* what, double got) { ++failed; std::printf ("FAIL  %-44s %s (%.2f)\n", rig.c_str(), what, got); }
bool playsNotes (const Registry& r, const BlockState& b) { return r.find (b.effectId)->info.instrument; }
int keysRow (const Registry& r, const RigState& rig) { for (const auto& b : rig.blocks) if (playsNotes (r, b)) return b.cell.row; return -1; }

// The preset as it would be without the part for the keys.
RigState withoutKeys (RigState rig, int row)
{
    std::vector<BlockId> gone; for (const auto& b : rig.blocks) if (b.cell.row == row) gone.push_back (b.id);
    const auto is = [&] (BlockId id) { return std::find (gone.begin(), gone.end(), id) != gone.end(); };
    std::erase_if (rig.blocks, [&] (auto& b) { return is (b.id); }); std::erase_if (rig.links, [&] (auto& l) { return l.fromRow == row; }); std::erase_if (rig.bindings, [&] (auto& b) { return is (b.block); });
    for (auto& s : rig.scenes) std::erase_if (s.entries, [&] (auto& e) { return is (e.block); });
    rig.rows[(size_t) row] = {}; return rig;
}

struct Hand { size_t at; NoteEvent e; };
struct Take { std::array<std::vector<float>, 2> out; double load = 0; };
// Runs until the end, or from `listen` on until a second was silent.
Take run (const Registry& registry, const RigState& rig, int scene, float gain, const std::vector<float>& strings, const std::vector<Hand>& hands, size_t total, size_t listen)
{
    Engine engine (registry); GlobalSettings globals; globals.limiter = false; engine.setGlobals (globals); engine.setRigGain (gain); engine.prepare (kRate, kBlock); engine.load (rig); if (scene > 0) engine.recallScene (scene);
    Take t; std::vector<float> none (kBlock, 0.0f), play (kBlock), send (kBlock); std::vector<NoteEvent> now; size_t next = 0, quietFrom = 0;
    double spent = 0; int groups = 0; std::array<double, 64> quickest; quickest.fill (1.0);        // the quicker blocks count: others share the processor
    for (size_t at = 0; at + kBlock <= total; at += kBlock)
    {
        for (auto& o : t.out) o.resize (at + kBlock); now.clear(); for (; next < hands.size() && hands[next].at < at + kBlock; ++next) { auto e = hands[next].e; e.offset = (int) (hands[next].at - at); now.push_back (e); }
        for (size_t i = 0; i < (size_t) kBlock; ++i) play[i] = at + i < strings.size() ? strings[at + i] : 0.0f;
        const float* ins[] { play.data(), play.data(), none.data(), none.data(), none.data(), none.data() }; float* outs[] { &t.out[0][at], &t.out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; io.notes = now.data(); io.numNotes = (int) now.size();
        const auto start = std::chrono::steady_clock::now(); engine.process (io); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        if (at < listen) { const size_t k = at / kBlock % 64; quickest[k] = took; if (k == 63) { std::nth_element (quickest.begin(), quickest.begin() + 16, quickest.end()); spent += quickest[16]; ++groups; quickest.fill (1.0); } }
        if (at % (kBlock * 40) == 0) engine.collectGarbage();
        double top = 0; for (size_t i = at; i < at + kBlock; ++i) top = std::max ({ top, (double) std::abs (t.out[0][i]), (double) std::abs (t.out[1][i]) });
        if (! (top < 1e6)) break;
        if (top > dsp::dbToGain (kSilent) || at < listen) quietFrom = at + kBlock; else if (at > quietFrom + (size_t) kRate) break;
    }
    t.load = groups > 0 ? 100.0 * spent / groups / (kBlock / kRate) : 0.0; return t;
}

struct Result { double loud = -99, peak = -99, before = -99, first = 99, silent = 99, load = 0, bare = 0; bool finite = true, same = true; };
Result play (const Registry& registry, const StarterRig& s, int scene, const Phrase& p)
{
    Result r; const float gain = loudness::gainFor (s.name.c_str(), -12.0f, scene); std::vector<Hand> hands; const double beat = 60.0 / s.rig.bpm; const int times = std::max (1, (int) std::ceil (4.5 / (p.beats * beat))); size_t off = 0;
    for (int k = 0; k < times; ++k) for (const auto& n : p.notes)
    {
        const double start = kBefore + (k * p.beats + n.at) * beat; NoteEvent e; e.note = (unsigned char) n.key; e.value = n.hard; hands.push_back ({ (size_t) (start * kRate), e });
        e.kind = NoteEvent::Kind::off; e.value = 0.5f; hands.push_back ({ (size_t) ((start + n.length * beat) * kRate), e }); off = std::max (off, hands.back().at);
    }
    std::stable_sort (hands.begin(), hands.end(), [] (const Hand& a, const Hand& b) { return a.at < b.at || (a.at == b.at && a.e.kind == NoteEvent::Kind::off && b.e.kind != NoteEvent::Kind::off); });
    const auto t = run (registry, s.rig, scene, gain, {}, hands, off + (size_t) (kLongest * kRate), off); const size_t n = t.out[0].size(), first = (size_t) (kBefore * kRate); double peak = 0, before = 0; size_t last = 0;
    for (size_t i = 0; i < n; ++i) for (const auto& side : t.out)
    {
        const double v = std::abs (side[i]); r.finite = r.finite && std::isfinite (v); (i < first ? before : peak) = std::max (i < first ? before : peak, v);
        if (i >= first && r.first > 98.0 && v > dsp::dbToGain (kHeard)) r.first = (double) (i - first) / kRate;
        if (v > dsp::dbToGain (kSilent)) last = i;
    }
    if (! r.finite) return r;
    r.loud = Loudness (t.out, first, std::min (n, off + (size_t) (2.0 * kRate))).gated(); r.peak = 20.0 * std::log10 (peak + 1e-9); r.before = 20.0 * std::log10 (before + 1e-9); r.silent = std::max (0.0, ((double) last - (double) off) / kRate); r.load = t.load;

    // A few strings, no key: with the instrument and without it.
    std::vector<double> x ((size_t) (kStrings * kRate), 0.0); const double low = s.plays == Plays::bass ? 0.5 : 1.0;
    for (const double hz : { 110.0, 164.81, 220.0 }) bench::addPluck (x, kRate, 0.1, 0.9, low * hz, 0.7, 0.18);
    for (const double hz : { 146.83, 329.63, 440.0 }) bench::addPluck (x, kRate, 1.0, 2.2, low * hz, 0.6, 0.18);
    std::vector<float> strings (x.size()); for (size_t i = 0; i < x.size(); ++i) strings[i] = (float) (0.25 * x[i]);
    const auto with = run (registry, s.rig, scene, gain, strings, {}, strings.size(), strings.size()), without = run (registry, withoutKeys (s.rig, keysRow (registry, s.rig)), scene, gain, strings, {}, strings.size(), strings.size());
    r.same = with.out == without.out; r.bare = without.load; return r;
}
} // namespace

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "--table") == 0; const std::string part = argc > 2 ? argv[2] : "";
    Registry registry; registerAll (registry); rigs::unknownId = [] (const char* rig, const char* effect, const char* param) { ++failed; std::printf ("FAIL  %-44s unknown: %s %s\n", rig, effect, param); };
    auto all = starterRigs (registry); rigs::unknownId = nullptr; std::erase_if (all, [&] (auto& s) { return s.plays == Plays::keys || keysRow (registry, s.rig) < 0; });
    for (const auto& h : kHands) if (std::none_of (all.begin(), all.end(), [&] (auto& s) { return s.name == h.preset; })) fail (h.preset, "has no instrument any more", 0);
    std::vector<Phrase> phrases;
    for (const auto& s : all)
    {
        const auto h = std::find_if (std::begin (kHands), std::end (kHands), [&] (auto& x) { return s.name == x.preset; }); if (h == std::end (kHands)) fail (s.name, "nobody plays its keys: add it to the list above", 0);
        phrases.push_back (phrase (h == std::end (kHands) ? "chords" : h->phrase));
        const int row = keysRow (registry, s.rig); bool behind = false; int instruments = 0;
        for (const auto& b : s.rig.blocks) { instruments += playsNotes (registry, b); if (b.cell.row == row) behind = true; else if (behind && b.effectId != "utility.pan") fail (s.name, "a block of the strings has its number behind the keys: block", b.id); if (playsNotes (registry, b) && b.cell.column != 0) fail (s.name, "the instrument is not first in its row: column", b.cell.column); }
        if (instruments != 1) fail (s.name, "instruments", instruments);
        if (s.rig.rows[(size_t) row].source != RowSource::none) fail (s.name, "the row of the keys has an input", row);
        for (const auto& l : s.rig.links) if (l.toRow == row) fail (s.name, "the strings are led into the row of the keys", row);
        for (const char* w : { "keys", "synth", "\xea\xb1\xb4\xeb\xb0\x98", "\xec\x8b\xa0\xec\x8a\xa4" }) if ((" " + s.tags + " ").find (std::string (" ") + w + " ") == std::string::npos) fail (s.name, (std::string ("cannot be found by the word ") + w).c_str(), 0);
    }

    std::vector<std::array<Result, 3>> results (all.size()); std::atomic<size_t> next { 0 };
    const auto work = [&] { for (size_t i; (i = next++) < 3 * all.size();) if (all[i / 3].name.find (part) != std::string::npos) results[i / 3][i % 3] = play (registry, all[i / 3], (int) (i % 3), phrases[i / 3]); };
    std::vector<std::thread> crew; for (unsigned i = 0; i < (argc > 3 ? (unsigned) std::max (1, std::atoi (argv[3])) : std::clamp (std::thread::hardware_concurrency() / 4, 1u, 4u)); ++i) crew.emplace_back (work);
    for (auto& t : crew) t.join();

    if (table) std::puts ("name|row|scene|LUFS|peak|before|first s|silent after s|load|load of the strings alone|strings the same");
    int played = 0;
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (all[i].name.find (part) == std::string::npos) continue; ++played;
        for (size_t k = 0; k < 3; ++k)
        {
            const auto& r = results[i][k]; const auto name = all[i].name + ", " + all[i].rig.scenes[k].name;
            if (table) { std::printf ("%s|%d|%d|%.1f|%.1f|%.0f|%.2f|%.1f|%.1f|%.1f|%s\n", all[i].name.c_str(), keysRow (registry, all[i].rig), (int) k, r.loud, r.peak, r.before, r.first, r.silent, r.load, r.bare, r.same ? "yes" : "NO"); continue; }
            if (! r.finite) { fail (name, "not finite", 0); continue; }
            if (! r.same) fail (name, "the strings sound different although no key is pressed", 0);
            if (r.before > kSettling) fail (name, "sounds before the first key, dBFS", r.before);
            if (r.first > 1.0) fail (name, "nothing within a second of the first key, seconds", r.first);
            if (r.silent > kLongest - 1.5) fail (name, "not silent after the last key, seconds", r.silent);
            if (std::abs (r.loud - kWant[k]) > kNear) fail (name, "loudness, LUFS", r.loud);
            if (r.peak > kPeak) fail (name, "peak, dBFS", r.peak);
        }
    }
    if (! table) std::printf ("%s: %d presets of strings played by keys, %d failures\n", failed == 0 ? "PASS" : "FAIL", played, failed);
    return failed == 0 ? 0 : 1;
}
