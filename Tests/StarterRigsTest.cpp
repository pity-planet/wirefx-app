// Every starter rig is played: guitar, bass or voice, in each of its scenes.
//
//   StarterRigsTest                      checks, prints failures only: each preset as loud as the app plays it (Source/plugin/Loudness.h)
//   StarterRigsTest --table [part of a name, or @file with one name a line] [threads] [input, dB] [scenes]   what was measured; input: louder or softer than the app asks for
//   StarterRigsTest --gaps               the songs of each album: which have a preset, which have none
//   StarterRigsTest --kept               each preset changed, saved, opened again and compared, as a list
//
// The rigs belong to the plug-in but need none of JUCE, so they are included here.
#include "bench/Signals.h"

#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#ifdef MR_RIGS_FILE       // one file of presets alone, while it is being written: its function fills the list
#include "../Source/plugin/RigMaker.h"
#include MR_RIGS_FILE
static std::vector<StarterRig> starterRigs (const mr::Registry& r) { std::vector<StarterRig> all; MR_RIGS_FUNCTION (r, all); return all; }
#else
#include "AllRigs.h"
#endif
#include "../Source/plugin/Loudness.cpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <fstream>
#include <set>
#include <thread>

using namespace mr;

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 128;
constexpr double kPlayed = 5.2, kLength = 8.0;          // seconds: the phrase, and with its rest
constexpr double kStopped = 4.0;                          // the last string is stopped here
constexpr double kLoud = -20.0;                           // LUFS of every rig, first scene
constexpr double kSecond = 0.8, kThird = 1.6;             // a chorus and a solo stand out a little

const char* const kSongs[] { "Slowdive", "Radiohead", "Mac DeMarco", "King Krule", "John Mayer", "J-rock", "More artists" };

int failed = 0;
void fail (const std::string& rig, const char* what, double got) { ++failed; std::printf ("FAIL  %-26s %s (%.2f)\n", rig.c_str(), what, got); }

// Loudness after ITU-R BS.1770 with both gates, of a part of a stereo signal.
struct Loudness
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double run (double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    };
    std::vector<double> power;       // K-weighted, of 10 ms each
    explicit Loudness (const std::array<std::vector<float>, 2>& x)
    {
        const size_t step = (size_t) (0.01 * kRate);
        power.assign (x[0].size() / step, 0.0);
        for (const auto& side : x)
        {
            Biquad shelf { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, high { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
            for (size_t i = 0; i < power.size() * step; ++i) { const double y = high.run (shelf.run (side[i])); power[i / step] += y * y / (double) step; }
        }
    }
    static double db (double p) { return -0.691 + 10.0 * std::log10 (p + 1e-12); }
    double mean (double from, double to) const { double s = 0; size_t n = 0; for (size_t i = (size_t) (from * 100); i < std::min (power.size(), (size_t) (to * 100)); ++i, ++n) s += power[i]; return n > 0 ? s / (double) n : 0.0; }
    double gated() const
    {
        std::vector<double> blocks; for (size_t i = 0; i + 40 <= power.size(); i += 10) blocks.push_back (mean ((double) i / 100.0, (double) (i + 40) / 100.0));
        const auto over = [&] (double limit) { double s = 0; size_t n = 0; for (const double b : blocks) if (db (b) > limit) { s += b; ++n; } return n > 0 ? db (s / (double) n) : -99.0; };
        return over (over (-70.0) - 10.0);
    }
};

// As loud as the app asks the player to set the input: its peaks at -12 dBFS. Louder, and the clean
// presets come out too soft against the driven ones, whose loudness hardly follows the strings.
// rms: not after the peaks but as loud as this until the last string is stopped. Only for the takes that were approved with it.
std::vector<float> level (std::vector<double> x, double rms = 0.0)
{
    double top = 1.0e-9, sum = 0.0; for (const double v : x) top = std::max (top, std::abs (v));
    const size_t end = (size_t) (kStopped * kRate); for (size_t i = 0; i < end; ++i) sum += x[i] * x[i];
    const double g = rms < 0.0 ? dsp::dbToGain (rms) / std::sqrt (sum / (double) end) : dsp::dbToGain (-12.0) / top;
    std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) (g * x[i]); return y;
}
// A low riff, a melody, an open chord. It ends abruptly, so that what follows is the space.
std::vector<float> guitar (double rms = 0.0)
{
    std::vector<double> x ((size_t) (kLength * kRate), 0.0); const auto pluck = [&] (double at, double until, double hz, double v) { bench::addPluck (x, kRate, at, until, hz, v, 0.18); };
    for (const double hz : { 110.0, 164.81, 220.0 }) pluck (0.02 + hz * 5e-5, 0.55, hz, 0.7);
    pluck (0.62, 0.78, 110.0, 0.8); pluck (0.80, 0.96, 130.81, 0.8); pluck (1.0, 1.35, 146.83, 0.8);
    pluck (1.4, 1.75, 329.63, 0.6); pluck (1.8, 2.15, 440.0, 0.55); pluck (2.2, 2.75, 392.0, 0.6);
    for (const double hz : { 110.0, 164.81, 220.0, 277.18, 329.63 }) pluck (2.85 + hz * 6e-5, kStopped, hz, 0.45);
    return level (x, rms);
}
std::vector<float> bass()
{
    std::vector<double> x ((size_t) (kLength * kRate), 0.0); const double notes[] { 55.0, 55.0, 65.41, 73.42, 82.41, 98.0, 110.0, 55.0 };
    for (int i = 0; i < 8; ++i) bench::addPluck (x, kRate, 0.02 + 0.48 * i, i == 7 ? kStopped : 0.42 + 0.48 * i, notes[i], 0.8, 0.12);
    return level (x);
}
// Glottal pulses with vibrato through three resonances that change with the vowel, and a hiss in front.
std::vector<float> voice()
{
    std::vector<double> x ((size_t) (kLength * kRate), 0.0); dsp::Noise noise (77);
    const double hz[] { 196.0, 220.0, 246.94, 220.0 }, vowels[4][3] { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 400, 800, 2400 }, { 730, 1090, 2440 } };
    double phase = 0.0, z[3][2] {};
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / kRate; const int n = std::min (3, (int) t); const double in = t - n;
        const double env = t >= kStopped ? 0.0 : std::min (1.0, in / 0.05) * std::min (1.0, (0.92 - in) / 0.06);
        phase += hz[n] * (1.0 + 0.006 * std::sin (2.0 * dsp::kPi * 5.4 * t)) / kRate; phase -= std::floor (phase);
        const double source = env > 0.0 ? env * ((phase < 0.6 ? std::pow (std::sin (dsp::kPi * phase / 0.6), 2.0) : 0.0) - 0.3 + 0.02 * noise.next()) : 0.0;
        for (int f = 0; f < 3; ++f)
        {
            const double r = std::exp (-dsp::kPi * (70.0 + 30.0 * f) / kRate), c = 2.0 * r * std::cos (2.0 * dsp::kPi * vowels[n][f] / kRate);
            const double y = source * (1.0 - r) + c * z[f][0] - r * r * z[f][1]; z[f][1] = z[f][0]; z[f][0] = y; x[i] += y / (1.0 + f);
        }
        if (in < 0.05 && t < kStopped) x[i] += 0.004 * noise.next();
    }
    return level (x);
}

struct Result { double loud = -99, peak = -99, width = 0, space = -99, end = -99, load = 0, balance = 0; bool finite = true; };

// gain: dB, what the app adds so that presets are equally loud.
Result play (const Registry& registry, const RigState& rig, int scene, const std::vector<float>& instrument, const std::vector<float>& singing, float gain)
{
    Engine engine (registry);
    GlobalSettings globals; globals.limiter = false; engine.setGlobals (globals); engine.setRigGain (gain);
    engine.prepare (kRate, kBlock); engine.load (rig); if (scene > 0) engine.recallScene (scene);
    const size_t before = (size_t) (0.4 * kRate) / kBlock * kBlock, total = before + instrument.size() / kBlock * kBlock;
    std::array<std::vector<float>, 2> out; for (auto& o : out) o.assign (total, 0.0f);
    std::vector<float> none (kBlock, 0.0f), play (kBlock), sing (kBlock), send (kBlock);
    Result r; double spent = 0.0; int groups = 0; std::array<double, 64> quickest; quickest.fill (1.0);   // the quicker blocks count: others share the processor
    for (size_t at = 0; at < total; at += kBlock)
    {
        for (size_t i = 0; i < (size_t) kBlock; ++i) { play[i] = at >= before ? instrument[at - before + i] : 0.0f; sing[i] = at >= before ? singing[at - before + i] : 0.0f; }
        const float* ins[] { play.data(), play.data(), sing.data(), none.data(), none.data(), none.data() }; float* outs[] { &out[0][at], &out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock;
        const auto start = std::chrono::steady_clock::now(); engine.process (io); quickest[at / kBlock % 64] = std::min (quickest[at / kBlock % 64], std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        if (at / kBlock % 64 == 63) { std::nth_element (quickest.begin(), quickest.begin() + 16, quickest.end()); spent += quickest[16]; ++groups; quickest.fill (1.0); }
        if (at % (kBlock * 40) == 0) engine.collectGarbage();
    }
    r.load = 100.0 * spent / groups / (kBlock / kRate);
    double peak = 0, mid = 0, side = 0, left = 1e-9, right = 1e-9;
    for (size_t i = before; i < total; ++i)
    {
        const double a = out[0][i], b = out[1][i]; r.finite = r.finite && std::isfinite (a) && std::isfinite (b);
        peak = std::max ({ peak, std::abs (a), std::abs (b) }); left += a * a; right += b * b; mid += (a + b) * (a + b); side += (a - b) * (a - b);
    }
    if (! r.finite) return r;
    r.balance = 10.0 * std::log10 (left / right);
    for (auto& o : out) o.erase (o.begin(), o.begin() + (std::ptrdiff_t) before);
    const Loudness l (out);
    r.loud = l.gated(); r.peak = 20.0 * std::log10 (peak + 1e-9); r.width = 100.0 * std::sqrt (side / (mid + side + 1e-12));
    r.space = Loudness::db (l.mean (kStopped + 0.15, kStopped + 1.15)) - Loudness::db (l.mean (0.0, kStopped));   // what rings on, against what was played
    r.end = Loudness::db (l.mean (kLength - 0.5, kLength)) - Loudness::db (l.mean (kStopped + 0.15, kStopped + 1.15));
    return r;
}
std::string current;      // for the report of unknown ids

// A preset that a player changes, saves and opens again is the same as the one that was saved: every value, every
// scene and what each macro moves. Compared is what the engine holds after opening, not only the text of the file.
struct Kept { bool opened = false, same = false, scenes = false, macros = false, changed = false; std::string what; };
Kept keeps (const Registry& registry, const StarterRig& s)
{
    Kept k; Engine e (registry); e.load (s.rig); const auto before = toJson (e.state());
    // The change: the first macro halfway, another block switched, the second scene stored anew, a tempo and a name.
    const Binding* first = nullptr; for (const auto& b : s.rig.bindings) if (b.source == Binding::Source::macro && b.sourceIndex == 0 && first == nullptr) first = &b; if (first == nullptr) return k;
    for (const auto& b : s.rig.blocks) if (b.id == first->block) k.what = b.effectId + " " + registry.find (b.effectId)->info.params[(size_t) first->param].id;
    e.moveControl (Binding::Source::macro, 0, 0.37f); const auto& last = s.rig.blocks.back(); e.setEnabled (last.id, ! last.enabled); e.setLevel (last.id, -2.5f); e.storeScene (1); e.setTempo (s.rig.bpm + 7.0); e.setName (s.name + " mine");
    const auto saved = toJson (e.state()); k.changed = saved != before; std::string why; const auto back = rigFromJson (saved, why); if (! back) return k; k.opened = true;
    Engine again (registry); again.load (*back); k.same = toJson (again.state()) == saved; k.scenes = k.macros = true;
    for (int i = 0; i < 3; ++i) { if (s.rig.scenes[(size_t) i].entries.empty()) continue; e.recallScene (i); again.recallScene (i); k.scenes = k.scenes && toJson (e.state()) == toJson (again.state()); }
    for (int i = 0; i < kNumKnobs; ++i) for (const float at : { 0.0f, 0.62f, 1.0f }) { e.moveControl (Binding::Source::macro, i, at); again.moveControl (Binding::Source::macro, i, at); k.macros = k.macros && toJson (e.state()) == toJson (again.state()); }
    return k;
}

#ifndef MR_RIGS_FILE
int gaps (const std::vector<StarterRig>& all)
{
    int songs = 0, made = 0; const char* artist = "";
    for (const auto& a : albums())
    {
        if (std::string (a.artist) != artist) std::printf ("\n## %s\n\n|Album|Songs|With a preset|Still without one|\n|---|---|---|---|\n", artist = a.artist);
        std::string have, without; int n = 0, m = 0; const std::string list = a.songs;
        for (size_t from = 0; from <= list.size();) { const auto to = std::min (list.find ('|', from), list.size()); const auto song = list.substr (from, to - from); const bool there = std::any_of (all.begin(), all.end(), [&] (auto& s) { return s.album == a.title && s.artist == a.artist && s.track == n + 1; }); auto& x = there ? have : without; x += (x.empty() ? "" : "; ") + song; ++n; m += there; from = to + 1; }
        std::printf ("|%s (%d)|%d|%d: %s|%d%s%s|\n", a.title, a.year, n, m, have.c_str(), n - m, without.empty() ? "" : ": ", without.c_str()); songs += n; made += m;
    }
    std::printf ("\n%d songs, %d with a preset\n", songs, made); return 0;
}
#endif
} // namespace

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "--table") == 0; const std::string part = argc > 2 ? argv[2] : ""; std::set<std::string> named; if (part.starts_with ("@")) { std::ifstream in (part.substr (1), std::ios::binary); for (std::string line; std::getline (in, line);) { while (! line.empty() && line.back() == '\r') line.pop_back(); named.insert (line); } }
    const auto wanted = [&] (const std::string& name, const std::string& group) { return named.empty() ? name.find (part) != std::string::npos || group == part : named.count (name) > 0; };
    Registry registry; registerAll (registry);
    rigs::unknownId = [] (const char* rig, const char* effect, const char* param) { ++failed; std::printf ("FAIL  %-26s unknown: %s %s\n", rig, effect, param); };
    auto all = starterRigs (registry); rigs::unknownId = nullptr;
    // A song is not the song before it with two knobs turned: no two of them are made of the same devices. The basses by
    // use come in families on purpose, one rig and three ways of playing it.
    { std::map<std::string, std::string> made; for (const auto& s : all) { if (std::none_of (std::begin (kSongs), std::end (kSongs), [&] (auto* g) { return s.group == g; })) continue; std::vector<std::string> ids; for (const auto& b : s.rig.blocks) ids.push_back (b.effectId); std::sort (ids.begin(), ids.end()); std::string chain; for (const auto& i : ids) chain += i + " "; if (const auto [at, fresh] = made.insert ({ chain, s.name }); ! fresh) fail (s.name, ("the same devices as " + at->second).c_str(), 0); } }
#ifndef MR_RIGS_FILE
    if (argc > 1 && std::strcmp (argv[1], "--gaps") == 0) return gaps (all);
    for (const auto& s : all) if (! loudness::knows (s.name.c_str())) fail (s.name, "not in Source/plugin/Loudness.cpp: measure it (--table at 0 and at -10 dB) and run tools/dev/loudness.js", 0);
    // The facts beside the sound: a bass is said to be one, and every way into the basses leads somewhere.
    { std::map<std::string, int> ways; for (const auto& s : all)
      {
          const bool says = s.group.starts_with ("Bass") || s.group == "Famous Bass" || s.description.starts_with ("Bass:") || (" " + s.tags + " ").find (" bass \xeb\xb2\xa0\xec\x9d\xb4\xec\x8a\xa4 ") != std::string::npos;
          if (s.plays != Plays::keys && s.group != "Instrument + Vocal" && says != (s.plays == Plays::bass)) fail (s.name, "bass or not", (int) s.plays);
          if (s.plays != Plays::bass && ! s.ways.empty()) fail (s.name, "a way into the basses, but no bass", 0);
          for (const char* w : { "record", "finger", "slap", "pick", "drive" }) ways[w] += s.ways.find (w) != std::string::npos;
          if (s.ways.find ("record") != std::string::npos) for (const auto& b : s.rig.blocks) if (b.enabled && (b.effectId.starts_with ("amp.") || b.effectId.starts_with ("cab.") || b.effectId.starts_with ("fuzz."))) fail (s.name, "Record now has an amp or a fuzz on", 0);
          if (std::any_of (albums().begin(), albums().end(), [&] (auto& a) { return s.group == a.artist; }) && s.album.empty()) fail (s.name, "a song without its album", 0);
          const bool notes = std::any_of (s.rig.blocks.begin(), s.rig.blocks.end(), [&] (auto& b) { return registry.find (b.effectId)->info.instrument; }); if (s.plays == Plays::keys && ! notes) fail (s.name, "for keys, but without an instrument", (int) s.plays);      // the other way round is allowed: see KeysInSongsTest
      }
      for (const auto& [w, n] : ways) if (n < 5) fail (w, "a way into the basses with few presets", n); }
#endif
    { const bool list = argc > 1 && std::strcmp (argv[1], "--kept") == 0; if (list) std::printf ("group,preset,album,changed first,file opens,values equal,scenes equal,macros equal\n"); int bad = 0;
      for (const auto& s : all) { const auto k = keeps (registry, s); const bool ok = k.opened && k.same && k.scenes && k.macros && k.changed; bad += ! ok; if (! ok) fail (s.name, "changed, saved and opened again it is another one", 0); if (list) std::printf ("\"%s\",\"%s\",\"%s\",%s,%s,%s,%s,%s\n", s.group.c_str(), s.name.c_str(), s.album.c_str(), k.what.c_str(), k.opened ? "yes" : "no", k.same ? "yes" : "no", k.scenes ? "yes" : "no", k.macros ? "yes" : "no"); }
      if (list) return bad != 0; }
    std::erase_if (all, [] (auto& s) { return s.plays == Plays::keys; });      // they need notes: KeysRigsTest

    std::set<std::string> names;
    for (const auto& s : all)
    {
        if (! names.insert (s.name).second) fail (s.name, "name used twice", 0);
        size_t letters = 0; for (const char c : s.description) letters += ((unsigned char) c & 0xc0) != 0x80;
        if (letters > 46) fail (s.name, "description too long", (double) letters);
        std::set<std::pair<int, int>> cells; int macros = 0, amps = 0;
        for (const auto& b : s.rig.blocks) { if (! cells.insert ({ b.cell.row, b.cell.column }).second || b.cell.column >= kColumns) fail (s.name, "two blocks in one cell, or none there: column", b.cell.column); amps += b.effectId.starts_with ("amp."); }
        for (int i = 0; i < 3; ++i) macros += std::any_of (s.rig.bindings.begin(), s.rig.bindings.end(), [&] (const Binding& b) { return b.source == Binding::Source::macro && b.sourceIndex == i; });
        if (macros < 3) fail (s.name, "macros 1 to 3 bound", macros);
        if (s.name != "Two Amps, Left and Right" && amps > 1) fail (s.name, "amps in one rig", amps);
        std::string why; if (! rigFromJson (toJson (s.rig), why)) fail (s.name, "cannot be saved and read", 0);
    }

    auto g = guitar(), b = bass(), v = voice();
    const float input = argc > 4 ? (float) dsp::dbToGain (std::atof (argv[4])) : 1.0f; const int scenes = argc > 5 ? std::clamp (std::atoi (argv[5]), 1, 3) : 3; for (auto* x : { &g, &b, &v }) for (auto& y : *x) y *= input;
    std::vector<std::array<Result, 3>> results (all.size()); std::atomic<size_t> next { 0 };
    const auto work = [&] { for (size_t i; (i = next++) < all.size();) { if (! wanted (all[i].name, all[i].group)) continue;
        for (int k = 0; k < scenes; ++k) if (k == 0 || ! all[i].rig.scenes[(size_t) k].entries.empty()) results[i][(size_t) k] = play (registry, all[i].rig, k, all[i].plays == Plays::bass || all[i].name == "Bass and Sing" ? b : g, v, table ? 0.0f : loudness::gainFor (all[i].name.c_str(), -12.0f + (float) dsp::gainToDb (input), k)); } };
    std::vector<std::thread> crew; for (unsigned i = 0; i < (argc > 3 ? (unsigned) std::max (1, std::atoi (argv[3])) : std::clamp (std::thread::hardware_concurrency() / 4, 1u, 4u)); ++i) crew.emplace_back (work); for (auto& t : crew) t.join();

    int apart = 0;
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (! wanted (all[i].name, all[i].group)) continue;
        const double want[] { kLoud, kLoud + kSecond, kLoud + kThird };
        for (int k = 0; k < scenes; ++k)
        {
            const auto& r = results[i][(size_t) k]; if (all[i].rig.scenes[(size_t) k].entries.empty()) continue;
            if (table) std::printf ("%s|%s|%d|%.1f|%.1f|%.0f|%.1f|%.1f|%.1f|%.1f\n", all[i].group.c_str(), all[i].name.c_str(), k, r.loud, r.peak, r.width, r.space, r.end, r.load, r.balance);
            else if (! r.finite) fail (all[i].name, "not finite, scene", k);
            else
            {
                // The app makes every scene as loud as it is meant to be. A later one that peaks higher than the output can
                // carry is caught by the limiter: named, but no failure.
                const bool off = r.loud > want[k] + 1.5 || (r.loud < want[k] - 1.5 && r.peak < -3.0) || r.loud < want[k] - 5.0, over = r.peak > -0.3; const auto scene = all[i].name + " " + all[i].rig.scenes[(size_t) k].name;
                if (off) fail (scene, "loudness, LUFS", r.loud); if (k == 0 && over) fail (scene, "peak, dBFS", r.peak);
                if (k > 0 && over) { ++apart; std::printf ("apart %-26s loudness %.1f LUFS, meant %.1f; peak %.1f dBFS before the limiter\n", scene.c_str(), r.loud, want[k], r.peak); }
                if (std::abs (r.balance) > 7.0) fail (all[i].name + " " + all[i].rig.scenes[(size_t) k].name, "one side louder, dB", r.balance);
                if (r.end > 1.0) fail (all[i].name + " " + all[i].rig.scenes[(size_t) k].name, "the tail grows, dB", r.end);
            }
        }
    }
    if (! table) std::printf ("%s: %d rigs, %d failures; %d later scenes that the limiter holds\n", failed == 0 ? "PASS" : "FAIL", (int) all.size(), failed, apart);
    return failed == 0 ? 0 : 1;
}
