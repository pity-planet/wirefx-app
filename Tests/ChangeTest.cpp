// What is heard when another preset is chosen: how long the old one goes on, whether noise stays, and whether there is a crack.
//     ChangeTest tails [part of] [parts]     every preset is played, then an empty rig is loaded: what is left after 1, 2, 4, 8 and 16 seconds, against what was played
//     ChangeTest cracks [part of] [parts]    every preset after the one before it in the list, while a string rings
//     ChangeTest endless                      every echo, room and texture with its feedback or hold at the end: gone after another preset, and after it was switched off
//     ChangeTest late [helpers] [seconds]     in real time, presets loaded by another thread as in the app: blocks that came too late
//     ChangeTest                              a few of both, with limits
#include "AllRigs.h"
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#endif

using namespace mr;
namespace
{
constexpr double kFs = 48000.0; constexpr int kBlock = 128; int total = 0, failed = 0;
void check (const std::string& what, bool ok, const std::string& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), found.empty() ? "" : "   ", found.c_str()); std::fflush (stdout); }
double db (double x) { return 20.0 * std::log10 (std::max (1.0e-9, x)); }

struct Bench
{
    Engine e; std::vector<std::vector<float>> in { 6, std::vector<float> (kBlock) }, out { 4, std::vector<float> (kBlock) }; std::vector<float> all; int64_t now = 0; bool keys = false;
    explicit Bench (const Registry& r) : e (r) { GlobalSettings g; g.limiter = true; e.setGlobals (g); e.prepare (kFs, kBlock); }
    // Strings plucked twice a second, as a preset is played before it is left. on: until they are damped.
    void run (double seconds, bool on)
    {
        for (int64_t left = (int64_t) (seconds * kFs / kBlock); left > 0; --left)
        {
            NoteEvent note; int notes = 0; if (keys && on && now % (kBlock * 187) == 0) { note.kind = NoteEvent::Kind::on; note.note = (unsigned char) (45 + (now / kBlock / 187) % 12); note.value = 0.7f; notes = 1; }
            for (int i = 0; i < kBlock; ++i) { const double t = (double) (now + i) / kFs, s = std::fmod (t, 0.5), hz = std::fmod (t, 1.0) < 0.5 ? 110.0 : 164.8; float x = 0.0f; if (on) x = (float) (0.25 * std::min (1.0, s * 400.0) * std::exp (-3.5 * s) * (std::sin (2.0 * 3.14159265358979 * hz * t) + 0.5 * std::sin (2.0 * 3.14159265358979 * 2.0 * hz * t) + 0.25 * std::sin (2.0 * 3.14159265358979 * 3.01 * hz * t))); for (auto& c : in) c[(size_t) i] = x; }
            const float* ins[6]; float* outs[4]; for (size_t c = 0; c < 6; ++c) ins[c] = in[c].data(); for (size_t c = 0; c < 4; ++c) outs[c] = out[c].data(); AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; io.unhurried = true; io.notes = &note; io.numNotes = notes; e.process (io);
            for (int i = 0; i < kBlock; ++i) all.push_back (0.5f * (out[0][(size_t) i] + out[1][(size_t) i])); now += kBlock; if (now % 9600 < kBlock) e.collectGarbage();
        }
    }
    double rms (double from, double to) const { double s = 0; size_t n = 0; for (size_t i = (size_t) (from * kFs); i < std::min (all.size(), (size_t) (to * kFs)); ++i, ++n) s += (double) all[i] * all[i]; return n > 0 ? std::sqrt (s / (double) n) : 0.0; }
    // The strongest millisecond above 6 kHz between two times.
    double edge (double from, double to) const { double a = 0, b = 0, most = 0, s = 0; int n = 0; const double k = 1.0 - std::exp (-2.0 * 3.14159265358979 * 6000.0 / kFs); for (size_t i = (size_t) std::max (0.0, (from - 0.005) * kFs); i < std::min (all.size(), (size_t) (to * kFs)); ++i) { const double x = all[i]; a += k * (x - a); const double h = x - a; b += k * (h - b); const double g = h - b; s += g * g; if (++n == 48) { if ((double) i / kFs > from) most = std::max (most, std::sqrt (s / 48)); s = 0; n = 0; } } return most; }
};
bool plays (const Registry& reg, const RigState& r) { for (const auto& b : r.blocks) if (const auto* d = reg.find (b.effectId); d != nullptr && d->info.instrument) return true; return false; }
}

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); auto rigs = starterRigs (reg); const std::string mode = argc > 1 ? argv[1] : ""; const int part = argc > 2 ? std::atoi (argv[2]) : 0, parts = argc > 3 ? std::atoi (argv[3]) : mode.empty() ? 40 : 1;
    if (mode == "late")
    {
        const int helpers = argc > 2 ? std::atoi (argv[2]) : 3, seconds = argc > 3 ? std::atoi (argv[3]) : 40; Bench b (reg); if (helpers > 0) b.e.useCores (helpers); std::atomic<bool> stop { false }; std::atomic<int64_t> changed { -1000000 }; using Clock = std::chrono::steady_clock; struct Late { double ms, since; }; std::vector<Late> late; late.reserve (10000); double most = 0, sum = 0; int64_t blocks = 0; std::string names;
        std::thread audio ([&]
        {
           #if defined(_WIN32)
            SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); 
           #endif
            std::vector<float> l (kBlock), r (kBlock), s1 (kBlock), s2 (kBlock); std::vector<std::vector<float>> in (6, std::vector<float> (kBlock)); auto next = Clock::now(); int64_t now = 0;
            while (! stop)
            {
                next += std::chrono::nanoseconds ((int64_t) (1.0e9 * kBlock / kFs)); while (Clock::now() < next) {} const auto t0 = Clock::now();
                for (int i = 0; i < kBlock; ++i) { const double t = (double) (now + i) / kFs, s = std::fmod (t, 0.5); const float x = (float) (0.25 * std::exp (-3.5 * s) * (std::sin (2.0 * 3.14159265358979 * 110.0 * t) + 0.5 * std::sin (2.0 * 3.14159265358979 * 331.0 * t))); for (auto& c : in) c[(size_t) i] = x; }
                const float* ins[6]; for (size_t c = 0; c < 6; ++c) ins[c] = in[c].data(); float* outs[] { l.data(), r.data(), s1.data(), s2.data() }; AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; b.e.process (io); now += kBlock; ++blocks;
                const double ms = std::chrono::duration<double, std::milli> (Clock::now() - t0).count(); most = std::max (most, ms); sum += ms; if (ms > 1000.0 * kBlock / kFs && late.size() < late.capacity()) late.push_back ({ ms, (double) (now - changed.load()) / kFs }); if (Clock::now() > next + std::chrono::milliseconds (20)) next = Clock::now();
            }
        });
        const auto began = Clock::now(); size_t k = 0; double load = 0; while (std::chrono::duration<double> (Clock::now() - began).count() < seconds) { const auto& r = rigs[(k++ * 37) % rigs.size()]; const auto t0 = Clock::now(); b.e.load (r.rig); load = std::max (load, std::chrono::duration<double> (Clock::now() - t0).count()); changed = b.now; for (int i = 0; i < 15; ++i) { std::this_thread::sleep_for (std::chrono::milliseconds (100)); b.e.collectGarbage(); } }
        stop = true; audio.join(); std::printf ("%d helpers, %d changes, %lld blocks: %d too late (more than %.2f ms), longest %.2f ms, mean %.3f ms; a preset takes up to %.0f ms to load\n", b.e.cores(), (int) k, (long long) blocks, (int) late.size(), 1000.0 * kBlock / kFs, most, sum / (double) blocks, 1000.0 * load); return 0;
    }
    if (mode.empty() || mode == "tails") for (size_t i = 0; i < rigs.size(); ++i)
    {
        if ((int) (i % (size_t) parts) != part) continue; const auto& r = rigs[i]; Bench b (reg); b.keys = plays (reg, r.rig); b.e.load (r.rig); b.run (3.0, true); const double was = b.rms (1.0, 3.0); b.e.load (RigState()); b.run (17.0, false);
        const double t[] { 3.5, 4.0, 5.0, 7.0, 11.0, 19.0 }; double left[6]; for (int k = 0; k < 6; ++k) left[k] = db (b.rms (t[k], t[k] + 0.9)) - db (was);
        if (mode.empty()) check (r.name + ": the old preset makes room", left[2] < -30.0 && left[3] < -60.0, std::to_string (left[2]) + " " + std::to_string (left[3])); else { std::printf ("%6.1f|%6.1f|%6.1f|%6.1f|%6.1f|%6.1f|%6.1f|%s|%s\n", db (was), left[0], left[1], left[2], left[3], left[4], left[5], r.group.c_str(), r.name.c_str()); std::fflush (stdout); }
    }
    if (mode.empty() || mode == "cracks") for (size_t i = 1; i < rigs.size(); ++i)
    {
        if ((int) (i % (size_t) parts) != part) continue; const auto &p = rigs[i - 1], &q = rigs[i]; Bench b (reg); b.keys = plays (reg, p.rig) || plays (reg, q.rig); b.e.load (p.rig); b.run (2.2, true); const double before = b.edge (0.6, 2.2), at = (double) b.now / kFs; b.e.load (q.rig); b.run (2.3, true); const double here = b.edge (at - 0.002, at + 0.12), after = b.edge (at + 0.5, at + 2.2), over = db (here) - db (std::max (before, after));
        if (mode.empty()) check (p.name + " to " + q.name + ": no crack", over < 6.0 || here < 1.0e-3, std::to_string (over)); else { std::printf ("%6.1f|%6.1f|%6.1f|%6.1f|%s > %s\n", over, db (here), db (before), db (after), p.name.c_str(), q.name.c_str()); std::fflush (stdout); }
    }
    if (mode.empty() || mode == "endless")
    {
        int n = 0, stays = 0, rings = 0; std::string which; int k = 0; for (const auto& d : reg.all())
        {
            const auto& id = d->info.id; if (! id.starts_with ("reverb.") && ! id.starts_with ("delay.") && ! id.starts_with ("texture.") && ! id.starts_with ("grain.")) continue; if (mode.empty() ? k++ % 12 != 0 : k++ % parts != part) continue; ++n;
            RigState r; r.rows[0].source = RowSource::guitarStereo; r.rows[0].sink = RowSink::main; BlockState x; x.id = 1; x.effectId = id; x.trails = true; for (const auto& p : d->info.params) { const auto has = [&] (std::initializer_list<const char*> w) { for (const char* s : w) if (p.id.find (s) != std::string::npos) return true; return false; }; x.values.push_back (has ({ "feedback", "repeat", "regen", "hold", "freeze", "infinite", "intensity", "decay", "time", "trails", "sustain" }) && ! has ({ "note", "sync" }) && p.choices.size() < 3 ? (p.id == "time" && id.starts_with ("delay.") ? p.def : p.max) : p.def); } r.blocks.push_back (x);
            Bench b (reg); b.e.load (r); b.run (3.0, true); const double was = b.rms (1.0, 3.0); b.run (2.0, false); const double alone = b.rms (4.0, 5.0); b.e.load (RigState()); b.run (4.0, false); const double left = b.rms (8.0, 9.0); if (alone > 0.03 * was) ++rings; if (left > 1.0e-6) { ++stays; which += id + " "; }
            Bench c (reg); c.e.load (r); c.run (3.0, true); c.e.setEnabled (1, false); c.run (8.0, false); if (c.rms (10.0, 11.0) > 1.0e-6) { ++stays; which += "(off) " + id + " "; }
        }
        check (std::to_string (n) + " echoes and rooms with their feedback at the end, " + std::to_string (rings) + " of them endless: nothing stays after another preset or when switched off", stays == 0, which);
    }
    if (mode.empty()) std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
