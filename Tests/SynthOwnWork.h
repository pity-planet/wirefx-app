#pragma once
// What the tests of the player's own work in an instrument share: a rig with one instrument, played key by key; files that are
// made on the spot; and a look at one frequency.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/blocks/WavWrite.h"
#include "../Source/dsp/effects/synth/Instrument.h"
#include "../Source/engine/Engine.h"
#include "bench/AllocationHooks.h"

#include <cstdio>
#include <cstring>
#include <fstream>

namespace own
{
using namespace mr;
constexpr double kRate = 48000.0, kTau = 6.283185307179586;
inline int bad = 0, checks = 0;
inline void check (const char* what, bool ok, double value = 0.0) { ++checks; std::printf ("%s  %-96s %.4g\n", ok ? "ok  " : "FAIL", what, value); if (! ok) ++bad; }
inline double db (double x) { return 20.0 * std::log10 (x + 1.0e-12); }
inline double cents (double a, double b) { return a > 0.0 && b > 0.0 ? 1200.0 * std::log2 (a / b) : 9999.0; }
inline NoteEvent on (int note, float hard = 1.0f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; return e; }
inline NoteEvent off (int note) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; return e; }
inline NoteEvent other (NoteEvent::Kind k, float v = 0.0f) { NoteEvent e; e.kind = k; e.value = v; return e; }
struct At { int at; NoteEvent e; };

inline const Registry& registry() { static const Registry r = [] { Registry x; registerAll (x); return x; }(); return r; }

struct Played
{
    const EffectDef* d; std::unique_ptr<Effect> fx; long long taken = 0; std::vector<float> l, r; double bpm = 120.0, ppq = 0.0; bool playing = false;
    explicit Played (const char* id) : d (registry().find (id)), fx (d->create()) { fx->prepare (kRate, 256); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); fx->reset(); }
    int find (const std::string& id) const { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) return (int) i; return -1; }
    void set (const std::string& id, float v) { const int i = find (id); if (i < 0) { std::printf ("no %s\n", id.c_str()); ++bad; } else fx->setParameter (i, v); }
    void set (const std::string& id, const std::string& choice) { const int i = find (id); if (i >= 0) for (size_t k = 0; k < d->info.params[(size_t) i].choices.size(); ++k) if (d->info.params[(size_t) i].choices[k] == choice) { fx->setParameter (i, (float) k); return; } std::printf ("no %s in %s\n", choice.c_str(), id.c_str()); ++bad; }
    std::string load (const std::string& p) { std::string e; return fx->loadResource (p, e) ? "" : e.empty() ? "?" : e; }
    std::string write (const std::string& t) { std::string e; return dynamic_cast<OwnWork*> (fx.get())->loadData (t, e) ? "" : e.empty() ? "?" : e; }
    std::string say() const { return dynamic_cast<const OwnWork*> (fx.get())->remarks(); }
    float reads (const char* name) const { for (int i = 0; i < fx->numReadouts(); ++i) if (std::strcmp (fx->readoutName (i), name) == 0) return fx->readout (i); return -999.0f; }
    void play (const std::vector<At>& what, int total) { l.assign ((size_t) total, 0.0f); r = l; size_t next = 0; std::vector<NoteEvent> now; now.reserve (64); for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = what[next].at - at; ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); b.transport.bpm = bpm; b.transport.ppq = ppq; b.transport.playing = playing; if (playing) ppq += n / kRate * bpm / 60.0; { bench::AllocationWatch w; fx->process (b); taken += w.count(); } fx->collectGarbage(); } }
    double level (int from, int to) const { double s = 0.0; for (int i = from; i < to; ++i) s += 0.5 * ((double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i]); return std::sqrt (s / std::max (1, to - from)); }
    double top() const { double t = 0.0; for (size_t i = 0; i < l.size(); ++i) t = std::max ({ t, (double) std::abs (l[i]), (double) std::abs (r[i]) }); return t; }
    // How much of one frequency there is: a windowed sum, 0 dB for a sine of level 1.
    double at (double hz, int from, int n) const { double a = 0.0, b = 0.0, w = 0.0; for (int i = 0; i < n; ++i) { const double t = kTau * i / n, g = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t), x = l[(size_t) (from + i)]; w += g; a += g * x * std::cos (kTau * hz * i / kRate); b += g * x * std::sin (kTau * hz * i / kRate); } return 2.0 * std::sqrt (a * a + b * b) / w; }
    // The frequency near `hz` where there is most, to a hundredth of a cent or so.
    double peak (double hz, int from, int n) const { double best = hz, step = 0.5 * kRate / n; for (int round = 0; round < 12; ++round) { double top_ = -1.0, now = best; for (int k = -3; k <= 3; ++k) if (const double v = at (best + k * step, from, n); v > top_) { top_ = v; now = best + k * step; } best = now; step *= 0.4; } return best; }
};
inline std::filesystem::path fresh (const char* name) { const auto d = std::filesystem::temp_directory_path() / name; std::filesystem::remove_all (d); std::filesystem::create_directories (d); return d; }
inline void wav (const std::filesystem::path& p, const std::vector<float>& x, double rate = kRate) { std::string e; if (! file::writeWav (p, { x }, rate, e)) { std::printf ("%s\n", e.c_str()); ++bad; } }
// The loop and the key that samplers write into a file.
inline void marks (const std::filesystem::path& p, uint32_t key, uint32_t from, uint32_t last) { std::ofstream f (p, std::ios::binary | std::ios::app); const auto u32 = [&f] (uint32_t v) { f.write ((const char*) &v, 4); }; f.write ("smpl", 4); u32 (60); for (const uint32_t v : { 0u, 0u, 0u, key, 0u, 0u, 0u, 1u, 0u, 0u, 0u, from, last, 0u, 0u }) u32 (v); }
inline std::vector<float> tone (double hz, double seconds, double level = 0.5, double rate = kRate) { std::vector<float> x ((size_t) (seconds * rate)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (level * std::sin (kTau * hz * (double) i / rate)); return x; }
inline int finish (const std::filesystem::path& dir) { std::error_code ec; std::filesystem::remove_all (dir, ec); std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0; }

// Saved, thrown away and opened again: the same rig, and the same sound. Gives back the block's effect in the second engine.
struct Twice
{
    Engine a { registry() }, b { registry() }; BlockId id = 0; std::string saved;
    explicit Twice (const char* effect) { a.prepare (kRate, 256); b.prepare (kRate, 256); id = a.addBlock (effect, { 0, 0 }); a.setRow (0, { RowSource::none, RowSink::main }); }
    void set (const std::string& param, float v) { const auto& p = registry().find (a.state().blocks[0].effectId)->info.params; for (size_t i = 0; i < p.size(); ++i) if (p[i].id == param) { a.setParameter (id, (int) i, v); return; } std::printf ("no %s\n", param.c_str()); ++bad; }
    bool open() { saved = toJson (a.state()); std::string why; const auto rig = rigFromJson (saved, why); if (! rig) { std::printf ("%s\n", why.c_str()); return false; } b.load (*rig); return toJson (b.state()) == saved; }
    static std::vector<float> sound (Engine& e, const std::vector<int>& keys, int blocks) { std::vector<float> all, out[4]; std::array<float*, 4> to {}; for (int c = 0; c < 4; ++c) { out[c].assign (256, 0.0f); to[(size_t) c] = out[c].data(); } std::array<const float*, 6> in {}; const std::vector<float> nothing (256, 0.0f); for (auto& i : in) i = nothing.data(); std::vector<NoteEvent> notes; for (const int k : keys) notes.push_back (on (k, 0.8f)); for (int b = 0; b < blocks; ++b) { AudioIO io; io.inputs = in.data(); io.numInputs = 6; io.outputs = to.data(); io.numOutputs = 4; io.numSamples = 256; if (b == 150) { io.notes = notes.data(); io.numNotes = (int) notes.size(); } e.process (io); e.collectGarbage(); all.insert (all.end(), out[0].begin(), out[0].end()); } return all; }
    // The largest difference between the two, against the loudest moment.
    double apart (const std::vector<int>& keys, int blocks = 450) { const auto x = sound (a, keys, blocks), y = sound (b, keys, blocks); double d = 0.0, t = 1.0e-9; for (size_t i = 0; i < x.size(); ++i) { d = std::max (d, (double) std::abs (x[i] - y[i])); t = std::max (t, (double) std::abs (x[i])); } return t < 1.0e-4 ? 1.0 : d / t; }
};
} // namespace own
