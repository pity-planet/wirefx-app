// What makes the card sampler itself: bytes at a clock that follows the key. The numbers it is held to come from the
// theory of such a converter and from published facts: 16384 bytes on a card, the length of a recording 16.4 / rate.
#include "../Source/dsp/effects/synth/Instrument.h"
namespace mr::synth { void addSampleKeys (mr::Registry&); }
#ifdef MR_SYNTH_ALONE
#include "../Source/dsp/effects/synth/SampleKeys.cpp"
#endif
#include "bench/AllocationHooks.h"

#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kTau = 6.283185307179586; int bad = 0;
void check (const char* what, bool ok, double value) { std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what, value); if (! ok) ++bad; }
double db (double x) { return 20.0 * std::log10 (x + 1.0e-12); }
void wav (const std::string& path, const std::vector<std::vector<float>>& c, int rate)
{
    std::ofstream f (path, std::ios::binary); const auto u32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); }; const auto u16 = [&] (int v) { const auto s = (uint16_t) v; f.write ((const char*) &s, 2); };
    const auto n = (uint32_t) c[0].size(), w = (uint32_t) c.size(); f.write ("RIFF", 4); u32 (36 + n * w * 4); f.write ("WAVEfmt ", 8); u32 (16); u16 (3); u16 ((int) w); u32 ((uint32_t) rate); u32 ((uint32_t) rate * w * 4); u16 ((int) w * 4); u16 (32); f.write ("data", 4); u32 (n * w * 4);
    for (uint32_t i = 0; i < n; ++i) for (const auto& x : c) f.write ((const char*) &x[i], 4);
}
struct At { int at; NoteEvent e; };
NoteEvent on (int note, float hard = 1.0f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; return e; }
NoteEvent other (NoteEvent::Kind k, float v = 0.0f, int note = 60) { NoteEvent e; e.kind = k; e.value = v; e.note = (unsigned char) note; return e; }
struct Rig
{
    Registry r; const EffectDef* d = nullptr; std::unique_ptr<Effect> fx; long long taken = 0; std::vector<float> l, rr;
    Rig() { synth::addSampleKeys (r); d = r.find ("synth.sample-keys"); fx = d->create(); fx->prepare (kRate, 256); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); set ("keylevel", 0); set ("spread", 0); fx->reset(); }
    void set (const std::string& id, float v) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, v); return; } std::printf ("no %s\n", id.c_str()); ++bad; }
    std::string load (const std::string& p) { std::string e; return fx->loadResource (p, e) ? "" : e; }
    void play (const std::vector<At>& what, int total) { l.assign ((size_t) total, 0.0f); rr = l; size_t next = 0; std::vector<NoteEvent> now; now.reserve (64); for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = what[next].at - at; ++next; } Block b; b.left = l.data() + at; b.right = rr.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); { bench::AllocationWatch w; fx->process (b); taken += w.count(); } fx->collectGarbage(); } }
};
using Bins = std::vector<double>;
constexpr int kSize = 65536;
Bins spectrum (const std::vector<float>& x, int from)
{
    std::vector<std::complex<double>> a ((size_t) kSize); double sum = 0.0;
    for (int i = 0; i < kSize; ++i) { const double t = kTau * i / kSize, w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t); sum += w; int j = 0; for (int b = 0; b < 16; ++b) j |= ((i >> b) & 1) << (15 - b); a[(size_t) j] = w * x[(size_t) (from + i)]; }
    for (int n = 2; n <= kSize; n *= 2) for (int k = 0; k < n / 2; ++k) { const auto w = std::polar (1.0, -kTau * k / n); for (int i = k; i < kSize; i += n) { const auto u = a[(size_t) i], v = w * a[(size_t) (i + n / 2)]; a[(size_t) i] = u + v; a[(size_t) (i + n / 2)] = u - v; } }
    Bins m; for (int i = 0; i <= kSize / 2; ++i) m.push_back (2.0 * std::abs (a[(size_t) i]) / sum); return m;
}
double line (const Bins& m, double hz) { const int k = (int) std::lround (hz * kSize / kRate); double p = 0.0; for (int i = std::max (0, k - 3); i <= std::min (kSize / 2, k + 3); ++i) p = std::max (p, m[(size_t) i]); return p; }
// The largest line that is none of the expected ones.
double strange (const Bins& m, const std::vector<double>& known, double upTo = 20000.0) { double p = 0.0; for (int i = 20; i < upTo * kSize / kRate; ++i) { bool k = false; for (const double f : known) k = k || std::abs (i - f * kSize / kRate) < 8.0; if (! k) p = std::max (p, m[(size_t) i]); } return p; }
std::vector<float> tone (double hz, double seconds, int rate, int partials = 1, double first = 1.0) { std::vector<float> x ((size_t) (seconds * rate)); for (int k = 1; k <= partials; ++k) if (k * hz < 0.45 * rate) for (size_t i = 0; i < x.size(); ++i) x[i] += (float) ((k == 1 ? first : 1.0) * 0.5 / k * std::sin (kTau * k * hz * (double) i / rate + k * k)); return x; }
} // namespace

int main()
{
    const auto dir = std::filesystem::temp_directory_path() / "mr-sample-keys-test"; std::filesystem::create_directories (dir); const auto at = [&] (const char* n) { return (dir / n).string(); };
    const double c4 = synth::hertz (60);
    {   // --- the clock: images where they belong, moving with the key ---
        wav (at ("sine.wav"), { tone (c4 * 4, 4.0, 48000) }, 48000); double worst = 0.0, foreign = 0.0, noise = 0.0, atC6 = 0.0;
        for (const int key : { 72, 79, 84, 96 })            // root C6: the sine is that key
        {
            Rig g; if (! g.load (at ("sine.wav")).empty()) ++bad; g.set ("filter", 20000); g.set ("track", 0); g.set ("converter", 1); g.set ("rate", 12000); g.set ("loop", 1); g.play ({ { 0, on (key) } }, 90000);
            const double turn = std::exp2 ((key - 84) / 12.0), f = c4 * 4 * turn, clock = 12000.0 * turn; const auto m = spectrum (g.l, 9000); const double base = line (m, f); std::vector<double> known { f };
            for (int k = 1; k < 9; ++k) for (const int s : { -1, 1 }) { const double h = k * clock + s * f; known.push_back (h); if (h < 12000.0) { const double want = db (f / h), got = db (line (m, h) / base); worst = std::max (worst, std::abs (got - want)); } }
            foreign = std::max (foreign, strange (m, known) / base); if (key == 84) atC6 = strange (m, known) / base;
            if (key == 84) { Rig e; e.load (at ("sine.wav")); e.set ("filter", 20000); e.set ("rate", 32000); e.set ("loop", 1); e.play ({ { 0, on (84) } }, 90000); const auto x = spectrum (e.l, 9000); double p = 0.0; const double q = line (x, f); for (int i = 20; i < 16000 * kSize / kRate; ++i) if (std::abs (i - f * kSize / kRate) > 10.0) p += x[(size_t) i] * x[(size_t) i] / 2.0044; noise = db (q / std::sqrt (p)); }
        }
        check ("images of the held steps, largest distance from f / (k clock +- f), dB", worst < 0.5, worst);
        check ("anything that is neither tone nor image, C5 to C7, dB below the tone", db (foreign) < -60.0, db (foreign)); check ("  the same at C6", db (atC6) < -60.0, db (atC6));
        check ("8 bits: tone to noise below 16 kHz, dB (49.9 in theory)", std::abs (noise - 49.9) < 3.0, noise);
    }
    {   // --- the filter follows the clock ---
        double level[2] {}; for (const int k : { 0, 1 }) { Rig g; g.load (at ("sine.wav")); g.set ("converter", 1); g.set ("rate", 6000); g.set ("filter", 2500); g.set ("loop", 1); const int key = k == 0 ? 72 : 91; g.play ({ { 0, on (key) } }, 90000); const double turn = std::exp2 ((key - 84) / 12.0); const auto m = spectrum (g.l, 9000); level[k] = db (line (m, (6000.0 - c4 * 4) * turn) / line (m, c4 * 4 * turn)); }
        check ("the first image stays as far below the tone over 19 keys, difference in dB", std::abs (level[0] - level[1]) < 2.5, level[0] - level[1]);
        double g3[3] {}; int i = 0; for (const float fc : { 20000.0f, 1046.5f, 261.6f }) { Rig g; g.load (at ("sine.wav")); g.set ("converter", 2); g.set ("filter", fc); g.set ("loop", 1); g.play ({ { 0, on (84) } }, 90000); g3[i++] = db (line (spectrum (g.l, 9000), c4 * 4)); }
        check ("the corner is 3 dB down", std::abs (g3[1] - g3[0] + 3.0) < 0.3, g3[1] - g3[0]); check ("two octaves above it 48 dB (four poles)", std::abs (g3[2] - g3[0] + 48.0) < 1.0, g3[2] - g3[0]);
    }
    {   // --- clean ---
        wav (at ("rich.wav"), { tone (c4, 3.0, 48000, 80) }, 48000); double worst[2] { -200.0, -200.0 }; for (const int looped : { 0, 1 }) for (const int key : { 41, 67, 73, 84 }) { Rig g; g.load (at ("rich.wav")); g.set ("converter", 2); g.set ("filter", 20000); g.set ("loop", (float) (1 + looped)); g.set ("looplength", 20); const int from = looped != 0 ? 60000 : 1000; g.play ({ { 0, on (key) } }, from + 70000); if (looped == 0 && key == 84) continue; const double f = synth::hertz (key); std::vector<double> known; for (int k = 1; k * f < 24000.0; ++k) known.push_back (k * f); const auto m = spectrum (g.l, from); worst[looped] = std::max (worst[looped], db (strange (m, known, 18000.0) / line (m, f))); }
        check ("clean, a full spectrum up to C#5: the largest foreign line, dB", worst[0] < -80.0, worst[0]); check ("  and up to C6 through a loop", worst[1] < -60.0, worst[1]);
    }
    {   // --- the card holds 16384 bytes ---
        double worst = 0.0; for (const float rate : { 8000.0f, 16000.0f, 30000.0f }) for (const int key : { 60, 67 }) { Rig g; g.load (at ("rich.wav")); g.set ("memory", 1); g.set ("rate", rate); g.set ("loop", 1); g.play ({ { 0, on (key) } }, 144000); int last = 0; for (int i = 0; i < 144000; ++i) if (std::abs (g.l[(size_t) i]) > 1.0e-3) last = i; const double want = 16384.0 / rate / std::exp2 ((key - 60) / 12.0); worst = std::max (worst, std::abs (last / kRate - want)); } check ("length of a card at 8, 16 and 30 kHz against 16384 / rate, largest difference in ms", worst * 1000.0 < 4.0, worst * 1000.0);
    }
    {   // --- the key is found ---
        double worst = 0.0; for (const double note : { 28.0, 33.3, 45.0, 57.0, 60.4, 69.0, 81.0, 91.0 }) for (const int rate : { 44100, 96000 }) { wav (at ("key.wav"), { tone (synth::hertz (note), 1.0, rate, 12, note < 60 ? 0.15 : 1.0) }, rate); Rig g; g.load (at ("key.wav")); g.play ({}, 512); const double got = g.fx->readout (0); if (std::abs (got - note) * 100.0 > 3.0) std::printf ("      %g at %d: %g\n", note, rate, got); worst = std::max (worst, std::abs (got - note) * 100.0); }
        check ("root found from E1 to G6, fundamental weak below C4, cents off", worst < 3.0, worst);
        std::mt19937 q (4); std::vector<float> n (48000); for (auto& v : n) v = (float) ((q() % 2001) / 1000.0 - 1.0) * 0.4f; wav (at ("noise.wav"), { n }, 48000); Rig g; g.load (at ("noise.wav")); g.play ({}, 512); check ("noise has none: C4", g.fx->readout (0) == 60.0f, g.fx->readout (0));
        g.set ("root", 1.0f + 45 - 24); g.play ({}, 512); check ("the player's word goes first", g.fx->readout (0) == 45.0f, g.fx->readout (0));
    }
    {   // --- refusals, each with its reason ---
        Rig g; wav (at ("long.wav"), { std::vector<float> (31 * 8000, 0.1f) }, 8000); wav (at ("three.wav"), std::vector<std::vector<float>> (3, std::vector<float> (4000, 0.2f)), 8000); wav (at ("silent.wav"), { std::vector<float> (8000, 0.0f) }, 8000); { std::ofstream f (at ("text.wav")); f << "nothing of the kind, and long enough to be looked at"; }
        int refused = 0; for (const char* f : { "long.wav", "three.wav", "silent.wav", "text.wav", "missing.wav" }) { const auto e = g.load (at (f)); std::printf ("      %s\n", e.c_str()); refused += e.empty() ? 0 : 1; } check ("five files refused", refused == 5, refused);
    }
    {   // --- reverse, exchange under held keys, loops ---
        std::vector<float> x = tone (c4, 1.0, 48000); for (size_t i = 0; i < x.size(); ++i) x[i] *= (float) std::exp (-(double) i / 8000.0); wav (at ("fall.wav"), { x }, 48000); Rig g; g.load (at ("fall.wav")); g.set ("loop", 1); g.set ("reverse", 1); g.play ({ { 0, on (60) } }, 48000); double a = 0.0, b = 0.0; for (int i = 1000; i < 11000; ++i) a += g.l[(size_t) i] * g.l[(size_t) i]; for (int i = 36000; i < 46000; ++i) b += g.l[(size_t) i] * g.l[(size_t) i]; check ("reversed: louder at the end, dB", 10.0 * std::log10 (b / (a + 1.0e-12)) > 20.0, 10.0 * std::log10 (b / (a + 1.0e-12)));
        Rig h; double top = 0.0; const char* const files[] { "rich.wav", "fall.wav", "noise.wav" }; for (int k = 0; k < 12; ++k) { h.load (k % 4 == 3 ? "" : at (files[k % 3])); h.play ({ { 10, on (50 + k) }, { 500, on (62 + k) } }, 6000); for (const float v : h.l) top = std::max (top, (double) std::abs (v)); } h.play ({ { 0, other (NoteEvent::Kind::allOff) } }, 4000); double rest = 0.0; for (int i = 1000; i < 4000; ++i) rest = std::max (rest, (double) std::abs (h.l[(size_t) i])); check ("files exchanged under sixteen keys: peak below 3", top < 3.0, top); check ("and silent after allOff", rest == 0.0, rest); check ("nothing asked for while playing", h.taken == 0 && g.taken == 0, (double) h.taken);
        // Loop points turned under a held key: no step larger than the sound itself makes.
        Rig s; s.load (at ("rich.wav")); s.set ("converter", 2); s.set ("loop", 2); s.set ("filter", 1500); s.play ({ { 0, on (60) } }, 24000); const auto steepest = [&] { double d = 0.0; for (size_t i = 1; i < s.l.size(); ++i) d = std::max (d, (double) std::abs (s.l[i] - s.l[i - 1])); return d; }; const double calm = steepest(); double moved = 0.0; for (int k = 0; k < 60; ++k) { s.set ("loopstart", (float) (k * 37 % 90)); s.set ("looplength", (float) (2 + k * 53 % 60)); s.play ({}, 3000); moved = std::max (moved, steepest()); } check ("loop points turned under a key: steepest step against a quiet loop", moved < 1.6 * calm, moved / calm);
    }
    std::error_code ec; std::filesystem::remove_all (dir, ec); std::printf ("%d failed\n", bad); return bad > 0 ? 1 : 0;
}
