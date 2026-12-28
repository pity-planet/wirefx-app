// Several cores: the same sound to the last bit, whatever is played and changed meanwhile, and how much time it saves.
//     CoresTest            presets with more than one row, random rigs with random edits, changes of preset, many block sizes
//     CoresTest presets [part of] [parts]     every preset, with its scenes
//     CoresTest time [block] [name|scene]...       what the audio thread takes with and without help, for the presets that need the most
#include "AllRigs.h"
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>

using namespace mr;
namespace
{
int total = 0, failed = 0; void check (const std::string& what, bool ok, const std::string& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), found.empty() ? "" : "   ", found.c_str()); std::fflush (stdout); }
constexpr double kFs = 48000.0;

struct Bench
{
    Engine e; int block; std::vector<std::vector<float>> in, out; std::vector<float> all[4]; int64_t now = 0; std::vector<double> spent; bool keep = true, timed = false;
    Bench (const Registry& r, int n, int helpers, bool always = true) : e (r), block (n), in (6, std::vector<float> ((size_t) n)), out (4, std::vector<float> ((size_t) n)) { e.prepare (kFs, n); if (helpers > 0) e.useCores (helpers, always); }
    void run (int samples, const std::function<int()>& size = {})
    {
        while (samples > 0)
        {
            const int n = std::min (samples, size ? std::clamp (size(), 1, block) : block);
            for (int i = 0; i < n; ++i) { const double t = (double) (now + i) / kFs, s = std::fmod (t, 0.5); const float x = (float) (0.3 * std::exp (-4.0 * s) * (std::sin (2.0 * 3.14159265358979 * 110.0 * t) + 0.5 * std::sin (2.0 * 3.14159265358979 * 331.7 * t))); for (int c = 0; c < 6; ++c) in[(size_t) c][(size_t) i] = c == 2 ? 0.6f * x : x; }
            const float* ins[6]; float* outs[4]; for (size_t c = 0; c < 6; ++c) ins[c] = in[c].data(); for (size_t c = 0; c < 4; ++c) outs[c] = out[c].data(); AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = n; io.unhurried = ! timed; NoteEvent note; if ((now / 24000) != ((now + n) / 24000)) { note.kind = NoteEvent::Kind::on; note.note = (unsigned char) (48 + (now / 24000) % 12); note.value = 0.8f; io.notes = &note; io.numNotes = 1; }
            const auto t0 = std::chrono::steady_clock::now(); e.process (io); spent.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * kFs / n); if (keep) for (size_t c = 0; c < 4; ++c) all[c].insert (all[c].end(), out[c].begin(), out[c].begin() + n); now += n; samples -= n; if (now % 9600 < n) e.collectGarbage();
        }
    }
};
// The first sample that differs in one bit; -1: none.
int64_t differs (const Bench& a, const Bench& b) { for (int c = 0; c < 4; ++c) { if (a.all[c].size() != b.all[c].size()) return 0; if (std::memcmp (a.all[c].data(), b.all[c].data(), a.all[c].size() * sizeof (float)) != 0) for (size_t i = 0; i < a.all[c].size(); ++i) if (std::memcmp (&a.all[c][i], &b.all[c][i], sizeof (float)) != 0) return (int64_t) i; } return -1; }
int rowsOf (const RigState& r) { bool used[kRows] {}; for (const auto& b : r.blocks) used[b.cell.row] = true; int n = 0; for (const bool u : used) n += u; return n; }
}

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); auto rigs = starterRigs (reg); std::printf ("%u threads here, %d helpers suggested\n", std::thread::hardware_concurrency(), [&] { Engine e (reg); e.prepare (kFs, 64); e.useCores (-1); return e.cores(); }());
    if (argc > 1 && std::string (argv[1]) == "time")
    {
        const int block = argc > 2 ? std::atoi (argv[2]) : 64; std::vector<std::pair<const StarterRig*, int>> picked; for (const auto& r : rigs) { if (argc > 3) { for (int i = 3; i < argc; ++i) { const std::string wanted = argv[i]; const auto bar = wanted.find ('|'); if (r.name == wanted.substr (0, bar)) picked.push_back ({ &r, bar == std::string::npos ? 0 : std::atoi (wanted.c_str() + bar + 1) - 1 }); } } else picked.push_back ({ &r, 0 }); }
        struct Row { std::string name; double one, many, oneTop, manyTop; int rows; }; std::vector<Row> all; int k = 0;
        for (const auto& [r, scene] : picked)
        {
            if (argc <= 3 && ++k % 25 != 0) continue; Row w { r->name + (scene > 0 ? " " + std::to_string (scene + 1) : ""), 0, 0, 0, 0, rowsOf (r->rig) }; for (const bool many : { false, true }) { Bench b (reg, block, many ? 3 : 0, false); b.keep = false; b.timed = true; b.e.load (r->rig); if (scene > 0) b.e.recallScene (scene); b.run (24000); b.spent.clear(); b.run (48000 * 2); std::sort (b.spent.begin(), b.spent.end()); (many ? w.many : w.one) = b.spent[b.spent.size() / 2]; (many ? w.manyTop : w.oneTop) = b.spent[b.spent.size() * 99 / 100]; } all.push_back (w);
        }
        std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.one > b.one; }); std::printf ("part of the time there is, block of %d:  middle, 1 of 100\n", block); double s1 = 0, s2 = 0; for (size_t i = 0; i < all.size(); ++i) { const auto& w = all[i]; s1 += w.one; s2 += w.many; if (i < 40) std::printf ("%-34s %d rows  one core %5.1f %5.1f   several %5.1f %5.1f\n", w.name.c_str(), w.rows, 100 * w.one, 100 * w.oneTop, 100 * w.many, 100 * w.manyTop); } std::printf ("%d presets, mean %.1f -> %.1f\n", (int) all.size(), 100 * s1 / (double) all.size(), 100 * s2 / (double) all.size()); return 0;
    }
    if (argc > 3 && std::string (argv[1]) == "find")          // two presets: which block of them is not the same on several cores
    {
        const auto named = [&] (const char* n) -> const RigState& { for (const auto& r : rigs) if (r.name == n) return r.rig; std::printf ("no %s\n", n); std::exit (2); }; const auto p = named (argv[2]), q = named (argv[3]);
        const auto odd = [&] (const RigState& x, const RigState& y) { for (int k = 0; k < 6; ++k) { Bench a (reg, 128, 0), b (reg, 128, 3); for (Bench* w : { &a, &b }) { w->e.load (x); w->run (2600); w->e.load (y); w->run (5200); } if (differs (a, b) >= 0) return true; } return false; };
        auto x = p, y = q; std::printf ("as they are: %d\n", (int) odd (x, y)); for (bool less = true; less;) { less = false; for (auto* rig : { &y, &x }) for (size_t n = 0; n < rig->blocks.size(); ++n) { const auto was = *rig; rig->blocks.erase (rig->blocks.begin() + (int) n); if (odd (x, y)) { less = true; --n; } else *rig = was; } for (auto* rig : { &y, &x }) for (size_t n = 0; n < rig->links.size(); ++n) { const auto was = *rig; rig->links.erase (rig->links.begin() + (int) n); if (odd (x, y)) { less = true; --n; } else *rig = was; } }
        for (auto* rig : { &x, &y }) { std::printf ("rig, tempo %.1f\n", rig->bpm); for (const auto& b : rig->blocks) { std::printf ("  %-26s row %d column %d on %d mix %.2f side %d values", b.effectId.c_str(), b.cell.row, b.cell.column, (int) b.enabled, (double) b.mix, b.sidechainRow); for (const float v : b.values) std::printf (" %.3f", (double) v); std::printf ("\n"); } for (const auto& l : rig->links) std::printf ("  link at %d from %d to %d\n", l.boundary, l.fromRow, l.toRow); }
        for (int k = 0; k < 6; ++k) { Bench a (reg, 128, 0), b (reg, 128, 3); for (Bench* w : { &a, &b }) { w->e.load (x); w->run (2600); w->e.load (y); w->run (5200); } double most = 0.0; size_t count = 0; for (int c = 0; c < 2; ++c) for (size_t n = 0; n < a.all[c].size(); ++n) { const double v = std::abs ((double) a.all[c][n] - b.all[c][n]); most = std::max (most, v); count += v > 0.0; } std::printf ("first %lld, %d samples, most %.3g\n", (long long) differs (a, b), (int) count, most); if (k == 0) { const auto at = (size_t) differs (a, b); for (size_t n = at - 4; n < at + 12; ++n) std::printf ("   %zu  %.9g  %.9g\n", n, (double) a.all[0][n], (double) b.all[0][n]); for (size_t n = at; n < a.all[0].size(); n += 100) std::printf ("   %zu  %.9g  %.9g\n", n, (double) a.all[0][n], (double) b.all[0][n]); } }
        x.blocks.clear(); std::printf ("the second alone: %d\n", (int) odd (x, y)); x = y; y.blocks.clear(); std::printf ("the second first, then nothing: %d\n", (int) odd (x, y));
        return 0;
    }
    if (argc > 1 && std::string (argv[1]) == "effects")       // every effect by itself, in two rows at the same time, and ringing out beside an empty rig: [part of] [parts]
    {
        const int part = argc > 2 ? std::atoi (argv[2]) : 0, parts = argc > 3 ? std::atoi (argv[3]) : 1; int n = 0, k = 0, odd = 0;
        for (const auto& d : reg.all())
        {
            if (k++ % parts != part) continue; ++n; RigState rig; for (int r = 0; r < 2; ++r) { rig.rows[(size_t) r].source = RowSource::guitarStereo; rig.rows[(size_t) r].sink = RowSink::main; BlockState b; b.id = (BlockId) (r + 1); b.effectId = d->info.id; b.cell = { r, r }; std::mt19937 q ((unsigned) k); for (const auto& p : d->info.params) b.values.push_back (r == 0 ? p.def : p.min + (p.max - p.min) * (float) (q() % 1000) / 1000.0f); rig.blocks.push_back (b); }
            RigState none; none.rows[0].source = RowSource::none; int64_t at = -1; for (int again = 0; again < 2 && at < 0; ++again) { Bench a (reg, 128, 0), b (reg, 128, 3); for (Bench* x : { &a, &b }) { x->e.load (rig); x->run (2560); x->e.load (none); x->run (5120); } at = differs (a, b); }
            if (at >= 0) { ++odd; std::printf ("differs: %s at %lld\n", d->info.id.c_str(), (long long) at); std::fflush (stdout); }
        }
        std::printf ("%d effects, %d differ\n", n, odd); return odd != 0;
    }
    // --- presets with several rows, their scenes, and one straight after the other so that rigs ring out beside each other
    {
        std::vector<const StarterRig*> some, every; for (const auto& r : rigs) { if (rowsOf (r.rig) > 1) some.push_back (&r); every.push_back (&r); } int k = 0, count = 0; std::string bad; const bool whole = argc > 1 && std::string (argv[1]) == "presets"; const int part = whole && argc > 2 ? std::atoi (argv[2]) : 0, parts = whole && argc > 3 ? std::atoi (argv[3]) : whole ? 1 : 25; for (const auto* r : every) { if (k++ % parts != part) continue; ++count; Bench a (reg, 64, 0), b (reg, 64, 3); for (Bench* x : { &a, &b }) { x->e.load (r->rig); x->run (9600); x->e.recallScene (1); x->run (4800); x->e.recallScene (2); x->run (4800); } if (const auto at = differs (a, b); at >= 0) bad += r->name + " at " + std::to_string (at) + "; "; } check (std::to_string (count) + " presets: the same bits", bad.empty() && count > 10, bad); if (whole) return failed != 0;
        Bench a (reg, 128, 0), b (reg, 128, 3); for (Bench* x : { &a, &b }) for (size_t i = 0; i < 12; ++i) { x->e.load (some[i * 5 % some.size()]->rig); x->run (2600); } const auto at = differs (a, b); check ("twelve presets one after the other, each while the last still rings", at < 0, std::to_string (at)); float top = 0.0f; for (const float v : a.all[0]) top = std::max (top, std::abs (v)); check ("  and they are heard", top > 0.01f, std::to_string (top));
    }
    // --- anything goes: links, bands, side chains, moves, other effects, scenes, blocks of any length
    {
        std::vector<std::string> ids; for (const char* n : { "drive.tansy", "drive.flint", "amp.pocket-tweed", "delay.clear", "reverb.studio-plate", "modulation.amber-phaser", "dynamics.ota-squash", "filter.eq-param2", "vocal.vocoder", "dynamics.soft-gate", "utility.pan", "synth.dco-six", "cab.plain-112" }) if (reg.find (n) != nullptr) ids.push_back (n); std::string bad;
        for (unsigned seed = 1; seed <= 24; ++seed)
        {
            std::unique_ptr<Bench> pair[2]; for (int k = 0; k < 2; ++k)
            {
                pair[k] = std::make_unique<Bench> (reg, 256, k == 0 ? 0 : 1 + (int) (seed % 3)); auto& b = *pair[k]; auto& e = b.e; std::mt19937 dice (seed); const auto d = [&dice] (int n) { return (int) (dice() % (unsigned) n); }; for (int r = 0; r < 3; ++r) { RowState s; s.source = r == 1 ? RowSource::mic : RowSource::guitarStereo; s.sink = r == 2 ? RowSink::both : RowSink::main; e.setRow (r, s); }
                for (int round = 0; round < 40; ++round)
                {
                    const auto any = [&] { return e.state().blocks.empty() ? BlockId (0) : e.state().blocks[(size_t) d ((int) e.state().blocks.size())].id; };
                    switch (d (12))
                    {
                        case 0: case 1: case 2: e.addBlock (ids[(size_t) d ((int) ids.size())], { d (6), d (8) }); break; case 3: e.removeBlock (any()); break; case 4: e.moveBlock (any(), { d (6), d (8) }); break; case 5: e.replaceBlock (any(), ids[(size_t) d ((int) ids.size())]); break;
                        case 6: case 7: { Link l; l.boundary = d (9); l.fromRow = d (6); l.toRow = d (6); l.gainDb = (float) -d (12); l.band = (Band) d (3); l.crossoverHz = (float) (100 + d (2000)); if (l.fromRow != l.toRow) e.setLink (l); } break; case 8: if (! e.state().links.empty()) { const auto l = e.state().links[(size_t) d ((int) e.state().links.size())]; e.removeLink (l.boundary, l.fromRow, l.toRow); } break;
                        case 9: e.setSidechain (any(), d (7) - 1); break; case 10: e.setEnabled (any(), d (2) == 0); break; case 11: if (d (2) == 0) e.storeScene (d (3)); else e.recallScene (d (3)); break;
                    }
                    b.run (300 + d (1500), [&] { return 1 + d (256); });
                }
            }
            if (const auto at = differs (*pair[0], *pair[1]); at >= 0) bad += std::to_string (seed) + " at " + std::to_string (at) + "; ";
        }
        check ("24 rigs with forty random edits each: the same bits", bad.empty(), bad);
    }
    // --- switched on and off while it plays
    { const StarterRig* two = nullptr; for (const auto& r : rigs) if (rowsOf (r.rig) > 1) { two = &r; break; } Bench a (reg, 64, 0), b (reg, 64, 0); for (Bench* x : { &a, &b }) { x->e.load (two->rig); for (int i = 0; i < 20; ++i) { if (x == &b) x->e.useCores (i % 2 == 0 ? 2 : 0, true); x->run (640); } } check ("switched on and off while it plays", differs (a, b) < 0); }
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
