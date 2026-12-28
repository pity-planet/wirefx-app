// Tonal Recall, CXM 1978, Preamp MkII, Brothers and Gravitas: what their manuals say each control does, measured. Figures that
// are printed there stand in the names; nothing here is held against a recording.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kTwoPi = 6.283185307179586; using Samples = std::vector<float>; using Values = std::vector<std::pair<const char*, double>>;
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-84s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
void yes (const std::string& name, bool ok) { ++total; failed += ok ? 0 : 1; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str()); }
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }

struct Box
{
    explicit Box (const char* id, const Values& to = {}, int block = 64) : size (block) { static const Registry all = [] { Registry r; registerAll (r); return r; }(); def = all.find (id); fx = def->create(); fx->prepare (kFs, 64); set (to); }
    void set (const Values& to) { for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("FAIL no control %s\n", id.c_str()); ++failed; }
    Samples run (const Samples& x) { auto l = x, r = x; for (size_t i = 0; i < l.size(); i += (size_t) size) { Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min ((size_t) size, l.size() - i); b.transport.bpm = 120.0; fx->process (b); } return l; }
    const EffectDef* def; std::unique_ptr<Effect> fx; int size;
};
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::min (1.0, (double) i / 240.0) * std::sin (kTwoPi * hz * (double) i / kFs)); return x; }
Samples burst (double hz, double peak, double sounds, double seconds) { auto x = sine (hz, peak, sounds); for (size_t i = 0; i < 240; ++i) x[x.size() - 1 - i] *= (float) i / 240.0f; x.resize ((size_t) (seconds * kFs), 0.0f); return x; }
double level (const Samples& x, double from, double to) { double e = 1.0e-24; const size_t a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs)); for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / (double) (b - a)); }
double peak (const Samples& x) { double p = 0.0; for (float v : x) p = std::isfinite (v) ? std::max (p, (double) std::abs (v)) : 1.0e9; return p; }
double line (const Samples& x, double hz, double from, double to) { std::complex<double> s; double w = 0.0; const size_t a = (size_t) (from * kFs), n = std::min (x.size(), (size_t) (to * kFs)) - a; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (kTwoPi * ((double) i + 0.5) / (double) n); s += h * (double) x[a + i] * std::polar (1.0, -kTwoPi * hz * (double) i / kFs); w += h; } return db (2.0 * std::abs (s) / w); }
double gain (Box& b, double hz, double amp = 1.0e-3) { const auto x = sine (hz, amp, 0.8); return line (b.run (x), hz, 0.5, 0.8) - line (x, hz, 0.5, 0.8); }
// Where the loudest place of a stretch lies, in ms.
double loudest (const Samples& x, double from, double to) { size_t at = 0; double most = 0.0; for (size_t i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i) if (std::abs (x[i]) > most) { most = std::abs (x[i]); at = i; } return 1000.0 * (double) at / kFs; }
// How long a tail needs for 20 dB, in seconds, by its level in steps of 50 ms.
double falls (const Samples& x, double from) { const double top = level (x, from, from + 0.1); for (double t = from; t + 0.1 < (double) x.size() / kFs; t += 0.05) if (level (x, t, t + 0.1) < top - 20.0) return t - from; return 99.0; }

void tonalRecall()
{
    std::puts ("\nTonal Recall"); const char* id = "delay.crescent-bucket"; const Values still { { "mix", 10.0 }, { "regen", 0.0 }, { "depth", 0.0 }, { "tone", 10.0 } };
    const auto echo = [&] (Values more, double seconds = 1.6) { auto v = still; v.insert (v.end(), more.begin(), more.end()); Box b (id, v); return b.run (burst (900.0, 0.2, 0.012, seconds)); };
    within ("L, Time at its end: 550 ms", loudest (echo ({ { "chips", 1.0 }, { "time", 550.0 } }), 0.0, 1.6), 545.0, 565.0);
    within ("S at the same place: 275 ms, one chip", loudest (echo ({ { "chips", 0.0 }, { "time", 550.0 } }), 0.0, 1.6), 270.0, 290.0);
    within ("L, Time at its beginning: 40 ms", loudest (echo ({ { "chips", 1.0 }, { "time", 40.0 } }), 0.0, 1.6), 36.0, 54.0);
    { const auto y = echo ({ { "chips", 2.0 }, { "time", 500.0 } }); within ("B: the second way against the first, dB", level (y, 0.49, 0.54) - level (y, 0.24, 0.29), -9.0, 3.0); }
    within ("Red knobs, L: 1100 ms", loudest (echo ({ { "chips", 1.0 }, { "time", 550.0 }, { "version", 1.0 } }), 0.0, 1.6), 1090.0, 1115.0);
    { Values v { { "mix", 7.5 }, { "regen", 0.0 }, { "depth", 0.0 }, { "tone", 10.0 }, { "time", 400.0 } }; Box b (id, v); const auto y = b.run (burst (500.0, 0.1, 0.15, 0.8)); within ("Mix at three quarters: echo against dry, dB", level (y, 0.44, 0.52) - level (y, 0.03, 0.11), -2.5, 2.5); }
    { Box b (id, { { "hold", 1.0 }, { "time", 200.0 }, { "mix", 10.0 } }); const auto y = b.run (burst (400.0, 0.3, 0.2, 14.0)); within ("Hold runs away and stays bounded: level after 14 s, dBFS", level (y, 13.0, 14.0), -40.0, 0.0); within ("  its peak", peak (y), 0.05, 2.0); }
    // The tape in the loop: of two notes the loud one comes back duller, second repeat against first, 2 kHz against 400 Hz.
    const auto dull = [&] (double amp) { Box b (id, { { "mix", 10.0 }, { "regen", 6.0 }, { "depth", 0.0 }, { "tone", 10.0 }, { "time", 300.0 } }); auto x = burst (400.0, amp, 0.12, 1.2); const auto h = burst (2000.0, 0.2 * amp, 0.12, 1.2); for (size_t i = 0; i < x.size(); ++i) x[i] += h[i]; const auto y = b.run (x); return (line (y, 2000.0, 0.62, 0.72) - line (y, 400.0, 0.62, 0.72)) - (line (y, 2000.0, 0.32, 0.42) - line (y, 400.0, 0.32, 0.42)); };
    within ("the edge a loud repeat loses beyond a soft one, dB", dull (0.02) - dull (0.5), 1.0, 25.0);
    // Ramp: Time goes from its least to the dial while the echo sounds, so the pitch stands lower until it has arrived.
    { Box b (id, { { "mix", 10.0 }, { "regen", 0.0 }, { "depth", 0.0 }, { "tone", 3.0 }, { "time", 500.0 }, { "dip-time", 1.0 } }); const auto y = b.run (sine (600.0, 0.1, 8.0)); within ("Ramp Time: the note is flat on the way, dB at its own pitch against the end", line (y, 600.0, 1.0, 1.6) - line (y, 600.0, 7.2, 7.8), -200.0, -10.0); }
}

void cxm()
{
    std::puts ("\nAutomatone CXM 1978"); const char* id = "reverb.flying-faders"; const Values wet { { "mix", 100.0 }, { "predelay", 0.0 }, { "tankmod", 0.0 } };
    const auto tail = [&] (Values more, double hz, double seconds = 6.0) { auto v = wet; v.insert (v.end(), more.begin(), more.end()); Box b (id, v); return falls (b.run (burst (hz, 0.2, 0.3, seconds)), 0.4); };
    const auto first = [&] (Values more) { Values v { { "mix", 100.0 }, { "type", 0.0 }, { "diffusion", 0.0 } }; v.insert (v.end(), more.begin(), more.end()); Box b (id, v); const auto y = b.run (burst (500.0, 0.3, 0.010, 2.4)); const double most = peak (y); for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 0.1 * most) return 1000.0 * (double) i / kFs; return 0.0; };
    for (const auto& [name, clock, ms, off] : { std::tuple { "HiFi: 42 ms", 0.0, 42.0, 5.0 }, std::tuple { "Standard: 168 ms", 1.0, 168.0, 6.0 } }) within (std::string ("Pre-Dly, what the fader adds with ") + name, first ({ { "clock", clock }, { "predelay", 10.0 } }) - first ({ { "clock", clock }, { "predelay", 0.0 } }), ms - off, ms + off);
    within ("  LoFi: 1.7 s from the beginning", first ({ { "clock", 2.0 }, { "predelay", 10.0 } }), 1640.0, 1740.0);
    within ("Bass up: how much longer 120 Hz lasts than 1.2 kHz", tail ({ { "bass", 7.0 }, { "mids", 3.0 } }, 120.0) / tail ({ { "bass", 7.0 }, { "mids", 3.0 } }, 1200.0), 1.7, 40.0);
    within ("  Mids up: the other way round", tail ({ { "bass", 2.0 }, { "mids", 7.0 }, { "treble", 10.0 } }, 1200.0) / tail ({ { "bass", 2.0 }, { "mids", 7.0 }, { "treble", 10.0 } }, 90.0), 1.7, 40.0);
    within ("Cross at 0 Hz: nothing is left for the bass fader, ratio at 120 Hz", tail ({ { "bass", 8.0 }, { "mids", 4.0 }, { "cross", 0.0 } }, 120.0) / tail ({ { "bass", 1.0 }, { "mids", 4.0 }, { "cross", 0.0 } }, 120.0), 0.9, 1.1);
    within ("Bass and Mids at their ends, Treble at its least: still short, s for 20 dB at 1 kHz", tail ({ { "bass", 10.0 }, { "mids", 10.0 }, { "treble", 0.0 } }, 1000.0), 0.02, 1.5);
    within ("  and with Treble up it does not fall", tail ({ { "bass", 10.0 }, { "mids", 10.0 }, { "treble", 10.0 } }, 1000.0), 50.0, 100.0);
    {
        auto v = wet; v.push_back ({ "mids", 6.0 }); Box b (id, v); (void) b.run (burst (440.0, 0.2, 1.0, 1.2)); b.put ("sustain", 1.0); auto more = sine (1700.0, 0.2, 6.0); std::fill (more.begin(), more.begin() + 14400, 0.0f); const auto y = b.run (more);
        within ("Sustain: the tail stands, dB in five seconds", line (y, 440.0, 5.0, 6.0) - line (y, 440.0, 0.4, 1.4), -6.0, 3.0); within ("  and takes nothing new in, 1.7 kHz below it, dB", line (y, 1700.0, 5.0, 6.0) - line (y, 440.0, 5.0, 6.0), -200.0, -20.0);
    }
    { Box b (id, { { "bass", 10.0 }, { "mids", 10.0 }, { "treble", 10.0 }, { "mix", 100.0 } }); const auto y = b.run (sine (330.0, 0.35, 12.0)); within ("fed for twelve seconds without an end: peak", peak (y), 0.05, 2.0); }
}

void preamp()
{
    std::puts ("\nAutomatone Preamp MkII"); const char* id = "drive.hornbeam";
    const auto at = [&] (Values v, double hz) { Box b (id, v); return gain (b, hz); };
    for (double place : { 1.0, 2.0 }) for (double hz : { 150.0, 4100.0 }) for (double d : { 18.0, -18.0 }) within (std::string (place < 1.5 ? "Pre, " : "Post, ") + std::to_string ((int) hz) + " Hz, " + std::to_string ((int) d) + " dB: what the fader does", at ({ { "place", place }, { "freq", hz }, { "mids", d }, { "q", 1.0 } }, hz) - at ({ { "place", place }, { "freq", hz }, { "mids", 0.0 }, { "q", 1.0 } }, hz), d - 0.6, d + 0.6);
    within ("Mids Button off: the fader does nothing, dB", at ({ { "place", 0.0 }, { "mids", 18.0 } }, 1250.0) - at ({ { "place", 0.0 }, { "mids", -18.0 } }, 1250.0), -0.001, 0.001);
    const auto wide = [&] (double q) { return at ({ { "freq", 800.0 }, { "mids", 18.0 }, { "q", q } }, 1600.0) - at ({ { "freq", 800.0 }, { "mids", 0.0 }, { "q", q } }, 1600.0); };
    within ("Q: an octave beside the peak Low keeps more than Mid, dB", wide (0.0) - wide (1.0), 2.0, 14.0); within ("  and Mid more than High", wide (1.0) - wide (2.0), 2.0, 14.0);
    const auto even = [&] (double diode) { Box b (id, { { "diode", diode }, { "gain", 1.0 }, { "volume", 9.0 }, { "place", 0.0 } }); const auto y = b.run (sine (300.0, 0.1, 0.8)); return line (y, 600.0, 0.4, 0.8) - line (y, 300.0, 0.4, 0.8); };
    within ("Germanium is lopsided: its second harmonic above that of Silicon, dB", even (2.0) - even (1.0), 3.0, 80.0);
    const auto shuts = [&] (double fuzz) { Box b (id, { { "fuzz", fuzz }, { "place", 0.0 }, { "gain", 1.5 } }); const auto loud = b.run (sine (220.0, 0.15, 0.8)), soft = b.run (sine (220.0, 0.0010, 0.8)); return level (loud, 0.5, 0.8) - level (soft, 0.5, 0.8); };
    within ("Gated: from a loud note to a soft one it falls further than Open, dB", shuts (2.0) - shuts (1.0), 12.0, 150.0);
    // Three capacitors of 22 nF in the published trace, into 100k, 250k and 147k, are what thins the lows; Bass gives back the rest.
    double paper = 0.0; for (double r : { 100.0e3, 250.0e3, 147.0e3 }) { const auto high = [&] (double hz) { const double u = kTwoPi * hz * r * 22.0e-9; return db (u / std::sqrt (1.0 + u * u)); }; paper += high (31.0) - high (200.0); }
    within ("low B, 31 Hz against 200 Hz, Bass up: dB beside what the trace gives on paper", at ({ { "bass", 10.0 }, { "place", 0.0 } }, 31.0) - at ({ { "bass", 10.0 }, { "place", 0.0 } }, 200.0) - paper, -2.0, 2.0);
}

void brothers()
{
    std::puts ("\nBrothers"); const char* id = "drive.twinstem"; const auto x = sine (220.0, 0.1, 0.6);
    const auto play = [&] (Values v) { Box b (id, v); return b.run (x); };
    const auto apart = [&] (const Samples& a, const Samples& b) { double worst = 0.0; for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i])); return db (worst / std::max (peak (a), 1.0e-9)); };
    const Values both { { "on-a", 1.0 }, { "on-b", 1.0 } }; const auto with = [&] (Values v) { v.insert (v.begin(), both.begin(), both.end()); return play (v); };
    within ("PARA, Mix fully left: only A, dB of what is left over", apart (play ({ { "on-b", 0.0 } }), with ({ { "route", 0.0 }, { "stack", 0.0 } })), -300.0, -100.0);
    within ("  fully right: only B", apart (play ({ { "on-a", 0.0 }, { "on-b", 1.0 } }), with ({ { "route", 0.0 }, { "stack", 10.0 } })), -300.0, -100.0);
    { const auto a = play ({ { "on-b", 0.0 } }), b = play ({ { "on-a", 0.0 }, { "on-b", 1.0 } }); auto half = a; for (size_t i = 0; i < a.size(); ++i) half[i] = 0.5f * (a[i] + b[i]); within ("  in the middle: half of each", apart (half, with ({ { "route", 0.0 }, { "stack", 5.0 } })), -300.0, -100.0); }
    yes ("both asleep: what goes in comes out", apart (sine (220.0, 0.1, 0.6), play ({ { "on-a", 0.0 }, { "on-b", 0.0 } })) < -25.0);
    int ways = 0; double nearest = 0.0; std::vector<Samples> all;
    for (double a : { 0.0, 1.0, 2.0 }) all.push_back (play ({ { "kind-a", a }, { "on-b", 0.0 } }));
    for (double b : { 0.0, 1.0, 2.0 }) all.push_back (play ({ { "kind-b", b }, { "on-a", 0.0 }, { "on-b", 1.0 } }));
    for (double r : { 0.0, 1.0, 2.0 }) for (double a : { 0.0, 1.0, 2.0 }) for (double b : { 0.0, 1.0, 2.0 }) all.push_back (with ({ { "route", r }, { "kind-a", a }, { "kind-b", b } }));
    nearest = -300.0; for (size_t i = 0; i < all.size(); ++i) { bool own = true; for (size_t k = 0; k < i; ++k) { double c = 0.0, e = 1.0e-12, f = 1.0e-12; for (size_t s = 14400; s < x.size(); ++s) { c += (double) all[i][s] * all[k][s]; e += (double) all[i][s] * all[i][s]; f += (double) all[k][s] * all[k][s]; } const double left = 10.0 * std::log10 (std::max (1.0e-12, 1.0 - c * c / (e * f))); own = own && left > -60.0; } ways += own ? 1 : 0; }
    within ("ways that differ in more than loudness: 33", ways, 33.0, 33.0);
    const auto grit = [&] (double stack) { const auto y = with ({ { "route", 1.0 }, { "kind-a", 0.0 }, { "kind-b", 1.0 }, { "gain-b", 1.0 }, { "stack", stack } }); double h = 0.0; for (int k = 2; k < 8; ++k) h += std::pow (10.0, 0.1 * line (y, 220.0 * k, 0.3, 0.6)); return 10.0 * std::log10 (h) - line (y, 220.0, 0.3, 0.6); };
    within ("A > B: Stack pushes the second one, dB more harmonics", grit (9.0) - grit (2.0), 6.0, 80.0);
    const auto at = [&] (Values v, double hz) { Box b (id, v); return gain (b, hz, 1.0e-4); };
    const auto lift = [&] (const char* tone, Values v) { auto up = v; up.push_back ({ tone, 5.0 }); return at (up, 1000.0) - 0.5 * (at (up, 150.0) + at (up, 5000.0)); };
    within ("the tone of B leans on the middle, that of A does not: 1 kHz against both ends, boosts, dB", lift ("tone-b", { { "on-a", 0.0 }, { "on-b", 1.0 }, { "kind-b", 2.0 } }) - lift ("tone-a", { { "on-b", 0.0 }, { "kind-a", 0.0 } }), 2.0, 12.0);
    for (double k : { 0.0, 1.0, 2.0 }) { const Values a { { "kind-a", k }, { "on-b", 0.0 } }, b { { "kind-b", k }, { "on-a", 0.0 }, { "on-b", 1.0 } }; within (std::string ("low B, 31 Hz against 200 Hz: A ") + (k < 0.5 ? "boost" : k < 1.5 ? "drive" : "fuzz") + ", dB", at (a, 31.0) - at (a, 200.0), -12.0, 3.0); within (std::string ("  B ") + (k < 0.5 ? "fuzz" : k < 1.5 ? "drive" : "boost") + ", dB", at (b, 31.0) - at (b, 200.0), -16.0, 3.0); }
}

void gravitas()
{
    std::puts ("\nGravitas"); const char* id = "modulation.counterweight-tremolo"; const Values slow { { "rate", 2.0 }, { "depth", 10.0 }, { "drive", 1.0 } };
    const auto play = [&] (Values more, double hz, double amp = 0.05) { auto v = slow; v.insert (v.end(), more.begin(), more.end()); Box b (id, v); return b.run (sine (hz, amp, 2.5)); };
    // The level in steps of 10 ms from the second second on: its deepest place, and how much of a round it needs to rise.
    const auto course = [] (const Samples& y) { std::vector<double> c; for (int k = 100; k < 250; ++k) c.push_back (level (y, 0.01 * k, 0.01 * k + 0.01)); return c; };
    const auto deep = [&] (const Samples& y) { const auto c = course (y); return *std::min_element (c.begin(), c.end()) - *std::max_element (c.begin(), c.end()); };
    const auto rise = [&] (const Samples& y) { const auto c = course (y); int up = 0, n = 0; for (size_t k = 1; k < c.size(); ++k) { if (std::abs (c[k] - c[k - 1]) < 0.02) continue; ++n; up += c[k] > c[k - 1] ? 1 : 0; } return n > 0 ? (double) up / n : 0.0; };
    within ("Depth fully up: down to silence, dB", deep (play ({}, 440.0)), -200.0, -35.0); within ("  at nothing: still, dB", deep (play ({ { "depth", 0.0 } }, 440.0)), -0.3, 0.0);
    within ("Sway left: up quickly, down slowly, share of the time it rises", rise (play ({ { "sway", 1.0 } }, 440.0)), 0.02, 0.30); within ("  in the middle: even", rise (play ({}, 440.0)), 0.42, 0.58); within ("  right: up slowly", rise (play ({ { "sway", 9.0 } }, 440.0)), 0.70, 0.98);
    { const auto at = [&] (double tone, double hz) { Box b (id, { { "depth", 0.0 }, { "tone", tone } }); return gain (b, hz); }; within ("Tone at noon is even: 100 Hz against 6 kHz, dB", at (5.0, 100.0) - at (5.0, 6000.0), -0.7, 0.7); within ("  fully left a low-pass", at (0.0, 100.0) - at (0.0, 6000.0), 12.0, 40.0); within ("  fully right a high-pass", at (10.0, 100.0) - at (10.0, 6000.0), -40.0, -12.0); within ("  low B, 31 Hz against 200 Hz at noon, dB", at (5.0, 31.0) - at (5.0, 200.0), -1.0, 1.0); }
    within ("Harmonic: the highs go, dB at 5 kHz", deep (play ({ { "mode", 2.0 }, { "tone", 8.0 } }, 5000.0)), -80.0, -9.0); within ("  while the lows come up, share of the round in which both rise", [&] { const auto h = course (play ({ { "mode", 2.0 }, { "tone", 8.0 } }, 5000.0)), l = course (play ({ { "mode", 2.0 }, { "tone", 8.0 } }, 200.0)); int same = 0; for (size_t k = 1; k < h.size(); ++k) same += (h[k] - h[k - 1]) * (l[k] - l[k - 1]) > 0.0 ? 1 : 0; return (double) same / (double) (h.size() - 1); }(), 0.0, 0.15);
    { const auto rough = [&] (double supply) { Box b (id, { { "depth", 0.0 }, { "drive", 10.0 }, { "supply", supply } }); const auto y = b.run (sine (440.0, 0.12, 0.6)); return line (y, 1320.0, 0.3, 0.6) - line (y, 440.0, 0.3, 0.6); }; within ("18 V: Drive fully up is cleaner by, dB of the third harmonic", rough (0.0) - rough (1.0), 6.0, 120.0); }
    { Box b (id, { { "depth", 10.0 }, { "rate", 12.0 }, { "drive", 5.0 }, { "dip-rate", 1.0 }, { "sweep", 0.0 } }); const auto y = b.run (sine (440.0, 0.05, 4.0)); const auto turns = [&] (double from, double to) { int n = 0; double was = 0.0; for (double t = from; t < to; t += 0.005) { const double v = level (y, t, t + 0.005) > level (y, from, to) ? 1.0 : -1.0; n += was < 0.0 && v > 0.0 ? 1 : 0; was = v; } return n / (to - from); }; within ("Ramp Rate, Rise: rounds a second at the end against the beginning", turns (3.0, 4.0) - turns (0.05, 0.65), 4.0, 20.0); }
}

// The same bits in pieces of 16 and of 64, silence stays silence, loud noise comes to an end, every control does something.
void all()
{
    std::puts ("\nAll five");
    for (const char* id : { "delay.crescent-bucket", "reverb.flying-faders", "drive.hornbeam", "drive.twinstem", "modulation.counterweight-tremolo" })
    {
        const Values wild = std::string (id) == "drive.twinstem" ? Values { { "on-b", 1.0 } } : std::string (id) == "drive.hornbeam" ? Values { { "fuzz", 2.0 }, { "diode", 2.0 } } : std::string (id) == "delay.crescent-bucket" ? Values { { "chips", 2.0 }, { "dip-time", 1.0 }, { "dip-depth", 2.0 }, { "bounce", 1.0 } } : std::string (id) == "reverb.flying-faders" ? Values { { "clock", 2.0 }, { "diffusion", 2.0 }, { "tankmod", 2.0 } } : Values { { "mode", 1.0 }, { "dip-rate", 1.0 }, { "bounce", 1.0 } };
        auto x = sine (196.0, 0.25, 1.5); for (size_t i = 0; i < x.size(); ++i) x[i] *= (float) std::exp (-3.0 * std::fmod ((double) i / kFs, 0.5));
        Box a (id, wild, 64), b (id, wild, 16); yes (std::string (id) + ": pieces of 16 and 64, the same bits", a.run (x) == b.run (x));
        { Box c (id, wild); within ("  silence, dBFS", db (peak (c.run (Samples (48000, 0.0f)))), -260.0, -90.0); }
        { Box c (id, wild); Samples n (48000); unsigned s = 7; for (auto& v : n) { s = s * 1664525u + 1013904223u; v = (float) (4.0 * ((double) (s >> 8) / 8388608.0 - 1.0)); } const double p = peak (c.run (n)); within ("  noise at +12 dBFS: peak", p, 1.0e-4, 200.0); const auto y = c.run (Samples (480000, 0.0f)); within ("  ten seconds later, dBFS", level (y, 9.0, 10.0), -300.0, -30.0); }
    }
}
} // namespace

int main()
{
    tonalRecall(); cxm(); preamp(); brothers(); gravitas(); all();
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed == 0 ? 0 : 1;
}
