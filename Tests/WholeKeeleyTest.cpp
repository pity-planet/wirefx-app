// The Dark Side whole: its fuzz against the trace by hand, the twelve programs of the card, both blends, both orders, and that nothing runs away.
#include "../Source/dsp/effects/fuzz/register.h"
#include "../Source/dsp/core/CircuitEffect.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = dsp::kPi; using Samples = std::vector<float>; using Cx = std::complex<double>;
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-72s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
void yes (const std::string& name, bool ok) { ++total; failed += ok ? 0 : 1; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str()); }
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-15)); }

struct Box
{
    explicit Box (double fs = kFs) { static const Registry all = [] { Registry r; registerFuzz (r); return r; }(); def = all.find ("fuzz.penumbra"); fx = def->create(); fx->prepare (fs, 128); }
    void set (const std::vector<std::pair<const char*, double>>& to) { for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("FAIL no %s\n", id.c_str()); ++failed; }
    std::pair<Samples, Samples> both (Samples l, Samples r) { for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx->process (b); } return { l, r }; }
    Samples run (const Samples& x) { return both (x, x).first; }
    const EffectDef* def; std::unique_ptr<Effect> fx;
};
Cx line (const Samples& x, double hz, size_t n) { Cx s; double w = 0.0; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n); s += h * (double) x[x.size() - n + i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / kFs); w += h; } return 2.0 * s / w; }
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
double gain (Box& b, double hz) { const auto x = sine (hz, 2.0e-6, 0.7); return db (std::abs (line (b.run (x), hz, 9600)) / std::abs (line (x, hz, 9600))); }

// The trace on paper, stage by stage: amplifiers without limits, the LEDs as the resistance they have at rest.
double paper (double hz, double fuzz, double filter, double volume, double under)
{
    const Cx s (0.0, 2.0 * kPi * hz); const auto cap = [&] (double c) { return 1.0 / (s * c); }; const auto beside = [] (Cx a, Cx b) { return a * b / (a + b); };
    const Cx in = 235.0e3 / (235.0e3 + cap (10.0e-9)) * (1.0 + 220.0e3 / (22.0e3 + cap (470.0e-9)));
    const Cx k = 1.0 + 15.0e3 / (5.6e3 + cap (10.0e-6)); constexpr double r1 = 10.0e3, r2 = 47.0e3, c = 4.7e-9; const Cx low = k / (1.0 + s * (c * (r1 + r2) + r1 * c * (1.0 - k)) + s * s * r1 * r2 * c * c);
    const Cx clip = -beside (100.0e3, beside (cap (330.0e-12), 1.9 * 0.02585 / 2.8e-19 / 2.0)) / (221.0 + 100.0e3 * (1.0 - fuzz) + cap (1.0e-6));
    // Two sources of one volt behind their filters, a track of 10k across them, the wiper into 1 uF and the level pot.
    const Cx za = beside (5.6e3 + cap (1.0e-6), cap (100.0e-9)), va = cap (100.0e-9) / (cap (100.0e-9) + 5.6e3 + cap (1.0e-6)), zb = beside (cap (100.0e-9), under), vb = under / (under + cap (100.0e-9));
    const Cx a = za + 1.0 + 10.0e3 * filter, b = zb + 1.0 + 10.0e3 * (1.0 - filter); const double lower = 1.0 / (1.0 / (1.0 + 50.0e3 * volume) + 1.0e-6), upper = 1.0 + 50.0e3 * (1.0 - volume); const Cx load = cap (1.0e-6) + upper + lower;
    const Cx open = (va / a + vb / b) / (1.0 / a + 1.0 / b), wiper = open * load / (load + beside (a, b));
    return db (std::abs (in * low * clip * wiper * lower / load));
}
double beside (double a, double b) { return a * b / (a + b); }
// How far two sounds are apart: the mean difference of the level in third octaves of a note with many partials, dB.
double apart (const Samples& a, const Samples& b) { double e = 0.0; int n = 0; for (int h = 1; h < 24; ++h) { e += std::abs (db (std::abs (line (a, 110.0 * h, 24000))) - db (std::abs (line (b, 110.0 * h, 24000)))); ++n; } return e / n; }
} // namespace

int main()
{
    Box b;
    std::puts ("\nThe fuzz against the trace");
    {
        double worst = 0.0; const double audio = circuit::taperFraction (circuit::Taper::audio, 0.45), unders[] { beside (27.0e3, 3.9e3), 27.0e3, beside (27.0e3, 1.5e3) };
        for (int middle = 0; middle < 3; ++middle) for (double fuzz : { 0.0, 0.5, 0.9 }) for (double filter : { 0.0, 0.4, 1.0 }) for (double hz : { 60.0, 200.0, 700.0, 1500.0, 3000.0, 6000.0 })
        { b.set ({ { "mod", 0.0 }, { "mid", middle }, { "fuzz", 10.0 * fuzz }, { "filter", 10.0 * filter } }); const double got = gain (b, hz), want = paper (hz, fuzz, filter, audio, unders[middle]); if (std::abs (got - want) > 0.5) std::printf ("      middle %d fuzz %.1f filter %.1f %5.0f Hz: %.2f and not %.2f\n", middle, fuzz, filter, hz, got, want); worst = std::max (worst, std::abs (got - want)); }
        within ("162 places of three knobs and frequencies, furthest from the paper, dB", worst, 0.0, 0.5);
        const auto dip = [&] (int m) { b.set ({ { "mod", 0.0 }, { "mid", m }, { "filter", 5.0 } }); return gain (b, 600.0) - gain (b, 120.0); }; const double flat = dip (0), full = dip (1), scoop = dip (2); within ("Flat is flat, dB at 600 Hz against 120 Hz", flat, -1.0, 1.5); within ("  Scoop has a hole there, dB", scoop - flat, -8.0, -1.5); b.set ({ { "mod", 0.0 }, { "mid", 0.0 } }); const double less = gain (b, 100.0); b.set ({ { "mod", 0.0 }, { "mid", 1.0 } }); within ("  Full brings the bass back, dB at 100 Hz", gain (b, 100.0) - less, 2.0, 8.0); (void) full;
    }
    std::puts ("\nThe echo: twelve programs of the card, heads at even steps");
    {
        const int card[] { 1, 2, 4, 8, 3, 6, 12, 5, 10, 7, 14, 15 }; bool all = true;
        for (int p = 0; p < 12; ++p)
        {
            b.set ({ { "fuzz-on", 0.0 }, { "mode", 1.0 }, { "blend", (p + 0.5) / 1.2 }, { "rate", 0.0 }, { "level", 5.0 }, { "depth", 5.0 } });
            Samples x (48000, 0.0f); for (int i = 0; i < 96; ++i) x[(size_t) i] = (float) (0.2 * std::sin (2.0 * kPi * 1000.0 * i / kFs)); const auto y = b.run (x);
            const double step = 0.030 * std::pow (0.250 / 0.030, 0.5); int heard = 0;
            for (int h = 0; h < 4; ++h) { const size_t at = (size_t) (step * (h + 1) * kFs); double most = 0.0; for (size_t i = at - 48; i < at + 200; ++i) most = std::max (most, (double) std::abs (y[i])); if (most > 0.02) heard |= 1 << h; }
            all = all && heard == card[p]; if (heard != card[p]) std::printf ("      program %d: heads %d and not %d\n", p + 1, heard, card[p]);
        }
        yes ("each program plays the heads the card gives it", all);
        const auto ring = [&] (double rate, double blend) { b.set ({ { "fuzz-on", 0.0 }, { "blend", blend }, { "rate", rate }, { "level", 5.0 }, { "depth", 2.0 } }); Samples x (96000 * 3, 0.0f); for (int i = 0; i < 4800; ++i) x[(size_t) i] = (float) (0.3 * std::sin (2.0 * kPi * 440.0 * i / kFs)); const auto y = b.run (x); double e = 0.0, most = 0.0; for (size_t i = y.size() - 48000; i < y.size(); ++i) e += y[i] * y[i]; for (float v : y) most = std::max (most, (double) std::abs (v)); return std::pair { 10.0 * std::log10 (e / 48000.0 + 1.0e-20), most }; };
        within ("no feedback: silence after the last head, dB", ring (0.0, 3.0).first, -200.0, -120.0); within ("half: it dies away in six seconds, dB", ring (5.0, 3.0).first, -200.0, -60.0);
        const auto wild = ring (10.0, 9.9); within ("all the way: it goes on by itself, dB", wild.first, -40.0, 6.0); within ("  and stays in the box, peak", wild.second, 0.1, 3.0);
        b.set ({ { "fuzz-on", 0.0 }, { "rate", 6.0 } }); double most = 0.0; const auto x = sine (330.0, 0.4, 0.25); for (int i = 0; i < 24; ++i) { b.put ("depth", i % 2 == 0 ? 9.0 : 1.0); b.put ("blend", (i * 7) % 10); for (float v : b.run (x)) most = std::max (most, (double) std::abs (v)); } within ("both hands on the knobs: peak", most, 0.1, 3.0);
    }
    std::puts ("\nThe modulation: both ends of each blend, and what they share");
    {
        Samples x (96000, 0.0f); for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; for (int h = 1; h < 24; ++h) v += std::sin (2.0 * kPi * 110.0 * h * (double) i / kFs + h * h) / 12.0; x[i] = (float) (0.2 * v); }
        for (const auto& [mode, one, two] : { std::tuple { 0.0, "Flanger", "Rotary" }, std::tuple { 2.0, "Phaser", "U-Vibe" } })
        {
            const auto at = [&, mode = mode] (double blend, double depth, double rate) { b.set ({ { "fuzz-on", 0.0 }, { "mode", mode }, { "blend", blend }, { "depth", depth }, { "rate", rate }, { "level", 5.0 } }); return b.run (x); };
            const auto left = at (0.0, 6.0, 4.0), middle = at (5.0, 6.0, 4.0), right = at (10.0, 6.0, 4.0); within (std::string (one) + " against " + two + ", dB in the mean of the partials", apart (left, right), 2.0, 30.0); within ("  halfway against the left, dB", apart (left, middle), 1.0, 30.0);
            const auto power = [] (const Samples& y) { double e = 0.0; for (float v : y) e += v * v; return 10.0 * std::log10 (e / (double) y.size()); };
            within (std::string ("  ") + one + ": loudness beside the dry one, dB", power (left) - power (x), -3.0, 3.0); within (std::string ("  ") + two + ": the same, dB", power (right) - power (x), -3.0, 3.0);
            // How much the level of one partial moves within two seconds.
            const auto moves = [] (const Samples& y) { double lo = 1.0e9, hi = -1.0e9; for (size_t from = 9600; from + 4800 <= y.size(); from += 2400) { const Samples part (y.begin() + (std::ptrdiff_t) from, y.begin() + (std::ptrdiff_t) from + 4800); const double v = db (std::abs (line (part, 880.0, 4800))); lo = std::min (lo, v); hi = std::max (hi, v); } return hi - lo; };
            within (std::string ("  ") + one + ": Depth from nothing to all, dB of movement more", moves (at (0.0, 10.0, 6.0)) - moves (at (0.0, 0.0, 6.0)), 2.0, 60.0); within (std::string ("  ") + two + ": the same, dB", moves (at (10.0, 10.0, 6.0)) - moves (at (10.0, 0.0, 6.0)), 2.0, 60.0);
        }
    }
    std::puts ("\nThe whole box");
    {
        b.set ({ { "mod", 0.0 }, { "fuzz-on", 0.0 } }); const auto x = sine (220.0, 0.2, 0.5); const auto y = b.run (x); double off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = std::max (off, (double) std::abs (x[i] - y[i])); within ("both foot switches up: what goes in comes out", off, 0.0, 1.0e-6);
        const auto after = [&] (double order) { b.set ({ { "mode", 1.0 }, { "blend", 3.0 }, { "rate", 0.0 }, { "level", 6.0 }, { "depth", 5.0 }, { "order", order } }); Samples z (48000, 0.0f); for (int i = 0; i < 2400; ++i) z[(size_t) i] = (float) (0.3 * std::sin (2.0 * kPi * 440.0 * i / kFs)); const auto o = b.run (z); double e = 0.0, n = 0.0; for (size_t i = 13000; i < 24000; ++i) e += o[i] * o[i]; for (size_t i = 600; i < 2400; ++i) n += o[i] * o[i]; return 10.0 * std::log10 (e / n + 1.0e-20); };
        const double first = after (0.0), second = after (1.0); within ("the order is heard: repeats against the note, dB from one order to the other", std::abs (second - first), 1.0, 40.0);
        b.set ({}); Samples l = sine (110.0, 0.2, 0.6), r = sine (165.0, 0.1, 0.6); const auto two = b.both (l, r); b.set ({}); const auto a = b.run (l); b.set ({}); const auto c = b.run (r); double e = 0.0; for (size_t i = 0; i < l.size(); ++i) e = std::max ({ e, (double) std::abs (two.first[i] - a[i]), (double) std::abs (two.second[i] - c[i]) }); within ("left and right do not hear each other", e, 0.0, 1.0e-6);
        for (double fs : { 44100.0, 96000.0 })
        {
            Box w (fs); dsp::Noise random (0x5EEDu); double most = 0.0; bool finite = true; w.set ({}); for (int part = 0; part < 60; ++part)
            {
                for (size_t p = 0; p < w.def->info.params.size(); ++p) { const auto& q = w.def->info.params[p]; w.fx->setParameter ((int) p, (float) (q.min + (q.max - q.min) * (0.5 + 0.5 * random.next()))); }
                Samples z (3000); for (size_t i = 0; i < z.size(); ++i) z[i] = (float) (2.0 * random.next()); if (part % 9 == 0) { z[7] = std::nanf (""); z[11] = INFINITY; z[13] = -1.0e20f; }
                for (float v : w.run (z)) { finite = finite && std::isfinite (v); most = std::max (most, (double) std::abs (v)); }
            }
            yes ("everything at once, twice full scale and worse: finite", finite); within ("  peak", most, 0.0, 12.0);
        }
        b.set ({}); b.run (sine (110.0, 0.5, 0.5)); b.fx->reset(); double left = 0.0; for (float v : b.run (Samples (9600, 0.0f))) left = std::max (left, (double) std::abs (v)); within ("nothing is left after a reset", left, 0.0, 1.0e-6);
    }
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
