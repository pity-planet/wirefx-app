// Five compact pedals of one maker against their drawings and manuals: CH-1, BF-2, PH-3, DD-3, OC-5.
#include "../Source/dsp/effects/delay/register.h"
#include "../Source/dsp/effects/modulation/register.h"
#include "../Source/dsp/effects/pitch/register.h"
#include "../Source/dsp/core/CircuitEffect.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = dsp::kPi; using Samples = std::vector<float>; using Cx = std::complex<double>; using Settings = std::vector<std::pair<std::string, double>>;
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-78s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-15)); }

struct Box
{
    Box (const char* id, const Settings& to)
    {
        static const Registry all = [] { Registry r; registerModulation (r); registerDelay (r); registerPitch (r); return r; }();
        def = all.find (id); if (def == nullptr) { std::printf ("FAIL no %s\n", id); std::exit (1); }
        fx = def->create(); fx->prepare (kFs, 64);
        for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def);
        for (const auto& [n, v] : to) put (n, v);
        fx->reset();
    }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("FAIL no %s\n", id.c_str()); ++failed; }
    std::pair<Samples, Samples> both (Samples l, Samples r) { for (size_t i = 0; i < l.size(); i += 64) { Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (64, l.size() - i); fx->process (b); } return { l, r }; }
    Samples run (const Samples& x) { return both (x, x).first; }
    const EffectDef* def; std::unique_ptr<Effect> fx;
};
Cx line (const Samples& x, double hz, size_t from, size_t n) { Cx s; double w = 0.0; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n); s += h * (double) x[from + i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / kFs); w += h; } return 2.0 * s / w; }
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
double gain (const char* id, const Settings& s, double hz, double peak = 0.003, bool right = false) { Box b (id, s); const auto x = sine (hz, peak, 0.9); const auto [l, r] = b.both (x, x); return db (std::abs (line (right ? r : l, hz, 24000, 19200)) / peak); }
double rms (const Samples& x, size_t from, size_t n) { double e = 0.0; for (size_t i = from; i < from + n; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / (double) n); }
// Milliseconds from an impulse to the largest sample of what comes back, and what is left later.
double firstAt (const Samples& y, size_t at) { size_t best = at + 8; for (size_t i = at + 8; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[best])) best = i; return (double) (best - at) / 48.0; }
Samples pulse (double seconds, size_t at = 4800, float size = 0.02f) { Samples x ((size_t) (seconds * kFs), 0.0f); x[at] = size; return x; }
// Strongest line that is no harmonic of a tone near 1 kHz at -12 dBFS, against the tone.
double folded (const char* id, const Settings& s)
{
    constexpr size_t n = 32768; constexpr size_t tone = 683; const double hz = (double) tone * kFs / n; Box b (id, s); const auto y = b.run (sine (hz, 0.25, 2.2)); const size_t from = y.size() - n; double most = 0.0; const double own = std::abs (line (y, hz, from, n));
    for (size_t k = 30; k * kFs / n < 18000.0; k += 3) { const size_t off = k % tone; if (off < 8 || off > tone - 8) continue; most = std::max (most, std::abs (line (y, (double) k * kFs / n, from, n))); }
    return db (most / own);
}
// Share of the energy at the partials of `root`, dB of what lies elsewhere.
double elsewhere (const Samples& y, double root)
{
    constexpr size_t n = 65536; const size_t from = y.size() - n; double good = 0.0, all = 0.0; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / n); all += h * h * (double) y[from + i] * y[from + i]; }
    for (int k = 1; k * root < 6000.0 && k < 60; ++k) for (int o = -3; o <= 3; ++o) good += std::norm (line (y, k * root + o * kFs / n, from, n));
    return 10.0 * std::log10 (std::max (1.0e-9, 1.0 - good * n / 8.0 / all / 1.0));
}
Samples stringNote (double hz, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) { double z = 0.0; for (int h = 1; h * hz < 5000.0 && h < 30; ++h) z += std::sin (2.0 * kPi * hz * h * (double) i / kFs + h * h * 0.7) / std::pow (h, 1.3); x[i] = (float) (0.12 * z); } return x; }

void superChorus()
{
    std::puts ("\nCH-1 against the drawing of April 1989");
    const char* id = "modulation.clearwater-chorus";
    // The two filters and couplings around the line are taken from the pedal with the EQ open; the EQ itself is worked out by hand: 1k and the pot into 1.2 nF, loaded by 33 nF and 1M.
    double worst = 0.0; for (double turn : { 0.0, 3.0, 5.0, 8.0 }) for (double hz : { 200.0, 700.0, 1500.0, 4000.0 })
    {
        const double left = 250.0e3 * circuit::taperFraction (circuit::Taper::audio, 1.0 - turn / 10.0); const auto low = [&] (double r) { const Cx s (0.0, 2.0 * kPi * hz), load = 1.0 / (s * 1.2e-9 + 1.0 / (1.0e6 + 1.0 / (s * 33.0e-9))); return db (std::abs (load / (load + r))); };
        const Settings s { { "depth", 0 }, { "elevel", 10 }, { "mix", 100 }, { "level", 0 } }; auto a = s, b = s; a.push_back ({ "eq", turn }); b.push_back ({ "eq", 10 });
        worst = std::max (worst, std::abs (gain (id, a, hz) - gain (id, b, hz) - low (1001.0 + left) + low (1001.0)));
    }
    within ("EQ against 250k and 1.2 nF, 16 places, dB", worst, 0.0, 0.25);
    const Settings wet { { "depth", 0 }, { "eq", 10 }, { "mix", 100 }, { "level", 0 } }; auto closed = wet, open = wet; closed.push_back ({ "elevel", 0 }); open.push_back ({ "elevel", 10 });
    const double load = 1.0 / (1.0 / 39.0e3 + 1.0 / 1.0e6), ends = db ((250.0e3 + load) / load); within ("E.Level from one end to the other: 250k in front of 39k beside 1M, dB", gain (id, open, 700.0) - gain (id, closed, 700.0), ends - 0.1, ends + 0.1);
    within ("A + B: the second jack is the plain guitar, dB", gain (id, { { "output", 1 }, { "level", 0 } }, 700.0, 0.003, true), -0.1, 0.1);
    { Box b (id, { { "output", 1 }, { "depth", 0 }, { "level", 0 }, { "elevel", 10 } }); const auto y = b.run (pulse (0.4, 4800, 0.2f)); double before = 0.0; for (size_t i = 4800; i < 4800 + 120; ++i) before = std::max (before, (double) std::abs (y[i])); within ("A + B: nothing direct is left in the first jack, dB", db (before / 0.2), -200.0, -60.0); within ("delay with the sweep at rest, ms", firstAt (y, 4800), 4.6, 5.1); }
    within ("folding at the default without the sweep, dB", folded (id, { { "depth", 0 } }), -200.0, -60.0);
}
void flanger()
{
    std::puts ("\nBF-2 against its trace");
    const char* id = "modulation.lilac-flanger"; const Settings still { { "depth", 0 }, { "res", 0 }, { "mix", 100 }, { "level", 0 } };
    for (const auto& [turn, lo, hi] : { std::tuple { 0.0, 10.1, 10.9 }, std::tuple { 10.0, 0.95, 1.25 } }) { auto s = still; s.push_back ({ "manual", turn }); Box b (id, s); within ("delay with Manual at " + std::to_string ((int) turn) + ", ms", firstAt (b.run (pulse (0.3)), 4800), lo, hi); }
    for (double turn : { 0.0, 3.0, 5.0, 8.0, 10.0 }) { Box b (id, { { "depth", 0 }, { "res", 10 }, { "manual", turn } }); const auto y = b.run (pulse (3.0)); within ("Res full up at Manual " + std::to_string ((int) turn) + " dies away: fall from 0.1 to 2.5 s, dB", db (rms (y, 9600, 4800) / rms (y, 124800, 4800)), 6.0, 200.0); }
    { Box b (id, { { "depth", 0 }, { "res", 10 }, { "manual", 3 } }); const auto y = b.run (pulse (1.0)); Box c (id, { { "depth", 0 }, { "res", 0 }, { "manual", 3 } }); const auto z = c.run (pulse (1.0)); within ("Res rings: louder after 60 ms than without, dB", db (rms (y, 7680, 2400) / (rms (z, 7680, 2400) + 1.0e-9)), 20.0, 200.0); }
    // The capacitor of the clock: how far the pitch of the wet sound is bent grows with the rate at first, and is held back when it is fast.
    const auto bent = [&] (double knob) { Box b (id, { { "depth", 10 }, { "res", 0 }, { "mix", 100 }, { "rate", knob } }); const auto y = b.run (sine (400.0, 0.02, 6.0)); double most = 0.0, last = 0.0; Cx before = line (y, 400.0, 48000, 960); for (size_t i = 48480; i + 960 < y.size(); i += 480) { const Cx now = line (y, 400.0, i, 960); last = std::arg (now * std::conj (before)) / (2.0 * kPi * 0.01); most = std::max (most, std::abs (last)); before = now; } return most; };
    const double slow = bent (5.0), fast = bent (10.0); within ("fast sweeps shrink: bend at Rate 10 against 5, in Rate 10 times as fast", fast / slow, 0.5, 4.0);
    within ("folding at the default without the sweep, dB", folded (id, { { "depth", 0 } }), -200.0, -60.0);
}
void phaser()
{
    std::puts ("\nPH-3 against its manual");
    const char* id = "modulation.juniper-phaser"; constexpr const char* names[] { "4", "8", "10", "12", "Fall", "Rise", "Step" }; const int wanted[] { 2, 4, 5, 3 };
    for (int kind = 0; kind < 4; ++kind)
    {
        std::vector<double> g; for (double hz = 40.0; hz < 9000.0; hz *= 1.03) g.push_back (gain (id, { { "stage", kind }, { "rate", 0 }, { "depth", 0 }, { "res", 0 } }, hz)); int notches = 0; for (size_t i = 1; i + 1 < g.size(); ++i) if (g[i] < g[i - 1] && g[i] <= g[i + 1] && g[i] < -9.0) ++notches;
        within (std::string ("notches of kind ") + names[kind], notches, wanted[kind], wanted[kind]);
    }
    // White noise, in frames: where the levels of the bands move to.
    const auto course = [&] (int kind, double rate, double depth) { Box b (id, { { "stage", kind }, { "rate", rate }, { "depth", depth }, { "res", 0 } }); dsp::Noise n (77); Samples x (48000 * 5); for (auto& v : x) v = (float) (0.05 * n.next()); const auto y = b.run (x); std::vector<std::vector<double>> out; for (size_t at = 24000; at + 4800 <= y.size(); at += 4800) { std::vector<double> row; for (double hz = 300.0; hz < 5000.0; hz *= 1.12) { double e = 0.0; for (int k = -4; k <= 4; ++k) e += std::norm (line (y, hz * (1.0 + 0.012 * k), at, 4800)); double q = 0.0; for (int k = -4; k <= 4; ++k) q += std::norm (line (x, hz * (1.0 + 0.012 * k), at, 4800)); row.push_back (10.0 * std::log10 (e / q)); } out.push_back (row); } return out; };
    const auto way = [&] (const std::vector<std::vector<double>>& c) { double up = 0.0, down = 0.0; for (size_t t = 1; t < c.size(); ++t) for (size_t k = 1; k + 1 < c[t].size(); ++k) { up += c[t][k + 1] * c[t - 1][k]; down += c[t][k - 1] * c[t - 1][k]; } return (up - down) / std::max (std::abs (up), std::abs (down)); };
    within ("Rise: what is there moves up", way (course (5, 4.0, 10.0)), 0.02, 2.0); within ("Fall: what is there moves down", way (course (4, 4.0, 10.0)), -2.0, -0.02);
    const auto moved = [&] (int kind, double rate, double depth) { const auto c = course (kind, rate, depth); double e = 0.0; int n = 0; for (size_t t = 1; t < c.size(); ++t) for (size_t k = 0; k < c[t].size(); ++k) { e += std::abs (c[t][k] - c[0][k]); ++n; } return e / n; };
    within ("Rate at MIN: the filter stands still, dB of movement", moved (1, 0.0, 7.0), 0.0, 1.6); within ("Depth at MIN: it stands still", moved (1, 5.0, 0.0), 0.0, 1.6); within ("Depth at MIN: Rise goes on", moved (5, 4.0, 0.0), 1.7, 30.0); within ("Step moves", moved (6, 4.0, 10.0), 2.5, 30.0);
    within ("folding at the default, standing, dB", folded (id, { { "rate", 0 } }), -200.0, -60.0);
}
void digital()
{
    std::puts ("\nDD-3 against its manual and service notes");
    const char* id = "delay.chalk-line"; const double top[] { 50.0, 200.0, 800.0 };
    for (int mode = 0; mode < 3; ++mode) for (double turn : { 0.0, 10.0 }) { Box b (id, { { "mode", mode }, { "dtime", turn }, { "fback", 0 }, { "elevel", 10 }, { "output", 1 } }); const double t = top[mode] * (0.25 + 0.075 * turn); within ("time, ms", firstAt (b.run (pulse (1.1)), 4800), t, t + 0.6); }
    const Settings wet { { "mode", 0 }, { "dtime", 0 }, { "fback", 0 }, { "elevel", 10 }, { "output", 1 } }; const double middle = gain (id, wet, 1000.0, 0.1);
    within ("delay sound at 7 kHz against 1 kHz, dB (+1/-3)", gain (id, wet, 7000.0, 0.02) - middle, -3.6, 1.0); within ("delay sound at 40 Hz, dB (+1/-3)", gain (id, wet, 40.0, 0.1) - middle, -3.6, 1.0); within ("E.Level full up: as loud as the direct sound, dB", middle, -0.5, 0.5);
    within ("direct sound at 10 Hz, dB (+1/-3)", gain (id, { { "elevel", 0 } }, 10.0) , -3.0, 1.0); within ("direct sound at 15 kHz, dB", gain (id, { { "elevel", 0 } }, 15000.0), -3.0, 1.0);
    // Twelve bits: half a volt after the lift leaves an error that does not shrink with the tone.
    { Box b (id, wet); const auto y = b.run (sine (997.0, 0.02, 1.0)); Box c (id, wet); const auto z = c.run (sine (997.0, 0.2, 1.0)); const auto rest = [] (const Samples& v) { const Cx a = line (v, 997.0, 24000, 19200); double e = 0.0; for (size_t i = 24000; i < 43200; ++i) { const double r = v[i] - (a * std::polar (1.0, 2.0 * kPi * 997.0 * (double) (i - 24000) / kFs)).real(); e += r * r; } return std::sqrt (e / 19200.0); }; within ("error of the converter, a loud tone against one 20 dB softer, dB", db (rest (z) / rest (y)), -3.0, 12.0); within ("error under the loud tone, dB", db (rest (z) * std::sqrt (2.0) / 0.2), -85.0, -45.0); }
    { Box b (id, { { "mode", 2 }, { "dtime", 0 }, { "fback", 8 }, { "elevel", 10 }, { "output", 1 } }); const auto y = b.run (pulse (2.5, 4800, 0.2f)); double one = 0.0, two = 0.0; for (size_t i = 0; i < 960; ++i) { one = std::max (one, (double) std::abs (y[4800 + 9500 + i])); two = std::max (two, (double) std::abs (y[4800 + 19100 + i])); } within ("a repeat against the one before with F.Back at 8, dB", db (two / one), -4.0, -1.0); }
    {   // Hold: the last things played go round, and the time turns the pitch
        Box b (id, { { "mode", 3 }, { "dtime", 10 }, { "pedal", 0 }, { "elevel", 10 }, { "output", 1 } }); auto x = sine (440.0, 0.1, 1.5); const auto silent = b.run (x); within ("Hold with the pedal up: no delay sound, dBFS", db (rms (silent, 24000, 24000)), -300.0, -90.0);
        b.put ("pedal", 1); b.run (Samples (4800, 0.0f)); const auto held = b.run (Samples (96000, 0.0f)); within ("pedal down: the note goes on, dB", db (rms (held, 48000, 48000) / (0.1 / std::sqrt (2.0))), -3.5, 0.5); within ("and at its pitch, dB", db (std::abs (line (held, 440.0, 57600, 19200)) / 0.1), -3.0, 0.5);
        b.put ("dtime", 10.0 / 3.0); b.run (Samples (72000, 0.0f)); const auto higher = b.run (Samples (48000, 0.0f)); within ("half the time: an octave up, dB", db (std::abs (line (higher, 880.0, 9600, 19200)) / 0.1), -4.0, 0.5);
    }
    within ("folding at the default, dB", folded (id, {}), -200.0, -60.0);
}
void octaves()
{
    std::puts ("\nOC-5");
    const char* id = "pitch.umber-octave"; struct Way { const char* name; Settings s; double ratio, from, to, most; };
    const Way ways[] {
        { "Poly, guitar, -1", { { "mode", 1 }, { "instrument", 0 }, { "direct", 0 }, { "down1", 10 }, { "down2", 10 } }, 0.5, 80.0, 700.0, -17.0 }, { "Poly, guitar, +1", { { "mode", 1 }, { "instrument", 0 }, { "direct", 0 }, { "down1", 0 }, { "up1", 10 } }, 2.0, 80.0, 700.0, -13.0 },
        { "Poly, bass, -1", { { "mode", 1 }, { "instrument", 1 }, { "direct", 0 }, { "down1", 10 }, { "down2", 10 } }, 0.5, 30.0, 250.0, -14.0 }, { "Vintage, guitar, -1", { { "mode", 0 }, { "instrument", 0 }, { "direct", 0 }, { "down1", 10 }, { "down2", 0 } }, 0.5, 80.0, 700.0, -25.0 },
        { "Vintage, bass, -1", { { "mode", 0 }, { "instrument", 1 }, { "direct", 0 }, { "down1", 10 }, { "down2", 0 } }, 0.5, 30.0, 250.0, -25.0 }, { "Vintage, bass, -2", { { "mode", 0 }, { "instrument", 1 }, { "direct", 0 }, { "down1", 0 }, { "down2", 10 } }, 0.25, 30.0, 250.0, -25.0 } };
    for (const auto& w : ways) for (double hz : { 30.87, 41.2, 82.41, 146.83, 246.94, 440.0, 659.3 }) if (hz > w.from && hz < w.to)
    { Box b (id, w.s); const auto x = stringNote (hz, 2.6); const auto y = b.run (x); char n[96]; std::snprintf (n, sizeof n, "%s at %.0f Hz: what lies beside the octave, dB", w.name, hz); within (n, elsewhere (y, hz * w.ratio), -90.0, w.most); std::snprintf (n, sizeof n, "%s at %.0f Hz: level, dB", w.name, hz); within (n, db (rms (y, 60000, 60000) / rms (x, 60000, 60000)), -8.0, 4.0); }
    {   // Range at the left: of three notes only the lowest is an octave lower
        Box b (id, { { "mode", 1 }, { "direct", 0 }, { "down1", 10 }, { "down2", 0 } }); auto x = stringNote (82.41, 2.6); const auto two = stringNote (123.5, 2.6), three = stringNote (164.8, 2.6); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * (x[i] + two[i] + three[i]); const auto y = b.run (x); const double own = std::abs (line (y, 41.205, 57600, 65536 / 2));
        within ("Range at the left: half of the second note under half of the first, dB", db (std::abs (line (y, 61.75, 57600, 65536 / 2)) / own), -90.0, -8.0); within ("and half of the third, dB", db (std::abs (line (y, 164.8 * 0.5 * 1.5, 57600, 65536 / 2)) / own), -90.0, -14.0);
    }
    { Box b (id, { { "output", 1 }, { "direct", 10 }, { "level", 0 } }); const auto x = stringNote (110.0, 1.0); const auto [l, r] = b.both (x, x); double e = 0.0; for (size_t i = 24000; i < 48000; ++i) e = std::max (e, (double) std::abs (r[i] - x[i])); within ("Direct Out carries the string as it is, dB", db (e), -300.0, -90.0); (void) l; }
}
void anyInput()
{
    std::puts ("\nWhatever comes in");
    for (const char* id : { "modulation.clearwater-chorus", "modulation.lilac-flanger", "modulation.juniper-phaser", "delay.chalk-line", "pitch.umber-octave" }) for (int way = 0; way < 2; ++way)
    {
        Box b (id, {}); if (way == 1) for (const auto& p : b.def->info.params) if (p.id != "level") b.put (p.id, p.max); b.fx->reset(); dsp::Noise n (5); Samples x (96000), r; for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (i < 24000 ? 4.0 * n.next() : i < 48000 ? 1.5 : 0.0); double most = 0.0; const auto y = b.run (x); for (float v : y) most = std::max (most, std::isfinite (v) ? (double) std::abs (v) : 1.0e9);
        within (std::string (id) + ": loudest, dBFS", db (most), way == 1 ? -400.0 : -60.0, 24.0); const auto z = b.run (Samples (480000, 0.0f)); if (! (way == 1 && std::string (id) == "delay.chalk-line")) within (std::string (id) + ": quiet afterwards, dBFS", db (rms (z, 384000, 96000)), -300.0, -70.0);
    }
}

// The same pedal at other rates of the host: level of a chord in the mean over two seconds, and nothing that is not a number.
void otherRates()
{
    std::puts ("\nOther rates");
    for (const char* id : { "modulation.clearwater-chorus", "modulation.lilac-flanger", "modulation.juniper-phaser", "delay.chalk-line", "pitch.umber-octave" })
    {
        double level[4] {}; const double rates[] { 48000.0, 44100.0, 96000.0, 192000.0 };
        for (int k = 0; k < 4; ++k)
        {
            Box b (id, {}); b.fx->prepare (rates[k], 64); Samples x ((size_t) (3.0 * rates[k])); for (size_t i = 0; i < x.size(); ++i) { double z = 0.0; for (double f : { 98.0, 196.0, 246.9, 587.3, 1174.7 }) z += std::sin (2.0 * kPi * f * (double) i / rates[k]); x[i] = (float) (0.04 * z); }
            const auto y = b.run (x); level[k] = db (rms (y, (size_t) rates[k], (size_t) (2.0 * rates[k])));
            if (k > 0) within (std::string (id) + " at " + std::to_string ((int) rates[k]) + " Hz against 48000, dB", level[k] - level[0], -1.0, 1.0);
        }
    }
}
} // namespace

int main()
{
    superChorus(); flanger(); phaser(); digital(); octaves(); anyInput(); otherRates();
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
