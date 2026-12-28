// Every instrument is played: does it sound where the key says, does it stop, does it survive anything that hands and
// pedals can do. One instrument alone: SynthTest <part of its id>. What makes each of them itself is in its own test.
#ifdef MR_SYNTH_REGISTER          // while one is being written: its own function fills the list
#include "../Source/dsp/core/Effect.h"
namespace mr::synth { void MR_SYNTH_REGISTER (mr::Registry&); }
static void fill (mr::Registry& r) { mr::synth::MR_SYNTH_REGISTER (r); }
#else
#include "../Source/dsp/Catalog.h"
static void fill (mr::Registry& r) { mr::registerAll (r); }
#endif
#include "bench/AllocationHooks.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0; long long taken = 0;      // memory asked for while playing
void check (const std::string& who, const char* what, bool ok, double value = 0.0) { ++checks; if (! ok) { ++bad; std::printf ("FAIL  %-26s %s  %.4g\n", who.c_str(), what, value); } }
NoteEvent on (int note, float hard = 0.8f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; return e; }
NoteEvent off (int note) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; return e; }
NoteEvent other (NoteEvent::Kind k, float v = 0.0f) { NoteEvent e; e.kind = k; e.value = v; return e; }
struct At { int at; NoteEvent e; };
struct Sound { std::vector<float> l, r; double peak (int a, int b) const { double p = 0.0; for (int i = a; i < b && i < (int) l.size(); ++i) p = std::max ({ p, (double) std::abs (l[(size_t) i]), (double) std::abs (r[(size_t) i]) }); return p; } double rms (int a, int b) const { double s = 0.0; for (int i = a; i < b; ++i) s += 0.5 * ((double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i]); return std::sqrt (s / std::max (1, b - a)); } bool finite() const { for (size_t i = 0; i < l.size(); ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return false; return true; } };
Sound play (Effect& fx, const std::vector<At>& what, int total, int block = 256, float input = 0.0f)
{
    Sound s; s.l.assign ((size_t) total, input); s.r.assign ((size_t) total, input); std::vector<NoteEvent> now; size_t next = 0; Transport t; t.bpm = 120.0; t.playing = true;
    for (int at = 0; at < total; at += block)
    {
        const int n = std::min (block, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = what[next].at - at; ++next; }
        Block b; b.left = s.l.data() + at; b.right = s.r.data() + at; b.numSamples = n; b.transport = t; b.notes = now.data(); b.numNotes = (int) now.size(); { bench::AllocationWatch w; fx.process (b); taken += w.count(); } t.ppq += n * t.bpm / 60.0 / kRate;
    }
    return s;
}
// Pitch by the best match with itself, near what is expected: also right when the fundamental is weak.
double pitchOf (const std::vector<float>& x, int from, int n, double expected)
{
    double best = -1.0, at = 0.0; std::vector<double> c; const int lo = (int) (kRate / (expected * 1.09)), hi = (int) std::ceil (kRate / (expected / 1.09)); for (int lag = lo; lag <= hi; ++lag) { double s = 0.0, a = 0.0, b = 0.0; for (int i = 0; i < n; ++i) { const double u = x[(size_t) (from + i)], v = x[(size_t) (from + i + lag)]; s += u * v; a += u * u; b += v * v; } c.push_back (s / std::sqrt (a * b + 1e-20)); if (c.back() > best) { best = c.back(); at = lag; } }
    const int i = (int) at - lo; if (i > 0 && i + 1 < (int) c.size()) { const double p = c[(size_t) i - 1], q = c[(size_t) i], r = c[(size_t) i + 1], d = p - 2 * q + r; if (std::abs (d) > 1e-12) at += 0.5 * (p - r) / d; } return kRate / at;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : ""; Registry registry; fill (registry); int played = 0;
    for (const auto& d : registry.all())
    {
        const auto& info = d->info; if (! info.instrument || info.id.find (part) == std::string::npos) continue; ++played; taken = 0; const auto& id = info.id; const int second = (int) kRate;
        const auto fresh = [&] { auto fx = d->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info.params.size(); ++i) fx->setParameter ((int) i, info.params[i].def); fx->reset(); return fx; };
        { auto fx = fresh(); const auto s = play (*fx, {}, second / 2, 256, 0.25f); bool same = true; for (const float x : s.l) same = same && x == 0.25f; check (id, "without a key what comes in passes on untouched", same); }
        { auto fx = fresh(); const auto s = play (*fx, { { 1000, on (57) }, { 1000 + second, off (57) } }, 4 * second); check (id, "not before the key", s.peak (0, 1000) == 0.0); const double loud = 20.0 * std::log10 (s.rms (1000 + second / 10, 1000 + second) + 1e-9); check (id, "loudness of one key at its defaults, dBFS rms (-30 to -10)", loud > -30.0 && loud < -10.0, loud); check (id, "peak below 1", s.peak (0, 4 * second) < 1.0, s.peak (0, 4 * second));
          if (id != "synth.eight-drones") for (const int note : { 33, 45, 57, 69, 81 }) { auto fy = fresh(); const auto y = play (*fy, { { 0, on (note) } }, second); const double want = 440.0 * std::exp2 ((note - 69) / 12.0), got = pitchOf (y.l, second / 3, second / 4, want), cents = 1200.0 * std::log2 (got / want); check (id, "in tune, cents (within 12)", std::abs (cents) < 12.0, cents); } }
        { auto fx = fresh(); const auto s = play (*fx, { { 0, on (48) }, { 100, on (55) }, { 200, on (64) }, { second, other (NoteEvent::Kind::allOff) } }, 22 * second); check (id, "silent 20 s after all keys were let go, dBFS", s.peak (21 * second, 22 * second) < 1.0e-4, 20.0 * std::log10 (s.peak (21 * second, 22 * second) + 1e-12)); }
        { auto fx = fresh(); const auto s = play (*fx, { { 0, other (NoteEvent::Kind::sustain, 1.0f) }, { 10, on (60) }, { second / 4, off (60) }, { 2 * second, other (NoteEvent::Kind::sustain, 0.0f) } }, 14 * second), t = play (*fresh(), { { 10, on (60) }, { second / 4, off (60) } }, 3 * second); check (id, "the pedal holds a key that was let go, dB more", 20.0 * std::log10 ((s.rms (second, 2 * second) + 1e-9) / (t.rms (second, 2 * second) + 1e-9)) > -0.5, 20.0 * std::log10 ((s.rms (second, 2 * second) + 1e-9) / (t.rms (second, 2 * second) + 1e-9))); check (id, "and lets it go", s.peak (13 * second, 14 * second) < 0.01, s.peak (13 * second, 14 * second)); }
        { auto a = fresh(), b = fresh(); const std::vector<At> what { { 77, on (50) }, { 5000, on (57) }, { 12001, off (50) }, { 20000, other (NoteEvent::Kind::bend, 1.0f) }, { 30000, off (57) } }; const auto x = play (*a, what, second, 512), y = play (*b, what, second, 37); double off_ = 0.0; for (size_t i = 0; i < x.l.size(); ++i) off_ = std::max (off_, (double) std::abs (x.l[i] - y.l[i])); check (id, "the same in blocks of another size, largest difference", off_ < 0.02, off_); }
        { std::mt19937 q (7); auto fx = fresh(); std::vector<At> w; int at = 0; for (int i = 0; i < 700; ++i) { at += (int) (q() % 900); const int k = (int) (q() % 12), n = 24 + (int) (q() % 80); w.push_back ({ at, k < 6 ? on (n, (float) (q() % 100) / 100.0f) : k < 9 ? off (n) : k == 9 ? other (NoteEvent::Kind::bend, (float) ((int) (q() % 25) - 12)) : k == 10 ? other (NoteEvent::Kind::modulation, (float) (q() % 100) / 100.0f) : other (NoteEvent::Kind::sustain, (float) (q() % 2)) }); }
          const auto s = play (*fx, w, at + second); check (id, "wild playing stays finite", s.finite()); check (id, "and below 4", s.peak (0, at + second) < 4.0, s.peak (0, at + second)); const auto t = play (*fx, { { 0, other (NoteEvent::Kind::sustain, 0.0f) }, { 1, other (NoteEvent::Kind::allOff) } }, 21 * second); check (id, "no key hangs afterwards, dBFS", t.peak (20 * second, 21 * second) < 1.0e-4, 20.0 * std::log10 (t.peak (20 * second, 21 * second) + 1e-12)); }
        { for (size_t i = 0; i < info.params.size(); ++i) for (const float v : { info.params[i].min, info.params[i].max }) { auto fx = fresh(); fx->setParameter ((int) i, v); const auto s = play (*fx, { { 0, on (45, 1.0f) }, { 200, on (52, 1.0f) }, { 400, on (60, 1.0f) }, { second / 2, off (45) } }, second); check (id, (info.params[i].id + " at its end stays finite and below 4").c_str(), s.finite() && s.peak (0, second) < 4.0, s.peak (0, second)); }
          std::mt19937 q (3); auto fx = fresh(); double top = 0.0; bool fine = true; for (int k = 0; k < 40; ++k) { for (size_t i = 0; i < info.params.size(); ++i) { const auto& p = info.params[i]; float v = p.min + (p.max - p.min) * (float) (q() % 1000) / 999.0f; if (p.unit == Unit::choice || p.unit == Unit::onOff) v = std::round (v); fx->setParameter ((int) i, v); } const auto s = play (*fx, { { 0, on (36 + k) }, { 9000, off (36 + k) } }, 12000); top = std::max (top, s.peak (0, 12000)); fine = fine && s.finite(); } check (id, "any setting stays finite and below 6", fine && top < 6.0, top); }
        { auto fx = fresh(); std::vector<At> chord; for (const int n : { 45, 52, 57, 60, 64, 67, 71, 76 }) chord.push_back ({ 0, on (n) }); const auto t0 = std::chrono::steady_clock::now(); play (*fx, chord, 5 * second); const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 5.0 * 100.0; std::printf ("      %-26s %4.1f %% of a core with eight keys\n", id.c_str(), load); check (id, "load below 25 %", load < 25.0, load); }
        for (const double rate : { 44100.0, 96000.0 }) { auto fx = d->create(); fx->prepare (rate, 512); for (size_t i = 0; i < info.params.size(); ++i) fx->setParameter ((int) i, info.params[i].def); fx->reset(); const auto s = play (*fx, { { 0, on (57) } }, second); check (id, "sounds at other sample rates", s.finite() && s.rms (second / 4, second / 2) > 0.01, s.rms (second / 4, second / 2)); }
        check (id, "asks for no memory while playing", taken == 0, (double) taken);
    }
    std::printf ("%d instruments, %d checks, %d failed\n", played, checks, bad); return bad > 0 || played == 0 ? 1 : 0;
}
