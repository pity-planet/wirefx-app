// Which dials do nothing while a switch of the same effect stands where it stands: those of channel 1 while channel 3 plays, those of
// one machine while another one runs. Found by playing: a dial that changes no sample from one end to the other is asleep there.
// Instruments are left out: they have pages of their own, and it would take hours.
//   Relevance [beginning of an id] > Source/plugin/RelevanceTable.inc        after new effects have come
#include "../Source/dsp/Catalog.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; constexpr int kBlock = 256, kMost = 300;      // 1.6 s
// What rings on needs time to show it; the others say in a quarter of a second what a dial does, and amplifiers are slow to play.
int blocksOf (const EffectDef& d) { const auto& id = d.info.id; for (const char* f : { "amp.", "drive.", "fuzz.", "cab.", "filter.", "dynamics." }) if (id.rfind (f, 0) == 0) return 56; return kMost; }
using Sound = std::vector<float>;
bool isDiscrete (const ParamSpec& s) noexcept { return s.unit == Unit::choice || s.unit == Unit::onOff; }

// Two plucked chords, or the same keys for an instrument.
const Sound& chords()
{
    static const Sound s = [] { Sound x ((size_t) (kBlock * kMost)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kRate, at = t < 0.15 ? t : t < 0.5 ? t - 0.15 : t - 0.5; double v = 0.0; for (const double f : { 110.0, 164.8, 220.0, 329.6 }) for (int k = 1; k < 7; ++k) v += std::sin (6.283185307 * f * k * at) / k * std::exp (-at * (2.0 + k)); x[i] = (float) (0.11 * v * std::min (1.0, at * 400.0) * (t < 1.0 ? 1.0 : 0.0)); } return x; }();
    return s;
}
// One voice that is a little out of tune, for what follows a pitch.
const Sound& voice()
{
    static const Sound s = [] { Sound x ((size_t) (kBlock * kMost)); double at = 0.0; for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kRate, f = t < 0.7 ? 224.5 : 171.0; at += 6.283185307 * f / kRate; double v = 0.0; for (int k = 1; k < 9; ++k) v += std::sin (k * at) / k; x[i] = (float) (0.2 * v * std::min (1.0, t * 50.0) * (t < 1.4 ? 1.0 : 0.0)); } return x; }();
    return s;
}
const Sound& phrase (const EffectDef& d) { return d.info.id.rfind ("vocal.", 0) == 0 || d.info.id.rfind ("pitch.", 0) == 0 ? voice() : chords(); }
struct Player
{
    explicit Player (const EffectDef& d, const std::vector<float>& values) : def (d), fx (d.create()) { fx->prepare (kRate, kBlock); for (size_t i = 0; i < values.size(); ++i) fx->setParameter ((int) i, values[i]); fx->reset(); for (size_t i = 0; i < values.size(); ++i) fx->setParameter ((int) i, values[i]); }
    void next (float* l, float* r)
    {
        const auto& x = phrase (def); for (int i = 0; i < kBlock; ++i) l[i] = r[i] = x[(size_t) (at * kBlock + i)]; Block b; b.left = l; b.right = r; b.numSamples = kBlock; b.transport.bpm = 120.0; b.transport.playing = true; b.transport.ppq = at * kBlock / kRate * 2.0;
        std::array<NoteEvent, 6> notes {}; int n = 0; if (def.info.instrument && (at == 2 || at == 100 || at == 120)) for (const int k : { 48, 55, 64 }) { auto& e = notes[(size_t) n++]; e.kind = at == 100 ? NoteEvent::Kind::off : NoteEvent::Kind::on; e.note = (unsigned char) k; e.value = at == 100 ? 0.0f : 0.8f; } b.notes = notes.data(); b.numNotes = n;
        fx->process (b); ++at;
    }
    const EffectDef& def; std::unique_ptr<Effect> fx; int at = 0;
};
Sound play (const EffectDef& d, const std::vector<float>& v) { Player p (d, v); const int blocks = blocksOf (d); Sound out ((size_t) (2 * kBlock * blocks)); for (int k = 0; k < blocks; ++k) p.next (out.data() + 2 * k * kBlock, out.data() + (2 * k + 1) * kBlock); return out; }
bool same (const EffectDef& d, const std::vector<float>& v, const Sound& as, float least) { Player p (d, v); std::array<float, kBlock> l, r; for (int k = 0, blocks = blocksOf (d); k < blocks; ++k) { p.next (l.data(), r.data()); const float* a = as.data() + 2 * k * kBlock; for (int i = 0; i < kBlock; ++i) if (! (std::abs (l[(size_t) i] - a[i]) <= least && std::abs (r[(size_t) i] - a[kBlock + i]) <= least)) return false; } return true; }

std::vector<std::string> look (const EffectDef& d)
{
    std::vector<std::string> rows; const auto& ps = d.info.params; std::vector<float> home; for (const auto& p : ps) home.push_back (p.def);
    for (size_t g = 0; g < ps.size(); ++g)
    {
        if (! isDiscrete (ps[g]) || ps[g].max - ps[g].min > 24.0f) continue; const int first = (int) ps[g].min, count = (int) (ps[g].max - ps[g].min) + 1; std::vector<std::vector<bool>> asleep ((size_t) count, std::vector<bool> (ps.size(), false));
        for (int c = 0; c < count; ++c)
        {
            auto v = home; v[g] = (float) (first + c); const auto base = play (d, v); float top = 0.0f; for (const float x : base) top = std::max (top, std::abs (x)); const float least = 1.0e-7f + 1.0e-5f * top; if (! same (d, v, base, least)) return {};      // it never plays the same twice
            for (size_t p = 0; p < ps.size(); ++p)
            {
                if (p == g) continue; bool quiet = true; auto w = v; std::vector<float> ways; if (isDiscrete (ps[p])) { for (float x = ps[p].min; x <= ps[p].max && ways.size() < 9; x += 1.0f) if (x != home[p]) ways.push_back (x); } else ways = { ps[p].min, ps[p].max, 0.5f * (ps[p].min + ps[p].max) };
                for (const float x : ways) { w[p] = x; if (! same (d, w, base, least)) { quiet = false; break; } } asleep[(size_t) c][p] = quiet;
            }
        }
        for (int c = 0; c < count; ++c)
        {
            std::string ids; for (size_t p = 0; p < ps.size(); ++p) if (asleep[(size_t) c][p] && std::any_of (asleep.begin(), asleep.end(), [p] (const auto& a) { return ! a[p]; }) && p != g) ids += (ids.empty() ? "" : " ") + ps[p].id;
            if (! ids.empty()) rows.push_back ("{ \"" + d.info.id + "\", \"" + ps[g].id + "\", " + std::to_string (first + c) + ", \"" + ids + "\" },");
        }
    }
    return rows;
}
} // namespace

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const std::string only = argc > 1 ? argv[1] : ""; std::vector<const EffectDef*> all; for (const auto& d : reg.all()) if (d->info.id.rfind (only, 0) == 0 && ! d->info.instrument && d->info.id.rfind ("file.", 0) != 0 && d->info.id != "cab.file-loader") all.push_back (d.get());
    std::vector<std::vector<std::string>> found (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> hands; chords(); voice();
    for (unsigned t = 0; t < std::max (1u, std::thread::hardware_concurrency() * 3 / 4); ++t) hands.emplace_back ([&] { for (size_t i; (i = next++) < all.size();) { try { found[i] = look (*all[i]); std::fprintf (stderr, "%s\n", all[i]->info.id.c_str()); } catch (...) {} } }); for (auto& h : hands) h.join();
    size_t rows = 0; for (const auto& f : found) for (const auto& r : f) { std::printf ("%s\n", r.c_str()); ++rows; } std::fprintf (stderr, "%zu effects, %zu rows\n", all.size(), rows);
}
