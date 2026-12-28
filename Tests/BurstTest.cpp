// Whether anything is suddenly loud when one goes on: from scene to scene, from preset to preset, and when an effect is switched on or off.
//     BurstTest scenes|presets|starts|switches [part] [parts] [plain|soft|level] [name]     one line for each change: how far the loudest 10 ms after it lie above the loudest of what was and of what comes
//     BurstTest                                                              a few of each: never more than 6 dB, which is a hard pick.   plain: without the level that makes presets equally loud; soft: the strings peak at -22 dBFS
#include "AllRigs.h"
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/plugin/Loudness.cpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

using namespace mr;
namespace
{
constexpr double kFs = 48000.0; constexpr int kBlock = 128, kStep = 480; int total = 0, failed = 0; bool plain = false; float played = -12.0f;
void check (const std::string& what, bool ok, const std::string& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), found.empty() ? "" : "   ", found.c_str()); std::fflush (stdout); }
double db (double x) { return 20.0 * std::log10 (std::max (1.0e-9, x)); }

std::array<float, kNumScenes> levels (const std::string& name) { std::array<float, kNumScenes> a {}; if (! plain) for (size_t i = 0; i < a.size(); ++i) a[i] = loudness::gainFor (name.c_str(), played, (int) i); return a; }
void levelsFor (const RigState& s, std::array<float, kNumScenes>& all, std::array<float, kNumScenes>&) { all = levels (s.name); }      // as the app does it

struct Bench
{
    Engine e; std::vector<std::vector<float>> in { 6, std::vector<float> (kBlock) }, out { 4, std::vector<float> (kBlock) }; std::vector<double> level; double sum = 0.0; int in10 = 0; int64_t now = 0; bool keys = false;
    explicit Bench (const Registry& r) : e (r) { GlobalSettings g; g.limiter = false; e.setGlobals (g); e.levelWith (levelsFor); e.prepare (kFs, kBlock); }
    double seconds() const { return (double) now / kFs; }
    // Strings that peak at -12 dBFS, eight to the second pattern: the same every second.
    void run (double seconds)
    {
        const float top = (float) std::pow (10.0, played / 20.0);
        for (int64_t left = (int64_t) (seconds * kFs / kBlock); left > 0; --left)
        {
            NoteEvent note; int notes = 0; if (keys && now % (kBlock * 94) == 0) { note.kind = NoteEvent::Kind::on; note.note = (unsigned char) (48 + (now / kBlock / 94) % 4 * 3); note.value = 0.7f; notes = 1; }
            for (int i = 0; i < kBlock; ++i) { const double t = (double) (now + i) / kFs, s = std::fmod (t, 0.25), hz = std::fmod (t, 0.5) < 0.25 ? 110.0 : 164.8; const float x = top * 0.62f * (float) (std::min (1.0, s * 600.0) * std::exp (-3.0 * s) * (std::sin (6.28318530717959 * hz * t) + 0.5 * std::sin (6.28318530717959 * 2.0 * hz * t) + 0.25 * std::sin (6.28318530717959 * 3.01 * hz * t))); for (auto& c : in) c[(size_t) i] = x; }
            const float* ins[6]; float* outs[4]; for (size_t c = 0; c < 6; ++c) ins[c] = in[c].data(); for (size_t c = 0; c < 4; ++c) outs[c] = out[c].data(); AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; io.unhurried = true; io.notes = &note; io.numNotes = notes; e.process (io);
            for (int i = 0; i < kBlock; ++i) { sum += 0.5 * ((double) out[0][(size_t) i] * out[0][(size_t) i] + (double) out[1][(size_t) i] * out[1][(size_t) i]); if (++in10 == kStep) { level.push_back (std::sqrt (sum / kStep)); sum = 0.0; in10 = 0; } } now += kBlock; if (now % 9600 < kBlock) e.collectGarbage();
        }
    }
    double top (double from, double to) const { double m = 0; for (size_t i = (size_t) std::max (0.0, from * 100.0); i < std::min (level.size(), (size_t) (to * 100.0)); ++i) m = std::max (m, level[i]); return m; }
    double when (double from, double to) const { double m = 0, at = 0; for (size_t i = (size_t) (from * 100.0); i < std::min (level.size(), (size_t) (to * 100.0)); ++i) if (level[i] > m) { m = level[i]; at = (double) i / 100.0 - from; } return at; }
};
bool plays (const Registry& reg, const RigState& r) { for (const auto& b : r.blocks) if (const auto* d = reg.find (b.effectId); d != nullptr && d->info.instrument) return true; return false; }
struct Burst { double over, at, was, comes, most; };
double lasts = 1.0;      // seconds of what was and of what comes that are looked at: slow waves need more
// What came after `at`, against what was in the second before it and what is there once it has settled.
Burst burst (const Bench& b, double at) { const double was = b.top (at - lasts, at), end = (double) b.level.size() / 100.0, comes = b.top (end - lasts, end), most = b.top (at, at + 2.0); return { db (most) - db (std::max ({ was, comes, 1.0e-4 })), b.when (at, at + 2.0), db (was), db (comes), db (most) }; }
void line (const Burst& x, const std::string& what) { std::printf ("%6.1f|%5.2f|%6.1f|%6.1f|%6.1f|%s\n", x.over, x.at, x.was, x.comes, x.most, what.c_str()); std::fflush (stdout); }
}

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const auto rigs = starterRigs (reg); const std::string mode = argc > 1 ? argv[1] : ""; const int part = argc > 2 ? std::atoi (argv[2]) : 0, parts = argc > 3 ? std::atoi (argv[3]) : mode.empty() ? 60 : 1; plain = argc > 4 && std::string (argv[4]) == "plain"; if (argc > 4 && std::string (argv[4]) == "soft") played = -22.0f; const char* only = argc > 5 ? argv[5] : nullptr;
    const auto report = [&] (const Burst& x, const std::string& what) { if (mode.empty()) check (what + ": nothing is suddenly loud", x.over < 6.0, std::to_string (x.over) + " dB after " + std::to_string (x.at) + " s"); else line (x, what); };
    // The changes of a list, looked at for longer: BurstTest again <file with "preset: from > to"> <part> <parts>
    if (mode == "again")
    {
        lasts = 9.0; played = -22.0f; plain = false; std::ifstream list (argv[2]); std::string l; int n = 0; const int p = argc > 3 ? std::atoi (argv[3]) : 0, all = argc > 4 ? std::atoi (argv[4]) : 1;
        while (std::getline (list, l)) { while (! l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); if (n++ % all != p) continue; for (const auto& r : rigs) if (l.rfind (r.name + ": ", 0) == 0) for (int a = 0; a < kNumScenes; ++a) for (int c = 0; c < kNumScenes; ++c) if (a != c && ! r.rig.scenes[(size_t) a].entries.empty() && ! r.rig.scenes[(size_t) c].entries.empty() && l == r.name + ": " + r.rig.scenes[(size_t) a].name + " > " + r.rig.scenes[(size_t) c].name) { Bench b (reg); b.keys = plays (reg, r.rig); b.e.load (r.rig); b.e.recallScene (a); b.run (11.0); const double at = b.seconds(); b.e.recallScene (c); b.run (13.0); line (burst (b, at), l); } } return 0;
    }
    if (mode.empty() || mode == "scenes") for (size_t i = 0; i < rigs.size(); ++i)
    {
        const auto& r = rigs[i]; if (only != nullptr ? r.name != only : (int) (i % (size_t) parts) != part) continue; std::vector<int> has; for (int s = 0; s < kNumScenes; ++s) if (! r.rig.scenes[(size_t) s].entries.empty()) has.push_back (s); if (has.size() < 2) continue;
        for (const int a : has) for (const int c : has) if (a != c) { Bench b (reg); b.keys = plays (reg, r.rig); b.e.load (r.rig); b.e.setRigGains (levels (r.name)); b.e.recallScene (a); b.run (played < -20.0f ? 2.0 : 2.1);      /* into a pick; into a note that rings */  const double at = b.seconds(); b.e.recallScene (c); b.run (4.0); report (burst (b, at), r.name + ": " + r.rig.scenes[(size_t) a].name + " > " + r.rig.scenes[(size_t) c].name); }
    }
    if (mode.empty() || mode == "presets") for (size_t i = 0; i < rigs.size(); ++i)
    {
        if ((int) (i % (size_t) parts) != part) continue; for (const size_t step : { (size_t) 1, (size_t) 211 })
        {
            const auto &p = rigs[i], &q = rigs[(i + step) % rigs.size()]; Bench b (reg); b.keys = plays (reg, p.rig) || plays (reg, q.rig); b.e.load (p.rig); b.e.setRigGains (levels (p.name)); b.run (2.0); const double at = b.seconds(); b.e.load (q.rig); b.e.setRigGains (levels (q.name)); b.run (4.0); report (burst (b, at), p.name + " > " + q.name);
        }
    }
    // A preset that comes after silence: only what it does by itself while it wakes.
    if (mode.empty() || mode == "starts") for (size_t i = 0; i < rigs.size(); ++i)
    {
        const auto& r = rigs[i]; if (only != nullptr ? r.name != only : (int) (i % (size_t) parts) != part) continue; for (const double phase : { 0.02, 0.14 }) { Bench b (reg); b.keys = plays (reg, r.rig); b.run (0.5 + phase); const double at = b.seconds(); b.e.load (r.rig); b.run (3.4); report (burst (b, at), r.name + (phase < 0.1 ? ": into a pick" : ": into a note")); }
    }
    // Softly played, are all notes there? The same two strings again and again: how far apart one and the same note is from one time to the next.
    if (mode == "notes") for (size_t i = 0; i < rigs.size(); ++i)
    {
        const auto& r = rigs[i]; if (only != nullptr ? (*only != 0 && r.name != only) || (int) (i % (size_t) parts) != part : (int) (i % (size_t) parts) != part) continue; if (plays (reg, r.rig)) continue; if (argc > 6 && std::none_of (r.rig.blocks.begin(), r.rig.blocks.end(), [&] (const BlockState& x) { return x.effectId.find (argv[6]) != std::string::npos; })) continue; for (int s = 0; s < kNumScenes; ++s)
        {
            if (r.rig.scenes[(size_t) s].entries.empty() && s > 0) continue; auto rig = r.rig; if (argc > 6) for (auto& x : rig.blocks) if (x.effectId.find (argv[6]) != std::string::npos) { x.enabled = false; for (auto& y : rig.scenes) for (auto& e : y.entries) if (e.block == x.id) e.enabled = false; } Bench b (reg); b.e.load (rig); if (! r.rig.scenes[(size_t) s].entries.empty()) b.e.recallScene (s); b.run (9.0);
            double worst = 0.0, low = 0.0; for (int k = 0; k < 2; ++k) { double most = 0.0, least = 1.0e9; for (int n = 0; n < 10; ++n) { const double t = 3.0 + 0.5 * n + 0.25 * k, v = b.top (t, t + 0.25); most = std::max (most, v); least = std::min (least, v); } if (db (most) - db (least) > worst) { worst = db (most) - db (least); low = db (least); } }
            std::printf ("%6.1f|%6.1f|%s: %s\n", worst, low, r.name.c_str(), r.rig.scenes[(size_t) s].name.c_str()); std::fflush (stdout);
        }
    }
    // One pair of presets, with its course: BurstTest pair 0 1 soft <from> <to>
    if (mode == "pair" && argc > 6) for (const auto& p : rigs) if (p.name == only) for (const auto& q : rigs) if (q.name == argv[6]) { Bench b (reg); b.keys = plays (reg, p.rig) || plays (reg, q.rig); b.e.load (p.rig); b.run (2.0); const double at = b.seconds(); b.e.load (q.rig); b.run (8.0); line (burst (b, at), p.name + " > " + q.name + (b.keys ? ", keys" : "")); for (double s = at - 1.0; s < at + 7.9; s += 0.2) std::printf ("%.0f ", db (b.top (s, s + 0.2))); std::printf ("\n"); }
    // The same for a scene: BurstTest whyscene 0 1 soft <preset> <from> <to>, with what each block does on the way.
    if (mode == "whyscene" && argc > 7) for (const auto& r : rigs) if (r.name == only) for (size_t k = 0; k <= r.rig.blocks.size(); ++k)
    {
        auto rig = r.rig; int a = -1, c = -1; for (int s = 0; s < kNumScenes; ++s) { if (rig.scenes[(size_t) s].name == argv[6]) a = s; if (rig.scenes[(size_t) s].name == argv[7]) c = s; } if (a < 0 || c < 0) continue; std::string what = "all, level " + std::to_string (levels (r.name)[(size_t) a]) + " > " + std::to_string (levels (r.name)[(size_t) c]);
        if (k > 0)
        {
            const auto id = rig.blocks[k - 1].id; what = "without " + rig.blocks[k - 1].effectId; const auto* d = reg.find (rig.blocks[k - 1].effectId); std::array<const SceneState::Entry*, 2> e {}; for (int n = 0; n < 2; ++n) for (const auto& x : r.rig.scenes[(size_t) (n == 0 ? a : c)].entries) if (x.block == id) e[(size_t) n] = &x;
            if (e[0] != nullptr && e[1] != nullptr) { if (e[0]->enabled != e[1]->enabled) what += e[1]->enabled ? " [ON]" : " [OFF]"; else if (! e[1]->enabled) what += " [off]"; for (size_t i = 0; i < e[0]->values.size() && i < e[1]->values.size() && d != nullptr; ++i) if (e[0]->values[i] != e[1]->values[i]) what += " " + d->info.params[i].id + " " + std::to_string (e[0]->values[i]).substr (0, 5) + ">" + std::to_string (e[1]->values[i]).substr (0, 5); if (e[0]->mix != e[1]->mix || e[0]->levelDb != e[1]->levelDb) what += " mix/level"; }
            rig.blocks[k - 1].enabled = false; for (auto& s : rig.scenes) for (auto& x : s.entries) if (x.block == id) x.enabled = false;
        }
        Bench b (reg); b.keys = plays (reg, rig); b.e.load (rig); b.e.setRigGains (levels (r.name)); b.e.recallScene (a); b.run (2.0); const double at = b.seconds(); b.e.recallScene (c); b.run (4.0); line (burst (b, at), what); if (argc > 8) { for (double s = at - 0.5; s < at + 3.5; s += 0.1) std::printf ("%.0f ", db (b.top (s, s + 0.1))); std::printf ("\n"); }
    }
    // Which block it is: the same with one of them left out.
    if (mode == "why") for (const auto& r : rigs) if (only != nullptr && r.name == only) for (size_t k = 0; k <= r.rig.blocks.size(); ++k)
    {
        auto rig = r.rig; std::string what = "all"; if (k > 0) { what = "without " + rig.blocks[k - 1].effectId + (rig.blocks[k - 1].enabled ? "" : " (off)"); rig.blocks[k - 1].enabled = false; } Bench b (reg); b.keys = plays (reg, rig); b.run (0.52); const double at = b.seconds(); b.e.load (rig); b.run (3.4); line (burst (b, at), what);
    }
    if (mode.empty() || mode == "switches") for (size_t i = 0; i < rigs.size(); ++i)
    {
        const auto& r = rigs[i]; if (only != nullptr ? r.name != only : (int) (i % (size_t) parts) != part) continue; Bench b (reg); b.keys = plays (reg, r.rig); b.e.load (r.rig); b.e.setRigGains (levels (r.name)); b.run (1.5);
        for (const auto& x : r.rig.blocks) for (int turn = 0; turn < 2; ++turn) { const bool on = turn == 0 ? ! x.enabled : x.enabled; const double at = b.seconds(); b.e.setEnabled (x.id, on); b.run (3.0); report (burst (b, at), r.name + ": " + x.effectId + (on ? " on" : " off")); }
    }
    if (mode.empty()) std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
