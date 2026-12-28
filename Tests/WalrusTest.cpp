// Mako R1, Descent, Voyager MKII and Mako M1: what their manuals say each control does, measured, and every control turned from end to end in every
// program. Figures that are printed there stand in the names.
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
constexpr double kFs = 48000.0, kTwoPi = 6.283185307179586; using Samples = std::vector<float>; using Values = std::vector<std::pair<std::string, double>>;
struct Sides { Samples l, r; };
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-92s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
void yes (const std::string& name, bool ok) { ++total; failed += ok ? 0 : 1; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str()); }
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }
const Registry& everything() { static const Registry* const all = [] { auto* r = new Registry; registerAll (*r); return r; }(); return *all; }

struct Box
{
    explicit Box (const char* id, const Values& to = {}, int block = 64, double rate = kFs) : def (everything().find (id)), size (block) { fx = def->create(); fx->prepare (rate, 64); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("FAIL no control %s\n", id.c_str()); ++failed; }
    Sides both (const Samples& x, const Samples& z) { Sides y { x, z }; for (size_t i = 0; i < x.size(); i += (size_t) size) { Block b; b.left = &y.l[i]; b.right = &y.r[i]; b.numSamples = (int) std::min ((size_t) size, x.size() - i); b.transport.bpm = 120.0; fx->process (b); } return y; }
    Sides both (const Samples& x) { return both (x, x); }
    Samples run (const Samples& x) { return both (x).l; }
    const EffectDef* def; std::unique_ptr<Effect> fx; int size;
};
Values with (Values a, const Values& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::min (1.0, (double) i / 240.0) * std::sin (kTwoPi * hz * (double) i / kFs)); return x; }
Samples burst (double hz, double peak, double sounds, double seconds) { auto x = sine (hz, peak, sounds); for (size_t i = 0; i < 240; ++i) x[x.size() - 1 - i] *= (float) i / 240.0f; x.resize ((size_t) (seconds * kFs), 0.0f); return x; }
Samples click (double seconds) { Samples x ((size_t) (seconds * kFs), 0.0f); x[48] = 0.5f; return x; }
Samples noise (double amp, double seconds, unsigned s = 7) { Samples n ((size_t) (seconds * kFs)); for (auto& v : n) { s = s * 1664525u + 1013904223u; v = (float) (amp * ((double) (s >> 8) / 8388608.0 - 1.0)); } return n; }
// Four plucked notes with partials.
Samples plucks (double seconds, double amp = 0.12) { Samples x ((size_t) (seconds * kFs), 0.0f); const double hz[4] { 110.0, 164.8, 220.0, 146.8 }; for (int n = 0; n * 0.45 < seconds - 0.45; ++n) for (int k = 1; k < 12; ++k) for (size_t i = 0; i < (size_t) (0.44 * kFs); ++i) { const double t = (double) i / kFs; x[(size_t) (n * 0.45 * kFs) + i] += (float) (amp / k * std::exp (-t * (3.0 + k)) * std::min (1.0, t / 0.002) * std::sin (kTwoPi * hz[n % 4] * k * t)); } return x; }
double level (const Samples& x, double from, double to) { double e = 1.0e-24; const size_t a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs)); for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / (double) (b - a)); }
double all (const Samples& x) { return level (x, 0.0, 1.0e6); }
double peak (const Samples& x) { double p = 0.0; for (float v : x) p = std::isfinite (v) ? std::max (p, (double) std::abs (v)) : 1.0e9; return p; }
double line (const Samples& x, double hz, double from, double to) { std::complex<double> s; double w = 0.0; const size_t a = (size_t) (from * kFs), n = std::min (x.size(), (size_t) (to * kFs)) - a; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (kTwoPi * ((double) i + 0.5) / (double) n); s += h * (double) x[a + i] * std::polar (1.0, -kTwoPi * hz * (double) (a + i) / kFs); w += h; } return db (2.0 * std::abs (s) / w); }
Samples less (const Samples& a, const Samples& b) { Samples d (a.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i]; return d; }
double loudest (const Samples& x, double from, double to) { size_t at = 0; double most = 0.0; for (size_t i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i) if (std::abs (x[i]) > most) { most = std::abs (x[i]); at = i; } return 1000.0 * (double) at / kFs; }
double falls (const Samples& x, double from) { const double top = level (x, from, from + 0.1); for (double t = from; t + 0.1 < (double) x.size() / kFs; t += 0.05) if (level (x, t, t + 0.1) < top - 20.0) return t - from; return 99.0; }
// The middle of the energy of a burst, in ms: when a tone arrives.
double arrives (const Samples& x, double from, double to) { double e = 1.0e-24, m = 0.0; for (size_t i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i) { e += (double) x[i] * x[i]; m += (double) x[i] * x[i] * (double) i / kFs; } return 1000.0 * m / e; }
double begins (const Samples& x) { const double p = 0.2 * peak (x); for (size_t i = 0; i < x.size(); ++i) if (std::abs (x[i]) > p) return 1000.0 * (double) i / kFs; return 0.0; }
// How spiky a stretch is: 3 for noise, far more for single echoes.
double spikes (const Samples& x, double from, double to) { double a = 1.0e-30, b = 0.0; size_t n = 0; for (size_t i = (size_t) (from * kFs); i < std::min (x.size(), (size_t) (to * kFs)); ++i, ++n) { const double p = (double) x[i] * x[i]; a += p; b += p * p; } return b * (double) n / (a * a); }
// Level in steps of 10 ms: how far it goes up and down, dB from its loudest to its softest tenth.
double sways (const Samples& x, double from, double to) { std::vector<double> v; for (double t = from; t + 0.01 < to; t += 0.01) v.push_back (level (x, t, t + 0.01)); std::sort (v.begin(), v.end()); return v[v.size() * 9 / 10] - v[v.size() / 10]; }
// The pitch over time of one tone, in cents from `hz`: the widest it is off to either side.
double bends (const Samples& x, double hz, double from, double to) { double last = 0.0, most = 0.0; bool first = true; for (double t = from; t + 0.02 < to; t += 0.004) { std::complex<double> s; const size_t a = (size_t) (t * kFs); for (size_t i = 0; i < 960; ++i) s += (0.5 - 0.5 * std::cos (kTwoPi * (double) i / 960.0)) * (double) x[a + i] * std::polar (1.0, -kTwoPi * hz * (double) (a + i) / kFs); const double p = std::arg (s); if (! first) { double d = p - last; d -= kTwoPi * std::round (d / kTwoPi); most = std::max (most, std::abs (1200.0 * std::log2 (1.0 + d / (kTwoPi * 0.004 * hz)))); } last = p; first = false; } return most; }

// Every dial and switch from end to end, on every program, against the sound as it stood. `asleep`: "program:control" that rest there.
void turned (const char* id, const char* program, const Values& base, const std::vector<std::string>& asleep, double least)
{
    const auto* def = everything().find (id); const auto x = plucks (2.6); size_t kinds = 1; for (const auto& p : def->info.params) if (p.id == program) kinds = p.choices.size();
    for (size_t k = 0; k < kinds; ++k)
    {
        std::string weakest; double worst = 200.0;
        for (const auto& p : def->info.params)
        {
            if (p.id == program || p.id == "trails" || p.id == "sustain" || p.id == "skip" || std::find (asleep.begin(), asleep.end(), std::to_string (k) + ":" + p.id) != asleep.end() || std::find (asleep.begin(), asleep.end(), "*:" + p.id) != asleep.end()) continue;
            Box a (id, with (base, { { program, (double) k }, { p.id, p.min } })), b (id, with (base, { { program, (double) k }, { p.id, p.max } })); const auto u = a.both (x), v = b.both (x); const double d = std::max (all (less (u.l, v.l)), all (less (u.r, v.r))) - std::max (all (u.l), all (v.l)); if (d < worst) { worst = d; weakest = p.id; }
        }
        within (std::string (id) + ", program " + std::to_string (k + 1) + ": the control that changes least from end to end, " + weakest + ", dB", worst, least, 40.0);
    }
}

void r1()
{
    std::puts ("\nMako R1"); const char* id = "reverb.tidal-rooms"; const Values wet { { "mix", 100.0 }, { "depth", 0.0 } }; enum { spring, hall, plate, bfr, refract, air }; const auto on = [&] (int p, const Values& more = {}) { return with (with (wet, { { "program", (double) p } }), more); };
    { const auto x = plucks (1.4); Box b (id, { { "mix", 0.0 } }); within ("Mix at minimum, no reverb is heard: what is not the dry sound, dB", all (less (b.run (x), x)) - all (x), -300.0, -90.0); }
    { Box b (id, on (bfr)); within ("Mix at maximum, no dry sound: the first 10 ms of a click, dBFS", level (b.run (click (0.2)), 0.0, 0.010), -300.0, -100.0); }
    { const auto x = plucks (3.0); Box a (id, { { "mix", 83.33 } }), b (id, { { "mix", 100.0 } }), c (id, { { "mix", 0.0 } }); const auto y = a.run (x), w = b.run (x), d = c.run (x); double dw = 0, dd = 0, wd = 0, yd = 0, yw = 0; for (size_t i = 0; i < y.size(); ++i) { dd += (double) d[i] * d[i]; dw += (double) d[i] * w[i]; wd += (double) w[i] * w[i]; yd += (double) y[i] * d[i]; yw += (double) y[i] * w[i]; } const double n = dd * wd - dw * dw, p = (yd * wd - yw * dw) / n, q = (yw * dd - yd * dw) / n; within ("equal parts around three o'clock: dry against wet share there, dB", db (p / q), -0.6, 0.6); }
    for (int p : { spring, hall, plate, bfr, refract, air }) { Box a (id, on (p, { { "decay", 2.0 } })), b (id, on (p, { { "decay", 7.0 } })); const auto x = burst (600.0, 0.2, 0.2, 9.0); within ("Decay, program " + std::to_string (p + 1) + ": how much longer 20 dB take at 7 than at 2", falls (b.run (x), 0.5) / falls (a.run (x), 0.5), 1.6, 200.0); }
    // Every one of the six in its own way.
    { Box b (id, on (spring)); const auto y = b.run (burst (350.0, 0.2, 0.012, 0.3)); Box c (id, on (spring)); const auto z = c.run (burst (3600.0, 0.2, 0.012, 0.3)); within ("Spring: 3.6 kHz comes later than 350 Hz on the first way, ms", arrives (z, 0.02, 0.085) - arrives (y, 0.02, 0.060), 8.0, 60.0); }
    { Box b (id, on (plate)); const auto y = b.run (burst (120.0, 0.2, 0.030, 0.3)); Box c (id, on (plate)); const auto z = c.run (burst (5000.0, 0.2, 0.030, 0.3)); within ("Plate: 5 kHz comes sooner than 120 Hz, ms", arrives (y, 0.0, 0.12) - arrives (z, 0.0, 0.12), 6.0, 60.0); }
    for (int p : { spring, plate }) { const auto third = [&] (double x) { Box b (id, on (p, { { "x", x } })); const auto y = b.run (sine (330.0, 0.25, 2.0)); return line (y, 990.0, 1.2, 1.9) - line (y, 330.0, 1.2, 1.9); }; within (std::string (p == spring ? "Spring" : "Plate") + ": X is an overdrive in front, third harmonic at its end, dB", third (10.0), -45.0, -6.0); within ("  and at its beginning", third (0.0), -300.0, -75.0); }
    { Box a (id, on (hall, { { "x", 0.0 } })), b (id, on (hall, { { "x", 10.0 } })); within ("Hall: X is the size, the first wall answers later in the large one, ms", begins (b.run (click (1.0))) - begins (a.run (click (1.0))), 12.0, 200.0); }
    { Box a (id, on (bfr, { { "x", 0.0 }, { "decay", 6.0 } })), b (id, on (bfr, { { "x", 10.0 }, { "decay", 6.0 } })); const double s = spikes (a.run (click (2.5)), 0.6, 2.4), t = spikes (b.run (click (2.5)), 0.6, 2.4); within ("BFR: X at minimum lets the taps be heard, spikes against X at maximum", s / t, 3.0, 1000.0); within ("  smooth at maximum: 3 is noise", t, 2.0, 7.0); }
    { const auto glitch = [&] (double rate, double depth) { Box a (id, on (refract, { { "rate", rate }, { "depth", depth } })), b (id, on (refract, { { "rate", rate }, { "depth", 0.0 } })); const auto x = plucks (6.0); return less (a.run (x), b.run (x)); };
      within ("RFRCT: Depth is how loud the glitches are, 10 against 5, dB", all (glitch (5.0, 10.0)) - all (glitch (5.0, 5.0)), 5.0, 7.0); const auto fills = [] (const Samples& g) { int n = 0, m = 0; for (double t = 1.0; t < 5.9; t += 0.02, ++m) n += level (g, t, t + 0.02) > -70.0; return 100.0 * n / m; }; within ("  Rate is how often: share of the time with a glitch at 0, percent", fills (glitch (0.0, 8.0)), 1.0, 35.0); within ("  and at 10", fills (glitch (10.0, 8.0)), 50.0, 100.0); }
    { const auto shine = [&] (double x) { Box b (id, on (air, { { "x", x } })); const auto y = b.run (sine (330.0, 0.1, 3.0)); double most = -200.0; for (double f = 640.0; f < 681.0; f += 1.0) most = std::max (most, line (y, f, 1.0, 2.9)); return most - line (y, 330.0, 1.0, 2.9); }; within ("Air: X brings the octave in, dB under the note", shine (10.0), -25.0, 6.0); within ("  and at zero it is off", shine (0.0), -300.0, -70.0); }
    // What all of them share.
    { Box b (id, on (hall, { { "decay", 3.0 } })); b.run (burst (500.0, 0.2, 0.4, 0.6)); b.put ("sustain", 1.0); const auto y = b.run (Samples ((size_t) (30 * kFs), 0.0f)); within ("Sustain: what is held after 30 s against after 1 s, dB", level (y, 29.0, 30.0) - level (y, 1.0, 2.0), -1.5, 1.5); { double most = -200.0; for (int k = 0; k < 9; ++k) { const auto h = b.run (Samples ((size_t) (20 * kFs), 0.0f)); most = std::max (most, level (h, 0.0, 20.0)); } within ("  and over three minutes it does not grow, dB", most - level (y, 1.0, 30.0), -1.5, 1.0); } const auto z = b.run (burst (1500.0, 0.2, 0.4, 3.0)); { double most = -200.0; for (double f = 1490.0; f < 1511.0; f += 1.0) most = std::max (most, line (z, f, 0.5, 0.8)); within ("  and what is played over it has a reverb too: 1.5 kHz after its end, dBFS", most, -60.0, -15.0); } b.put ("sustain", 0.0); const auto e = b.run (Samples ((size_t) (8 * kFs), 0.0f)); within ("  let go, it dies away: dB after 7 s", level (e, 7.0, 8.0) - level (y, 29.0, 30.0), -300.0, -50.0); }
    { const auto x = burst (330.0, 0.2, 1.2, 2.5); const auto rise = [&] (double s) { Box b (id, { { "mix", 0.0 }, { "swell", s } }); const auto y = b.run (x); return level (y, 0.02, 0.10) - level (y, 1.0, 1.15); }; within ("Swell on the dry sound: the first 0.1 s against a second later, dB", rise (6.0), -60.0, -12.0); within ("  off at its lowest setting", rise (0.0), -0.3, 0.3); }
    { const auto x = burst (900.0, 0.2, 0.010, 0.8); Box a (id, on (plate, { { "predelay", 0.0 } })), b (id, on (plate, { { "predelay", 200.0 } })); within ("Pre-Delay 200 ms: how much later, ms", loudest (b.run (x), 0.0, 0.8) - loudest (a.run (x), 0.0, 0.8), 195.0, 205.0); }
    { Box n (id, on (hall, { { "width", 0.0 } })), m (id, on (hall)), w (id, on (hall, { { "width", 100.0 } })); const auto x = plucks (2.0); const auto side = [&] (Box& b) { const auto y = b.both (x); return all (less (y.l, y.r)) - all (y.l); }; within ("Width: no difference of the sides at minimum, dB", side (n), -300.0, -90.0); within ("  more than stereo above noon, dB more", side (w) - side (m), 1.0, 8.0); }
    { const auto tone = [&] (const char* k, double hz) { Box a (id, on (hall, { { k, 2.0 } })), b (id, on (hall, { { k, 8.0 } })); const auto x = burst (hz, 0.1, 0.6, 1.5); return all (b.run (x)) - all (a.run (x)); }; within ("Lo: 100 Hz at 8 against 2, dB", tone ("lo", 100.0), 6.0, 30.0); within ("  2 kHz stays", tone ("lo", 2000.0), -1.0, 1.0); within ("High: 6 kHz at 8 against 2, dB", tone ("high", 6000.0), 8.0, 60.0); within ("  150 Hz stays", tone ("high", 150.0), -1.0, 1.0); }
    { const auto around = [&] (double hz) { double e = 0.0; for (double f = 0.88; f < 1.13; f += 0.03) e += std::pow (10.0, all (Box (id, on (hall)).run (sine (f * hz, 0.1, 1.5))) / 10.0) / 9.0; return 10.0 * std::log10 (e); }; within ("low B: around 31 Hz through the hall against around 200 Hz, dB", around (31.0) - around (200.0), -8.0, 4.0); }
    turned (id, "program", { { "mix", 70.0 }, { "depth", 4.0 } }, {}, -40.0);
}

void descent()
{
    std::puts ("\nDescent"); const char* id = "reverb.twenty-corners"; enum { hall, reverse, shimmer }; const auto on = [&] (int m, const Values& more = {}) { return with ({ { "mix", 100.0 }, { "mode", (double) m }, { "up", 0.0 }, { "down", 0.0 }, { "signal", 10.0 } }, more); };
    { const auto x = plucks (1.4); Box b (id, { { "mix", 0.0 } }); within ("Wet Mix down: the instrument alone, dB beside it", all (less (b.run (x), x)) - all (x), -300.0, -90.0); Box c (id, { { "mix", 50.0 }, { "dry", 0.0 } }); within ("Dry Mix at zero: only the effected signal, first 3 ms of a click, dBFS", level (c.run (click (0.2)), 0.0, 0.003), -300.0, -90.0); }
    const auto octave = [&] (int m, const char* knob, double hz, double to) { Box b (id, on (m, { { knob, 10.0 }, { "signal", 0.0 }, { "time", 5.0 } })); const auto y = b.run (sine (hz, 0.1, 3.0)); double most = -200.0; for (double f = 0.985; f < 1.016; f += 0.003) most = std::max (most, line (y, to * f, 1.0, 2.9)); return most - line (y, hz, 1.0, 2.9); };
    for (int m : { hall, reverse, shimmer }) { within ("+1 in mode " + std::to_string (m + 1) + ": 660 Hz over 330 Hz with Dry Signal at zero, dB", octave (m, "up", 330.0, 660.0), 12.0, 200.0); within ("-1: 165 Hz over 330 Hz, dB", octave (m, "down", 330.0, 165.0), 12.0, 200.0); }
    { Box b (id, on (hall, { { "signal", 0.0 } })); within ("Dry Signal, -1 and +1 at zero: nothing goes to the reverb, dBFS", all (b.run (plucks (1.4))), -300.0, -100.0); }
    { Box a (id, on (hall, { { "time", 2.0 } })), b (id, on (hall, { { "time", 7.0 } })); const auto x = burst (500.0, 0.2, 0.2, 9.0); within ("Hall, Reverb Time is the length: 7 against 2", falls (b.run (x), 0.4) / falls (a.run (x), 0.4), 2.5, 40.0); }
    { Box a (id, on (hall, { { "diminish", 0.0 }, { "time", 6.0 } })), b (id, on (hall, { { "diminish", 10.0 }, { "time", 6.0 } })); const double s = spikes (a.run (click (1.5)), 0.25, 1.2), t = spikes (b.run (click (1.5)), 0.25, 1.2); within ("Hall, Diminish is the diffusion: spikes at zero against full", s / t, 1.8, 1000.0); }
    { const auto bright = [&] (double k) { Box a (id, on (hall, { { "tweak", k } })), b (id, on (hall, { { "tweak", k } })); return all (a.run (burst (5000.0, 0.1, 0.4, 2.0))) - all (b.run (burst (300.0, 0.1, 0.4, 2.0))); }; within ("Hall, Tweak is the damping: 5 kHz falls from zero to full, dB", bright (10.0) - bright (0.0), -60.0, -10.0); }
    { Box a (id, on (reverse, { { "time", 0.0 } })), b (id, on (reverse, { { "time", 5.0 } })); const auto x = burst (400.0, 0.2, 0.05, 3.0); within ("Reverse, Reverb Time is the pre-delay: how much later it comes at 5, ms", arrives (b.run (x), 0.0, 1.5) - arrives (a.run (x), 0.0, 1.5), 80.0, 1200.0); }
    { // A falling tone comes back rising.
      Samples x ((size_t) (2.5 * kFs), 0.0f); double p = 0.0; for (size_t i = 0; i < (size_t) (0.35 * kFs); ++i) { p += kTwoPi * (i < (size_t) (0.175 * kFs) ? 1200.0 : 400.0) / kFs; x[i] = (float) (0.2 * std::sin (p)); } Box b (id, on (reverse, { { "time", 5.0 }, { "diminish", 0.0 }, { "tweak", 8.0 } })); const auto y = b.run (x); const auto when = [&] (double hz) { double e = 1e-20, m = 0; for (double t = 0.36; t < 1.4; t += 0.02) { const double v = std::pow (10.0, line (y, hz, t, t + 0.04) / 10.0); e += v; m += v * t; } return m / e; }; within ("  what was played first comes last: 1.2 kHz after 400 Hz, s", when (1200.0) - when (400.0), 0.05, 0.6); }
    { Box a (id, on (reverse, { { "diminish", 1.0 } })), b (id, on (reverse, { { "diminish", 8.0 } })); const auto x = burst (400.0, 0.2, 0.2, 9.0); within ("Reverse, Diminish is the length: 8 against 1", falls (b.run (x), 1.3) / falls (a.run (x), 1.3), 1.8, 60.0); }
    { const auto up = [&] (double d) { Box b (id, on (shimmer, { { "diminish", d }, { "up", 7.0 }, { "signal", 6.0 }, { "time", 6.0 } })); const auto y = b.run (sine (220.0, 0.1, 6.0)); double most = -200.0; for (double f = 0.98; f < 1.021; f += 0.004) most = std::max (most, line (y, 880.0 * f, 3.0, 5.9)); return most - line (y, 220.0, 3.0, 5.9); }; within ("Shimmer, Diminish stacks the voices: two octaves up at full against zero, dB more", up (10.0) - up (0.0), 12.0, 200.0); }
    { Box b (id, on (shimmer, { { "diminish", 10.0 }, { "up", 10.0 }, { "down", 10.0 }, { "time", 10.0 }, { "tweak", 10.0 } })); const auto x = noise (0.5, 6.0); b.run (x); const auto y = b.run (Samples ((size_t) (90 * kFs), 0.0f)); within ("  everything up: it dies away all the same, last seconds against the first, dB", level (y, 80.0, 90.0) - level (y, 0.0, 5.0), -300.0, -6.0); }
    { Box b (id, on (hall)); within ("low B: 31 Hz through the hall against 200 Hz, dB", all (b.run (sine (31.0, 0.1, 2.0))) - all (Box (id, on (hall)).run (sine (200.0, 0.1, 2.0))), -10.0, 8.0); }
    turned (id, "mode", { { "mix", 60.0 }, { "up", 3.0 }, { "down", 2.0 }, { "dry", 5.0 } }, {}, -30.0);
}

void voyager()
{
    std::puts ("\nVoyager MKII"); const char* id = "drive.sextant"; const auto at = [&] (const Values& v, double hz, double amp = 1.0e-3) { Box b (id, v); const auto x = sine (hz, amp, 0.8); return line (b.run (x), hz, 0.5, 0.78) - line (x, hz, 0.5, 0.78); };
    const Values low { { "gain", 1.0 } };
    for (const auto& [f, hz] : std::vector<std::pair<double, double>> { { 0.0, 250.0 }, { 10.0, 2000.0 } })
    {
        double top = -200.0, place = 0.0; for (double h = 120.0; h < 4500.0; h *= 1.06) { const double d = at (with (low, { { "mid", 10.0 }, { "freq", f } }), h) - at (with (low, { { "mid-on", 0.0 } }), h); if (d > top) { top = d; place = h; } }
        within ("Freq at its end: the middle of the band, Hz", place, 0.88 * hz, 1.12 * hz); within ("  Mid full: +12 dB", top, 11.0, 13.0); within ("  Mid down: -12 dB", at (with (low, { { "mid", 0.0 }, { "freq", f } }), place) - at (with (low, { { "mid-on", 0.0 } }), place), -13.0, -11.0);
    }
    { double off = 0.0; for (double h : { 60.0, 200.0, 700.0, 1500.0, 4000.0 }) off = std::max (off, std::abs (at (with (low, { { "mid", 5.0 } }), h) - at (with (low, { { "mid-on", 0.0 } }), h))); within ("  Mid in the middle or switched out: the same, dB", off, 0.0, 0.1); }
    within ("Modes 2 and 5 have more bass: 60 Hz, 2 against 1, dB", at (with (low, { { "mode", 1.0 } }), 60.0) - at (low, 60.0), 1.0, 7.0); within ("  5 against 4", at (with (low, { { "mode", 4.0 } }), 60.0) - at (with (low, { { "mode", 3.0 } }), 60.0), 1.0, 7.0); within ("  1 kHz stays", at (with (low, { { "mode", 1.0 } }), 1000.0) - at (low, 1000.0), -0.3, 0.3);
    { const auto second = [&] (int m) { Box b (id, { { "gain", 6.0 }, { "mode", (double) m } }); const auto y = b.run (sine (220.0, 0.12, 0.8)); return line (y, 440.0, 0.4, 0.78) - line (y, 220.0, 0.4, 0.78); }; within ("Mode 3 is even: no second harmonic, dB", second (2), -300.0, -90.0); within ("  4 is uneven", second (3), -55.0, -15.0);
      const auto squeeze = [&] (int m) { Box a (id, { { "gain", 5.0 }, { "mode", (double) m } }), b (id, { { "gain", 5.0 }, { "mode", (double) m } }); return 20.0 - (all (a.run (sine (330.0, 0.1, 0.6))) - all (b.run (sine (330.0, 0.01, 0.6)))); }; const double g = squeeze (0), s = squeeze (2), u = squeeze (3); std::printf ("      of 20 dB more in, held back: germanium %.1f, silicon %.1f, uneven %.1f\n", g, s, u); yes ("germanium holds back most, silicon less, uneven silicon least", g > s + 1.0 && s > u + 0.5); }
    { const auto dirt = [&] (double g) { Box b (id, { { "gain", g } }); const auto y = b.run (sine (330.0, 0.03, 0.8)); return line (y, 990.0, 0.4, 0.78) - line (y, 330.0, 0.4, 0.78); }; within ("Gain at zero: nearly clean, third harmonic, dB", dirt (0.0), -80.0, -20.0); within ("  and full, dB", dirt (10.0), -16.0, -5.0); }
    within ("Tone: 5 kHz from one end to the other, dB", at (with (low, { { "tone", 10.0 } }), 5000.0) - at (with (low, { { "tone", 0.0 } }), 5000.0), 8.0, 30.0); within ("low B: 31 Hz against 200 Hz at the defaults, dB", at ({}, 31.0) - at ({}, 200.0), -10.0, 3.0);
    turned (id, "mode", { { "mid", 7.0 } }, {}, -32.0);
}

void m1()
{
    std::puts ("\nMako M1"); const char* id = "modulation.six-currents"; enum { chorus, phaser, tremolo, vibrato, rotary, filter }; const auto on = [&] (int p, int t, const Values& more = {}) { return with ({ { "program", (double) p }, { "type", (double) t }, { "tone", 10.0 } }, more); };
    { const auto wide = [&] (double x) { Box b (id, on (vibrato, 0, { { "depth", x }, { "rate", 4.0 } })); return bends (b.run (sine (660.0, 0.1, 2.0)), 660.0, 0.5, 1.9); }; within ("Vibrato: no movement with Depth at zero, cents", wide (0.0), 0.0, 1.0); within ("  and at ten", wide (10.0), 25.0, 160.0); }
    { // Lag: "the maximum allowed amount of detuning".
      const auto most = [&] (double x) { Box b (id, on (chorus, 0, { { "x", x }, { "depth", 10.0 }, { "rate", 6.0 } })), c (id, on (chorus, 0, { { "x", x }, { "depth", 0.0 }, { "rate", 6.0 } })); const auto s = sine (880.0, 0.1, 2.0); (void) c; auto y = b.run (s); for (size_t i = 0; i < y.size(); ++i) y[i] -= 0.74f * s[i]; return bends (y, 880.0, 0.5, 1.9); }; within ("Chorus, X is Lag: a voice is out of tune by no more than, at zero, cents", most (0.0), 0.2, 5.0); within ("  and at ten", most (10.0), 20.0, 75.0); }
    { const auto notches = [&] (int t) { int n = 0; double was = 0.0, before = 0.0; bool first = true; for (double f = 40.0; f < 12000.0; f *= 1.035) { Box b (id, on (phaser, t, { { "depth", 0.0 }, { "x", 0.0 } })); const auto x = sine (f, 0.1, 0.35); const double d = all (b.run (x)) - all (x); if (! first && was < before && was < d && was < -8.0) ++n; before = was; was = d; first = false; } return n; }; within ("Phaser I, two stages: one notch", notches (0), 1.0, 1.0); within ("Phaser II, four stages: two notches", notches (1), 2.0, 2.0); within ("Phaser III, cells and capacitors of the Univibe: notches", notches (2), 1.0, 2.0); }
    { Box b (id, on (tremolo, 0, { { "depth", 10.0 }, { "rate", 3.0 } })); within ("Tremolo I: up and down at full depth, dB", sways (b.run (sine (500.0, 0.1, 2.0)), 0.3, 1.9), 15.0, 80.0); }
    { Box b (id, on (tremolo, 1, { { "depth", 10.0 }, { "rate", 2.0 } })); auto x = sine (150.0, 0.1, 2.0); const auto h = sine (4000.0, 0.1, 2.0); for (size_t i = 0; i < x.size(); ++i) x[i] += h[i]; const auto y = b.run (x); double s = 0, a = 0, c = 0; for (double t = 0.5; t < 1.9; t += 0.03) { const double p = std::pow (10.0, line (y, 150.0, t, t + 0.05) / 20.0) - 0.05, q = std::pow (10.0, line (y, 4000.0, t, t + 0.05) / 20.0) - 0.05; s += p * q; a += p * p; c += q * q; } within ("Tremolo II, harmonic: lows go down while highs come up, correlation", s / std::sqrt (a * c), -1.0, -0.7); }
    { std::vector<Samples> y; for (int g = 0; g < 3; ++g) for (int k = 0; k < 5; ++k) { Box b (id, on (tremolo, 2, { { "depth", 10.0 }, { "rate", 2.0 }, { "shape", (double) g }, { "sym", 2.5 * k } })); y.push_back (b.run (sine (400.0, 0.1, 2.2))); } double least = 200.0; for (size_t i = 0; i < y.size(); ++i) for (size_t k = i + 1; k < y.size(); ++k) least = std::min (least, all (less (y[i], y[k])) - all (y[i])); within ("Tremolo III: three groups of five patterns, all different, the closest two, dB", least, -20.0, 20.0); }
    { const auto apart = [&] (double x) { Box b (id, on (tremolo, 0, { { "depth", 10.0 }, { "rate", 2.0 }, { "x", x } })); const auto y = b.both (sine (400.0, 0.1, 2.5)); double most = 0.0; for (double t = 0.4; t < 2.4; t += 0.02) most = std::max (most, std::abs (level (y.l, t, t + 0.02) - level (y.r, t, t + 0.02))); return most; }; within ("Tremolo, X: both sides together at zero, dB apart", apart (0.0), 0.0, 0.01); within ("  and against each other at ten", apart (10.0), 20.0, 200.0); }
    for (const auto& [dial, rpm] : std::vector<std::pair<double, double>> { { 0.05, 33.333 }, { 0.8, 45.0 }, { 12.0, 78.0 } }) { Box b (id, on (vibrato, 1, { { "rate", dial }, { "depth", 10.0 } })); const auto y = b.run (sine (1000.0, 0.1, 12.0)); std::vector<double> c; double last = 0.0; bool first = true; for (double t = 1.0; t < 11.9; t += 0.01) { std::complex<double> s; const auto a = (size_t) (t * kFs); for (size_t i = 0; i < 960; ++i) s += (double) y[a + i] * std::polar (1.0, -kTwoPi * 1000.0 * (double) (a + i) / kFs); const double p = std::arg (s); if (! first) { double d = p - last; d -= kTwoPi * std::round (d / kTwoPi); c.push_back (d); } last = p; first = false; } double best = 0.0, at = 0.0; for (double f = 0.3; f < 2.0; f += 0.005) { std::complex<double> s; for (size_t i = 0; i < c.size(); ++i) s += c[i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) c.size())) * std::polar (1.0, -kTwoPi * f * 0.01 * (double) i); if (std::abs (s) > best) { best = std::abs (s); at = f; } } within ("Vinyl: Rate picks the speed of the record, turns a minute", 60.0 * at, rpm - 1.5, rpm + 1.5); }
    { const auto quick = [&] (double x) { Box b (id, on (vibrato, 2, { { "x", x }, { "depth", 0.0 } })); return bends (b.run (sine (1000.0, 0.1, 2.0)), 1000.0, 0.5, 1.9); }; within ("Tape, X is the flutter: cents at ten", quick (10.0), 5.0, 40.0); within ("  and at zero", quick (0.0), 0.0, 1.0); }
    { const auto spins = [&] (double spin) { Box b (id, on (rotary, 0, { { "spin", spin }, { "depth", 8.0 } })); const auto y = b.run (noise (0.1, 6.0));      // noise: a single tone also rises and falls where two openings meet
      int n = 0; double mean = 0.0; std::vector<double> v; for (double t = 3.0; t < 5.9; t += 0.008) v.push_back (level (y, t, t + (spin > 0.5 ? 0.03 : 0.16))); for (double d : v) mean += d / (double) v.size(); double smooth = v[0]; bool up = false; for (double d : v) { smooth += 0.3 * (d - smooth); if (smooth > mean + 0.5 && ! up) { up = true; ++n; } if (smooth < mean - 0.5) up = false; } return n / 2.9; }; const double slow = spins (0.0), fast = spins (1.0); within ("Rotary: how often the horn comes by, slow, Hz", slow, 0.3, 2.5); within ("  fast", fast, 4.5, 15.0); Box b (id, on (rotary, 0, { { "spin", 1.0 } })); b.run (sine (2000.0, 0.1, 1.0)); b.put ("spin", 2.0); const auto y = b.run (sine (2000.0, 0.1, 7.0)); within ("  braked it stands: up and down after six seconds, dB", sways (y, 6.0, 6.9), 0.0, 1.5); }
    { const auto moves = [&] (int t, double hz) { Box b (id, on (rotary, t, { { "spin", 1.0 }, { "x", 0.0 } })); return sways (b.run (sine (hz, 0.1, 3.0)), 1.5, 2.9); }; within ("Rotary II, horn only: 3 kHz moves, dB", moves (1, 3000.0), 2.0, 60.0); within ("  120 Hz comes out of a drum that stands still", moves (1, 120.0), 0.0, 1.2); within ("Rotary III, drum only: 120 Hz moves, dB", moves (2, 120.0), 0.8, 60.0); within ("  3 kHz stands", moves (2, 3000.0), 0.0, 0.8); }
    { const auto at = [&] (int t, double hz, double x = 0.0) { Box b (id, on (filter, t, { { "depth", 0.0 }, { "tone", 5.0 }, { "x", x } })); const auto s = sine (hz, 0.05, 0.6); return all (b.run (s)) - all (s); }; within ("Filter I: low-pass, 6 kHz under 100 Hz, dB", at (0, 6000.0) - at (0, 100.0), -90.0, -25.0); within ("Filter II: high-pass, 60 Hz under 6 kHz, dB", at (1, 60.0) - at (1, 6000.0), -90.0, -25.0); within ("Filter III: band-pass, both ends under the middle, dB", std::max (at (2, 60.0), at (2, 9000.0)) - at (2, 730.0), -90.0, -12.0); within ("X: a peak at the corner, dB more", (at (0, 730.0, 10.0) - at (0, 100.0, 10.0)) - (at (0, 730.0) - at (0, 100.0)), 10.0, 40.0); }
    { const auto opens = [&] (int p, double amp) { Box b (id, on (p, 0, { { "tone", 2.0 }, { "depth", 0.0 }, { "env", 10.0 }, { "lofi", 10.0 } })); const auto x = sine (330.0, amp, 1.0), h = sine (3300.0, 0.1 * amp, 1.0); auto s = x; for (size_t i = 0; i < s.size(); ++i) s[i] += h[i]; const auto y = b.run (s); return line (y, 3300.0, 0.4, 0.9) - line (y, 330.0, 0.4, 0.9); }; within ("Env opens the tone with the playing: 3.3 kHz, loud against soft, dB", opens (tremolo, 0.3) - opens (tremolo, 0.01), 4.0, 40.0); within ("  on Filter its middle", opens (filter, 0.3) - opens (filter, 0.01), 8.0, 60.0); }
    { // Sym: with a triangle at its minimum it is a saw. The slope up against the slope down.
      const auto lean = [&] (double s) { Box b (id, on (tremolo, 0, { { "depth", 10.0 }, { "rate", 1.0 }, { "shape", 1.0 }, { "sym", s } })); const auto y = b.run (sine (500.0, 0.1, 4.0)); int up = 0, down = 0; double was = 0; for (double t = 1.0; t < 3.9; t += 0.02) { const double v = std::pow (10.0, level (y, t, t + 0.02) / 20.0); if (t > 1.0) (v > was ? up : down)++; was = v; } return (double) up / (up + down); }; within ("Sym at minimum with a triangle: a saw, share of the turn that rises", lean (0.0), 0.0, 0.12); within ("  at noon", lean (5.0), 0.42, 0.58); within ("  at maximum", lean (10.0), 0.88, 1.0); }
    { const auto x = plucks (1.4); Box a (id, on (tremolo, 0, { { "depth", 3.0 } })), b (id, on (tremolo, 0, { { "depth", 3.0 }, { "drive", 8.0 }, { "space", 8.0 }, { "age", 4.0 }, { "noise", 8.0 }, { "warble", 8.0 }, { "env", 8.0 }, { "lofi", 0.0 } })); const auto y = a.run (x); within ("Lo-Fi at minimum turns all of them off, no matter how they stand, dB", all (less (y, b.run (x))) - all (y), -300.0, -100.0); }
    { const auto band = [&] (double age, double hz) { Box b (id, on (tremolo, 0, { { "depth", 0.0 }, { "age", age }, { "lofi", 10.0 } })); const auto s = sine (hz, 0.05, 0.6); return all (b.run (s)) - all (s); }; double last[2] { 3.0, 3.0 }; bool less1 = true; for (int a = 0; a < 5; ++a) { const double lo = band (a, 80.0), hi = band (a, 8000.0); less1 = less1 && lo < last[0] && hi < last[1] - 0.5; last[0] = lo; last[1] = hi; std::printf ("      Age %d: 80 Hz %.1f dB, 1 kHz %.1f dB, 8 kHz %.1f dB\n", a, lo, band (a, 1000.0), hi); } yes ("Age, five steps: each takes more of the lows and the highs", less1); }
    { Box b (id, on (chorus, 0, { { "skip", 0.0 }, { "rate", 4.0 } })); b.run (plucks (1.0)); b.put ("skip", 1.0); const auto y = b.run (plucks (2.0)); double c = 0, e = 1e-20; for (size_t i = (size_t) (0.5 * kFs); i < (size_t) (1.5 * kFs); ++i) { c += (double) y[i] * y[i + 12000]; e += (double) y[i] * y[i]; } within ("Skip: a quarter of a second at 4 Hz comes again and again, likeness of one turn and the next", c / e, 0.98, 1.02); }
    { const auto x = plucks (3.0); for (int p = 0; p < 6; ++p) for (int k = 0; k < (p == filter ? 1 : 3); ++k) { Box b (id, on (p, k, { { "rate", 1.5 }, { "spin", 1.0 } })); within ("program " + std::to_string (p + 1) + ", type " + std::to_string (k + 1) + ": as loud as what goes in, dB", all (b.run (x)) - all (x), -4.5, 2.5); } }
    within ("Output at maximum: +4 dB", all (Box (id, on (tremolo, 0, { { "volume", 4.0 } })).run (plucks (1.4))) - all (Box (id, on (tremolo, 0)).run (plucks (1.4))), 3.95, 4.05);
    for (int t = 0; t < 3; ++t) turned (id, "program", { { "type", (double) t }, { "lofi", 6.0 }, { "env", 3.0 }, { "drive", 2.0 }, { "space", 3.0 }, { "noise", 3.0 }, { "warble", 3.0 }, { "age", 1.0 }, { "tone", 6.0 } }, { "0:spin", "1:spin", "2:spin", "3:spin", "5:spin", "4:shape", "*:type" }, -46.0);
}

void hard()
{
    std::puts ("\nAll four");
    for (const auto& [id, name, kinds] : std::vector<std::tuple<const char*, const char*, int>> { { "reverb.tidal-rooms", "program", 6 }, { "reverb.twenty-corners", "mode", 3 }, { "drive.sextant", "mode", 5 }, { "modulation.six-currents", "program", 6 } })
        for (int k = 0; k < kinds; ++k)
        {
            Values far; for (const auto& p : everything().find (id)->info.params) if (p.id != name && p.id != "sustain" && p.id != "skip") far.push_back ({ p.id, p.max }); far.push_back ({ name, (double) k }); const std::string who = std::string (id) + " " + std::to_string (k + 1);
            const auto x = plucks (1.2, 0.25); Box a (id, far, 64), b (id, far, 16), c (id, far, 7); const auto y = a.both (x), z = b.both (x), w = c.both (x); yes (who + ": blocks of 64, 16 and 7, the same bits", y.l == z.l && y.r == z.r && y.l == w.l && y.r == w.r);
            if (std::string (id) != "modulation.six-currents") { Box q (id, far); within ("  silence, dBFS", db (peak (q.run (Samples (48000, 0.0f)))), -260.0, -100.0); }
            for (double rate : { 44100.0, 96000.0, 192000.0 }) { Box q (id, far, 64, rate); auto n = noise (1.0, 0.8); n[5000] = 40.0f; const auto loud = q.both (n); if (std::max (peak (loud.l), peak (loud.r)) > 400.0) yes (who + ": bounded with everything up at " + std::to_string ((int) rate), false); }
            Box q (id, far); auto n = noise (4.0, 3.0); within ("  noise at +12 dBFS, everything up: peak", peak (q.run (n)), 1.0e-5, 400.0);
        }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only.empty() || only == "r1") r1(); if (only.empty() || only == "descent") descent(); if (only.empty() || only == "voyager") voyager(); if (only.empty() || only == "m1") m1(); if (only.empty() || only == "all") hard();
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed == 0 ? 0 : 1;
}
