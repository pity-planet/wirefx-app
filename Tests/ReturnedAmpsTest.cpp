// Fender Dual Showman 6G14-A (LaneShowHead.cpp), A-Designs REDDI (RedIron.cpp), Darkglass Microtubes B7K V2 (ObeliskPreamp.cpp): what makes each of them itself.
// The checks that hold for every amplifier with channels are in LaneAmpTest.cpp.
#include "../Source/dsp/Catalog.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = 3.14159265358979323846;
using Set = std::vector<std::pair<const char*, float>>; using Sound = std::vector<float>;
int total = 0, failed = 0;
void check (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; if (! ok) ++failed; std::printf ("%s  %-92s %.2f  (%.2f to %.2f)\n", ok ? "ok  " : "FAIL", what.c_str(), got, lo, hi); }
double db (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-12); }
Sound through (const EffectDef& d, const Set& set, Sound x)
{
    auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { float v = d.info.params[i].def; for (const auto& [n, y] : set) if (d.info.params[i].id == n) v = y; fx->setParameter ((int) i, v); } fx->reset();
    auto r = x; for (size_t i = 0; i < x.size(); i += 240) { Block b; b.left = &x[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (240, x.size() - i); fx->process (b); } return x;
}
Sound sine (double hz, double peak, double seconds = 1.0) { Sound x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
// A line of what came out between two times, over whole turns of `turn`
double line (const Sound& y, double hz, double turn, double from = 0.5, double to = 1.0) { const auto n = (size_t) (std::floor ((to - from) * turn) * kFs / turn), at = (size_t) (from * kFs); std::complex<double> z = 0; for (size_t i = at; i < at + n && i < y.size(); ++i) z += (double) y[i] * std::polar (2.0 / (double) n, -2.0 * kPi * hz * (double) i / kFs); return db (std::abs (z)); }
double gain (const EffectDef& d, const Set& s, double hz, double peak = 0.003) { return line (through (d, s, sine (hz, peak)), hz, hz) - db (peak); }
double harmonic (const EffectDef& d, const Set& s, double hz, double peak, int n) { const auto y = through (d, s, sine (hz, peak)); return line (y, n * hz, hz) - line (y, hz, hz); }

void showman (const EffectDef& d)
{
    // The vibrato: lows and highs against each other. How loud either is, forty times a second.
    const auto swing = [&] (double hz, const Set& s) { auto y = through (d, s, sine (hz, 0.004, 3.0)); std::vector<double> v; const auto n = (size_t) (std::ceil (0.025 * hz) * kFs / hz); for (size_t at = (size_t) kFs; at + n < y.size(); at += 480) { std::complex<double> z = 0; for (size_t i = 0; i < n; ++i) z += (double) y[at + i] * std::polar (2.0 / (double) n, -2.0 * kPi * hz * (double) (at + i) / kFs); v.push_back (std::abs (z)); } return v; };
    const auto depth = [] (const std::vector<double>& v) { return db (*std::max_element (v.begin(), v.end()) / *std::min_element (v.begin(), v.end())); };
    const Set on { { "speed", 3.0f }, { "intensity", 8.0f }, { "ripple", 0.0f } }, off { { "intensity", 0.0f }, { "ripple", 0.0f } }; const auto low = swing (120.0, on), high = swing (2500.0, on);
    check ("Showman: the vibrato moves the lows, dB from top to bottom", depth (low), 4.0, 40.0); check ("Showman: and the highs", depth (high), 4.0, 40.0); check ("Showman: with Intensity down it stands still", depth (swing (2500.0, off)), 0.0, 0.2);
    { double a = 0, b = 0, ab = 0, aa = 0, bb = 0; const size_t n = std::min (low.size(), high.size()); for (size_t i = 0; i < n; ++i) { a += low[i] / (double) n; b += high[i] / (double) n; } for (size_t i = 0; i < n; ++i) { ab += (low[i] - a) * (high[i] - b); aa += (low[i] - a) * (low[i] - a); bb += (high[i] - b) * (high[i] - b); } check ("Showman: the one goes when the other comes (1: together, -1: against each other)", ab / std::sqrt (aa * bb), -1.0, -0.8); }
    { auto fast = on; fast[0].second = 10.0f; check ("Showman: Speed makes it shallower, dB", depth (swing (2500.0, fast)) - depth (high), -40.0, -2.0); }
    { Set n = on; n.push_back ({ "channel", 0.0f }); check ("Showman: the Normal channel stays still", depth (swing (2500.0, n)), 0.0, 0.5); }
    // The channel is hollow where the two ways cross; Normal is not
    const auto hollow = [&] (float c) { const Set s { { "channel", c }, { "load", 1.0f } }; return 0.5 * (gain (d, s, 100.0) + gain (d, s, 1600.0)) - gain (d, s, 380.0); }; check ("Showman: the hollow of the Vibrato channel, dB", hollow (1.0f), 5.0, 14.0); check ("Showman: Normal has less of it", hollow (0.0f), 0.0, 5.0);
    // The tapped Treble dial: up it lets highs in, down it takes them away, and on the way past the tap nothing jumps
    const auto top = [&] (float t) { const Set s { { "channel", 0.0f }, { "treble1", t }, { "load", 1.0f } }; return gain (d, s, 5000.0) - gain (d, s, 400.0); }; check ("Showman: Treble from end to end, dB at 5 kHz", top (10.0f) - top (0.0f), 18.0, 60.0); check ("Showman: past the tap, dB for a thousandth of the dial", top (5.299f) - top (5.289f), -0.1, 0.3);
    { const Set a { { "presence", 10.0f }, { "load", 1.0f } }, b { { "presence", 0.0f }, { "load", 1.0f } }; check ("Showman: Presence, dB at 5 kHz", gain (d, a, 5000.0) - gain (d, b, 5000.0), 1.0, 10.0); check ("Showman: and at 200 Hz", gain (d, a, 200.0) - gain (d, b, 200.0), -0.5, 1.0); }
}

void reddi (const EffectDef& d, const EffectDef& noble)
{
    check ("REDDI: Level from 2 to 10 opens it, dB at 400 Hz", gain (d, { { "output", 10.0f } }, 400.0) - gain (d, {}, 400.0), 8.0, 20.0);
    // The dial is the load: turned down the tube bends more for the same note, and the top goes
    check ("REDDI: second harmonic turned down against turned up, dB", harmonic (d, { { "output", 1.0f } }, 220.0, 0.06, 2) - harmonic (d, { { "output", 10.0f } }, 220.0, 0.06, 2), 3.0, 20.0);
    const auto top = [&] (float v) { return gain (d, { { "output", v } }, 8000.0) - gain (d, { { "output", v } }, 400.0); }; check ("REDDI: the top of a dial turned down, dB at 8 kHz", top (1.0f), -5.0, -1.0); check ("REDDI: and turned up", top (10.0f), -1.0, 0.3); check ("REDDI: as it comes it is not dull, dB at 10 kHz against 400 Hz", gain (d, {}, 10000.0) - gain (d, {}, 400.0), -4.0, 0.3);
    // The iron: lows bend, the same volts higher up do not
    check ("REDDI: what the iron adds to a low E, third harmonic against that of 330 Hz, dB", harmonic (d, { { "output", 8.0f } }, 41.2, 0.06, 3) - harmonic (d, { { "output", 8.0f } }, 330.0, 0.06, 3), 4.0, 40.0);
    // It holds a hard stroke
    const auto held = [] (const EffectDef& e) { return gain (e, {}, 82.4, 0.4) - gain (e, {}, 82.4, 0.02); }; check ("REDDI: how far a hard stroke is held, dB", held (d), -8.0, -2.0); check ("REDDI: the other tube direct box holds nothing, dB", held (noble), -0.5, 0.2);
    check ("REDDI: a low B stays, dB at 31 Hz against 200 Hz", gain (d, {}, 31.0, 0.05) - gain (d, {}, 200.0, 0.05), -3.0, 1.0);
}

void microtubes (const EffectDef& d)
{
    // The grit opens behind the stroke and closes when it is let go
    Sound x ((size_t) (2.0 * kFs)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) ((t < 0.5 ? 0.01 : t < 1.2 ? 0.3 : 0.01) * std::sin (2.0 * kPi * 98.0 * t)); } const auto y = through (d, { { "blend", 10.0f } }, x);
    const auto loud = [&] (double from) { double e = 0; const auto n = (size_t) (2.0 * kFs / 98.0), at = (size_t) (from * kFs); for (size_t i = at; i < at + n; ++i) e += (double) y[i] * y[i]; return 10.0 * std::log10 (e / (double) n + 1e-12); };
    check ("B7K V2: the note opens after the stroke, dB in 0.2 s", loud (0.72) - loud (0.505), 0.8, 6.0); check ("B7K V2: what is left behind it, dB against the same note before", loud (1.24) - loud (0.45), 1.0, 10.0); check ("B7K V2: and it closes", loud (1.7) - loud (0.45), -0.5, 0.5);
    // Clean at unity, and its lows stay
    check ("B7K V2: Clean, dB at 400 Hz", gain (d, { { "blend", 0.0f } }, 400.0), -0.3, 0.3); check ("B7K V2: Clean, a low B against 400 Hz, dB", gain (d, { { "blend", 0.0f } }, 31.0) - gain (d, { { "blend", 0.0f } }, 400.0), -0.5, 0.2);
    // The equaliser of the manual
    const auto band = [&] (const char* id, float low, float high, double hz) { const Set s { { "blend", 0.0f }, { id, 12.0f }, { "low-mid-at", low }, { "high-mid-at", high } }; return gain (d, s, hz) - gain (d, { { "blend", 0.0f } }, hz); };
    check ("B7K V2: Low, 100 Hz", band ("low", 1, 1, 100.0), 11.0, 12.6); check ("B7K V2: Low Mids at 500 Hz", band ("low-mid", 0, 1, 500.0), 11.5, 12.5); check ("B7K V2: and at 1 kHz", band ("low-mid", 1, 1, 1000.0), 11.5, 12.5); check ("B7K V2: Hi Mids at 1.5 kHz", band ("high-mid", 1, 0, 1500.0), 11.5, 12.5); check ("B7K V2: and at 3 kHz", band ("high-mid", 1, 1, 3000.0), 11.5, 12.5); check ("B7K V2: Treble, 5 kHz", band ("treble", 1, 1, 5000.0), 11.0, 12.6);
    const auto grit = [&] (const char* id, float v, double hz) { return gain (d, { { "blend", 10.0f }, { "drive", 0.0f }, { id, v } }, hz, 0.0005); };
    check ("B7K V2: Grunt, dB at 80 Hz from Thin to Fat", grit ("grunt", 2.0f, 80.0) - grit ("grunt", 0.0f, 80.0), 6.0, 40.0); check ("B7K V2: Attack, dB at 4 kHz from Cut to Boost", grit ("attack", 2.0f, 4000.0) - grit ("attack", 0.0f, 4000.0), 5.0, 30.0); check ("B7K V2: Boost against Flat, dB at 4 kHz", grit ("attack", 2.0f, 4000.0) - grit ("attack", 1.0f, 4000.0), 3.0, 9.0); check ("B7K V2: Cut and Boost at 100 Hz", grit ("attack", 2.0f, 100.0) - grit ("attack", 0.0f, 100.0), -1.5, 1.5);
}

// As it comes, it is about as loud as what goes in: six strings, or four low notes, at -18 dBFS
void level (const EffectDef& d, bool bass, double lo, double hi)
{
    const std::vector<double> notes = bass ? std::vector<double> { 41.2, 55.0, 73.4, 98.0 } : std::vector<double> { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; Sound x ((size_t) (1.2 * kFs)); double e = 0.0, o = 0.0;
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs, in = std::fmod (t, bass ? 0.3 : 0.6); double z = 0.0; for (size_t n = 0; n < notes.size(); ++n) if (! bass || n == (size_t) (t / 0.3) % 4) for (int h = 1; h < 14; ++h) z += std::exp (-(2.0 + 0.4 * h) * in) * std::sin (2.0 * kPi * notes[n] * h * in + h) / h; x[i] = (float) z; e += z * z; }
    for (auto& v : x) v *= (float) (0.12589 / std::sqrt (e / (double) x.size())); for (const float v : through (d, {}, x)) o += (double) v * v; check (d.info.id + (bass ? ": a bass" : ": a guitar") + " as it comes, dB against what goes in", 10.0 * std::log10 (o / (double) x.size()) + 18.0, lo, hi);
}

// What holds for a pedal and a direct box: every dial is heard, nothing comes back from above 24 kHz, any input, then silence
void every (const EffectDef& d)
{
    const auto& id = d.info.id; Sound phrase ((size_t) (0.6 * kFs)); for (size_t i = 0; i < phrase.size(); ++i) { const double t = (double) i / kFs, in = std::fmod (t, 0.3), f = t < 0.3 ? 41.2 : 98.0; for (int h = 1; h < 24; ++h) phrase[i] += (float) (0.12 * std::sin (2.0 * kPi * f * h * in) / h * std::exp (-in * (1.0 + 0.3 * h))); }
    const auto bands = [] (const Sound& x) { std::vector<double> o; for (double hz = 40.0; hz < 12000.0; hz *= 1.6) { const double w = 2.0 * kPi * hz / kFs, a = std::sin (w) / 5.0, n = 1.0 + a; double x1 = 0, x2 = 0, y1 = 0, y2 = 0, s = 0; for (const float v : x) { const double y = (a * (v - x2) + 2.0 * std::cos (w) * y1 - (1.0 - a) * y2) / n; x2 = x1; x1 = v; y2 = y1; y1 = y; s += y * y; } o.push_back (10.0 * std::log10 (s / (double) x.size() + 1e-10)); } return o; };
    for (const auto& p : d.info.params) { Set with; if (p.id == "low-mid-at") with = { { "low-mid", 12.0f } }; if (p.id == "high-mid-at") with = { { "high-mid", 12.0f } }; auto down = with, up = with; const float least = p.unit == Unit::decibel ? std::max (p.min, -12.0f) : p.min; double most = 0.0; down.push_back ({ p.id.c_str(), least }); up.push_back ({ p.id.c_str(), p.max }); const auto a = bands (through (d, down, phrase)), b = bands (through (d, up, phrase)); for (size_t i = 0; i < a.size(); ++i) most = std::max (most, std::abs (a[i] - b[i])); check (id + ": " + p.id + " does something, dB", most, 0.7, 200.0); }
    { constexpr double hz = 997.0; const auto z = through (d, {}, sine (hz, 0.25, 1.3)); std::vector<double> part (48000); double power = 0.0, most = 0.0; for (size_t i = 0; i < part.size(); ++i) { const double a = 2.0 * kPi * (double) i / (double) part.size(); part[i] = z[i + 14400] * (0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2.0 * a) - 0.01168 * std::cos (3.0 * a)); power += part[i] * part[i]; }
      for (int n = 25; n < 400; ++n) { double f = std::fmod (n * hz, kFs); if (f > 0.5 * kFs) f = kFs - f; if (f < 100.0 || f > 20000.0 || std::abs (f - hz * std::round (f / hz)) < 25.0) continue; std::complex<double> s; for (size_t i = 0; i < part.size(); ++i) s += part[i] * std::polar (1.0, -2.0 * kPi * f * (double) i / kFs); most = std::max (most, std::norm (s) * 2.0 * 2.0044 / (double) part.size()); } check (id + ": the loudest that came back from above 24 kHz, dB", 10.0 * std::log10 (std::max (most, 1e-20) / power), -300.0, -60.0); }
    { Sound l ((size_t) (4.0 * kFs)); unsigned seed = 9; for (size_t i = 0; i < l.size(); ++i) { seed = seed * 1664525u + 1013904223u; const double t = (double) i / kFs; l[i] = t < 0.3 ? ((int) (t * 200.0) % 2 ? 4.0f : -4.0f) : t < 0.6 ? (float) (seed >> 8) / 8388608.0f - 1.0f : t < 0.9 ? 2.0f : 0.0f; } Set all; for (const auto& p : d.info.params) if (p.unit != Unit::decibel) all.push_back ({ p.id.c_str(), p.max }); const auto y = through (d, all, l); double top = 0, end = 0; for (size_t i = 0; i < y.size(); ++i) { top = std::isfinite (y[i]) ? std::max (top, (double) std::abs (y[i])) : 1e9; if (i > 3 * (size_t) kFs) end = std::max (end, (double) std::abs (y[i] - y[i - 48])); } check (id + ": bounded", top, 0.05, 12.0); check (id + ": falls quiet, dBFS, what moves within a millisecond", db (end), -300.0, -90.0); }
}
} // namespace

int main()
{
    Registry all; registerAll (all); showman (*all.find ("amp.show-head-85")); reddi (*all.find ("amp.red-brick"), *all.find ("amp.valve-di")); microtubes (*all.find ("drive.obelisk")); level (*all.find ("amp.show-head-85"), false, -4.0, 4.0); level (*all.find ("amp.red-brick"), true, -2.0, 3.0); level (*all.find ("drive.obelisk"), true, -4.0, 3.0); every (*all.find ("amp.red-brick")); every (*all.find ("drive.obelisk"));
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
