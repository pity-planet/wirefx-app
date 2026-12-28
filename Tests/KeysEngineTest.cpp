// The keys inside a rig: which instrument plays which of them, what happens to held keys when the rig is changed, the
// pedal that starts something, and that nothing of this is heard in a rig that does not use it.
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/DrumMachine.h"
#include "../Source/engine/Engine.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace mr;
namespace
{
int bad = 0, total = 0;
void check (const std::string& what, bool ok, const std::string& more = {}) { ++total; if (! ok) ++bad; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), more.empty() ? "" : "   ", more.c_str()); }
std::string num (double v) { char b[64]; std::snprintf (b, sizeof b, "%.4g", v); return b; }
using K = NoteEvent::Kind;
NoteEvent ev (K k, int note, float v = 0.8f, int offset = 0, int channel = 0) { NoteEvent e; e.kind = k; e.note = (unsigned char) note; e.value = v; e.offset = offset; e.channel = (unsigned char) channel; return e; }

// Several of the same instrument, each on a row of its own, so that they can be told apart by the side they stand on.
RigState rigOf (const Registry& r, std::vector<std::pair<std::string, float>> rows)
{
    RigState s; int row = 0; for (const auto& [id, pan] : rows) { const auto* d = r.find (id); BlockState b; b.id = (BlockId) row + 1; b.effectId = id; b.cell = { row, 0 }; for (const auto& p : d->info.params) b.values.push_back (p.def); s.blocks.push_back (b); s.rows[(size_t) row].sink = RowSink::main; s.rows[(size_t) row].pan = pan; ++row; } return s;
}
struct Stage
{
    Engine e; std::vector<float> l, r; std::array<std::vector<float>, 2> in; int n = 256;
    Stage (const Registry& reg, RigState s) : e (reg) { e.load (std::move (s)); auto g = e.globals(); g.limiter = false; e.setGlobals (g); e.prepare (48000.0, 256); for (auto& x : in) x.assign (256, 0.0f); }
    // Returns the loudest sample of each side.
    std::pair<float, float> run (int blocks, std::vector<NoteEvent> notes = {})
    {
        std::vector<float> a ((size_t) n), b ((size_t) n); float pl = 0, pr = 0; for (int i = 0; i < blocks; ++i) { const float* ins[] { in[0].data(), in[1].data() }; float* outs[] { a.data(), b.data() }; AudioIO io; io.inputs = ins; io.numInputs = 2; io.outputs = outs; io.numOutputs = 2; io.numSamples = n; io.notes = notes.data(); io.numNotes = i == 0 ? (int) notes.size() : 0; e.process (io); if (i % 20 == 0) e.collectGarbage(); for (int k = 0; k < n; ++k) { pl = std::max (pl, std::abs (a[(size_t) k])); pr = std::max (pr, std::abs (b[(size_t) k])); } l.insert (l.end(), a.begin(), a.end()); r.insert (r.end(), b.begin(), b.end()); } return { pl, pr };
    }
    double pitch (bool right) const { const auto& x = right ? r : l; const int from = (int) x.size() - 9600; double best = -1.0; int lag = 0; for (int k = 40; k < 1600; ++k) { double both = 0, a = 1e-9, b = 1e-9; for (int i = from; i < from + 6400; i += 2) { const double u = x[(size_t) i], v = x[(size_t) (i + k)]; both += u * v; a += u * u; b += v * v; } if (const double c = both / std::sqrt (a * b); c > best + 0.02) { best = c; lag = k; } } return 69.0 + 12.0 * std::log2 (48000.0 / lag / 440.0); }
};
}

int main()
{
    Registry reg; registerAll (reg); const std::string poly = "synth.dco-six", mono = "synth.three-osc"; if (reg.find (poly) == nullptr || reg.find (mono) == nullptr) { std::printf ("FAIL  the instruments are not there\n"); return 1; }
    {
        Stage s (reg, rigOf (reg, { { mono, -1.0f }, { poly, 1.0f } })); s.e.setKeys (1, { 0, 59, 0, 0 }); s.e.setKeys (2, { 60, 127, 12, 0 });
        auto p = s.run (60, { ev (K::on, 45) }); check ("a key below the split plays the lower instrument alone", p.first > 0.01f && p.second < 1.0e-4f, num (p.first) + " " + num (p.second)); s.run (400, { ev (K::off, 45) }); p = s.run (60, { ev (K::on, 64) }); check ("one above it the other", p.second > 0.01f && p.first < 1.0e-3f, num (p.first) + " " + num (p.second)); s.run (30); { Stage t (reg, rigOf (reg, { { poly, 1.0f } })); t.run (90, { ev (K::on, 64) }); check ("  an octave higher, as it is set", std::abs (s.pitch (true) - t.pitch (true) - 12.0) < 0.3, num (s.pitch (true) - t.pitch (true))); }
        s.e.setKeys (2, { 0, 20, 0, 0 }); s.run (4); s.run (800, { ev (K::off, 64) }); p = s.run (20); check ("the range is moved while the key is down: it ends all the same", p.second < 1.0e-3f, num (p.second)); check ("what each of them costs is known", s.e.costOf (1) > 0.0f && s.e.costOf (2) > 0.0f && s.e.costOf (1) < 1.0f, num (100.0 * s.e.costOf (1)) + " % and " + num (100.0 * s.e.costOf (2)) + " %");
        s.e.setKeys (1, { 0, 50, 0, 0 }); s.e.setKeys (1, { 0, 49, 0, 0 }); s.e.undo(); check ("moving the split is one step of undo", s.e.state().blocks[0].keys == KeyZone { 0, 59, 0, 0 }, std::to_string (s.e.state().blocks[0].keys.high)); s.e.setKeys (2, { 10, 90, -5, 3 });
        std::string why; const auto text = toJson (s.e.state()); const auto again = rigFromJson (text, why); check ("kept in the rig", again && again->blocks[1].keys == KeyZone { 10, 90, -5, 3 } && again->blocks[0].keys == KeyZone { 0, 59, 0, 0 }); auto plain = rigOf (reg, { { poly, 0.0f } }); check ("a rig without ranges is written as before", toJson (plain).find ("\"keys\"") == std::string::npos);
        plain.blocks[0].keys = { 200, -4, 900, 77 }; const auto odd = rigFromJson (toJson (plain), why); check ("odd numbers are put into their range", odd && odd->blocks[0].keys == KeyZone { 127, 127, 48, 16 });
    }
    {
        // Another rig while a key is held: the old one lets go, and does not play what comes next.
        Stage s (reg, rigOf (reg, { { poly, -1.0f } })); s.run (40, { ev (K::sustain, 0, 1.0f), ev (K::on, 60) }); s.e.load (rigOf (reg, { { poly, 1.0f } })); s.run (1); auto p = s.run (900, { ev (K::on, 72) }); check ("the new rig plays", p.second > 0.01f, num (p.second)); s.l.clear(); s.r.clear(); p = s.run (60); check ("the key that was held in the old rig has ended", p.first < 1.0e-3f, num (p.first));
        p = s.run (60, { ev (K::off, 72) }); check ("  and the pedal that is still down is known to the new one", p.second > 0.01f, num (p.second)); s.run (900, { ev (K::sustain, 0, 0.0f) }); p = s.run (40); check ("  until it comes up", p.second < 1.0e-3f, num (p.second));
        Stage t (reg, rigOf (reg, { { poly, -1.0f } })); t.run (10); t.e.load (rigOf (reg, { { poly, 1.0f } })); t.run (2); p = t.run (100, { ev (K::on, 64) }); check ("a key after the change is heard once, not in both rigs", p.first < 1.0e-4f && p.second > 0.01f, num (p.first) + " " + num (p.second));
    }
    {
        Stage s (reg, rigOf (reg, { { poly, 0.0f } })); int came = -1, times = 0; s.e.onKeys ([&] (int c) { came = c; ++times; }); Binding b; b.source = Binding::Source::midiCc; b.sourceIndex = 80; b.target = Binding::Target::keys; b.param = 2; s.e.setBinding (b); s.e.moveControl (Binding::Source::midiCc, 80, 1.0f); s.e.moveControl (Binding::Source::midiCc, 80, 1.0f); s.e.moveControl (Binding::Source::midiCc, 80, 0.0f); check ("a pedal gives its command once each time it is pressed", came == 2 && times == 1); std::string why; const auto r = rigFromJson (toJson (s.e.state()), why); check ("  and is kept in the rig", r && r->bindings.size() == 1 && r->bindings[0].target == Binding::Target::keys && r->bindings[0].param == 2);
        bool heard = true; s.run (100); const auto c = s.e.clock (heard); check ("the beat can be asked for", ! heard && c.playing && std::abs (c.ppq - 100 * 256 / 48000.0 * 2.0) < 1.0e-6, num (c.ppq)); s.e.drums().start(); s.run (10); s.e.clock (heard); check ("  and whether the drums follow it", heard);
    }
    {
        // Many events in one block: nothing hangs.
        Stage s (reg, rigOf (reg, { { poly, 0.0f } })); std::vector<NoteEvent> many; for (int i = 0; i < 300; ++i) many.push_back (ev (K::bend, 0, 0.001f * (float) i, i / 2)); for (int i = 30; i < 100; ++i) many.push_back (ev (K::on, i, 0.8f, 160)); for (int i = 30; i < 100; ++i) many.push_back (ev (K::off, i, 0.0f, 200)); s.run (1, many); s.run (900); const auto p = s.run (20); check ("three hundred wheels and seventy keys in one block: silence afterwards", p.first < 1.0e-3f, num (p.first));
    }
    std::printf ("\n%d checks, %d failed\n", total, bad); return bad ? 1 : 0;
}
