// Rotovibe, Micro Vibe and the MXR Stereo Chorus of 1979: what the drawings and the manuals say, measured. The figures that
// are printed there stand in the names.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"

#include <algorithm>
#include <chrono>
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
constexpr double kFs = 48000.0, kTwoPi = 6.283185307179586;
using Samples = std::vector<float>;
using Values = std::vector<std::pair<const char*, double>>;
constexpr const char* kSwirl = "modulation.treadle-swirl";
constexpr const char* kFirefly = "modulation.firefly-vibe";
constexpr const char* kGold = "modulation.goldenrod-chorus";

int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-92s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }

struct Stereo { Samples l, r; };
struct Box
{
    explicit Box (const char* id, const Values& to = {})
    {
        static const Registry all = [] { Registry r; registerAll (r); return r; }();
        def = all.find (id); fx = def->create(); fx->prepare (kFs, 64); set (to);
    }
    void set (const Values& to) { for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v)
    {
        for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; }
        std::printf ("FAIL no control %s\n", id.c_str()); ++failed;
    }
    Stereo run (const Samples& l, const Samples& r)
    {
        Stereo y { l, r };
        for (size_t i = 0; i < l.size(); i += 64) { Block b; b.left = &y.l[i]; b.right = &y.r[i]; b.numSamples = (int) std::min<size_t> (64, l.size() - i); b.transport.bpm = 120.0; fx->process (b); }
        return y;
    }
    Stereo run (const Samples& x) { return run (x, x); }
    const EffectDef* def; std::unique_ptr<Effect> fx;
};
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::min (1.0, (double) i / 480.0) * std::sin (kTwoPi * hz * (double) i / kFs)); return x; }
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }
double line (const Samples& x, double hz, double from, double to)
{
    std::complex<double> s; double all = 0.0; const size_t a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs));
    for (size_t i = a; i < b; ++i) { const double w = 0.5 - 0.5 * std::cos (kTwoPi * (double) (i - a) / (double) (b - a)); s += w * (double) x[i] * std::polar (1.0, -kTwoPi * hz * (double) i / kFs); all += w; }
    return db (2.0 * std::abs (s) / all);
}
double rms (const Samples& x, double from) { double e = 1.0e-24; const size_t a = (size_t) (from * kFs); for (size_t i = a; i < x.size(); ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / (double) (x.size() - a)); }
double peak (const Samples& x, double from = 0.0) { double p = 0.0; for (size_t i = (size_t) (from * kFs); i < x.size(); ++i) p = std::isfinite (x[i]) ? std::max (p, (double) std::abs (x[i])) : 1.0e9; return p; }
// Level of a tone every ten milliseconds.
std::vector<double> course (Box& b, double hz, double seconds) { const auto x = sine (hz, 0.05, seconds); const auto y = b.run (x).l; std::vector<double> c; const double window = std::max (0.02, 3.0 / hz); for (double t = 0.5; t + window < seconds; t += 0.01) c.push_back (line (y, hz, t, t + window) - db (0.05)); return c; }
double span (const std::vector<double>& c) { const auto [lo, hi] = std::minmax_element (c.begin(), c.end()); return *hi - *lo; }
// How far the phase of a tone is moved to and fro, in degrees.
double phaseSpan (Box& b, double hz, double seconds)
{
    const auto y = b.run (sine (hz, 0.05, seconds)).l; double lo = 1.0e9, hi = -1.0e9, last = 0.0, turned = 0.0;
    for (double t = 0.5; t + 0.02 < seconds; t += 0.004) { std::complex<double> s; for (size_t i = (size_t) (t * kFs); i < (size_t) ((t + 0.012) * kFs); ++i) s += (double) y[i] * std::polar (1.0, -kTwoPi * hz * (double) i / kFs); double p = std::arg (s) + turned; while (p - last > 0.5 * kTwoPi) { p -= kTwoPi; turned -= kTwoPi; } while (p - last < -0.5 * kTwoPi) { p += kTwoPi; turned += kTwoPi; } last = p; lo = std::min (lo, p); hi = std::max (hi, p); }
    return (hi - lo) * 360.0 / kTwoPi;
}
// Turns in a second: where the course repeats itself best.
double turns (const std::vector<double>& c, double slowest, double fastest)
{
    double best = 1.0e9, at = 0.0;
    for (double hz = slowest; hz <= fastest; hz *= 1.01)
    {
        const double lag = 100.0 / hz; double e = 0.0; int n = 0;
        for (size_t i = 0; (double) i + lag + 1.0 < (double) c.size(); ++i) { const double p = (double) i + lag; const size_t k = (size_t) p; const double v = c[k] + (p - (double) k) * (c[k + 1] - c[k]) - c[i]; e += v * v; ++n; }
        if (n > 50 && e / n < best) { best = e / n; at = hz; }
    }
    return at;
}
// Time from the direct click to the delayed one.
double echoMs (Box& b, double seconds) { Samples x ((size_t) (seconds * kFs), 0.0f); const size_t at = x.size() - 4800; for (int i = 0; i < 48; ++i) x[at + (size_t) i] = (float) (0.2 * std::sin (kTwoPi * i / 24.0) * std::sin (0.5 * kTwoPi * i / 48.0)); const auto y = b.run (x).l; double top = 0.0; size_t where = 0; for (size_t lag = 200; lag < 1200; ++lag) { double s = 0.0; for (size_t i = 0; i < 48; ++i) s += (double) y[at + lag + i] * x[at + i]; if (std::abs (s) > top) { top = std::abs (s); where = lag; } } return 1000.0 * (double) where / kFs; }

void rotovibe()
{
    { Box b (kSwirl, { { "speed", 0.0 } }); within ("Rotovibe, heel down: turns in a second (manual: 0.55)", turns (course (b, 500.0, 9.0), 0.4, 0.8), 0.53, 0.58); }
    { Box b (kSwirl, { { "speed", 10.0 }, { "intensity", 4.0 } }); within ("Rotovibe, toe down: turns in a second (manual: 9.5)", turns (course (b, 500.0, 4.0), 7.0, 12.0), 9.2, 10.0); }
    { Box b (kSwirl, { { "mode", 0.0 } }); within ("Rotovibe, Chorus: a tone of 500 Hz goes through a notch, dB", span (course (b, 500.0, 4.0)), 12.0, 80.0); }
    { Box b (kSwirl, { { "mode", 1.0 } }); within ("Rotovibe, Vibrato: the same tone keeps its level, dB", span (course (b, 500.0, 4.0)), 0.0, 1.0); }
    { Box b (kSwirl, { { "mode", 1.0 }, { "level", 0.0 } }); const auto x = sine (23.4, 0.05, 4.0); within ("Rotovibe, high-pass of second order: 23.4 Hz against 1 kHz, dB", line (b.run (x).l, 23.4, 2.0, 4.0) - db (0.05) - 20.0 * std::log10 (1.0 + 27.0 / 47.0), -4.0, -2.4); }
    { Box b (kSwirl, { { "mode", 1.0 } }); const auto x = sine (41.2, 0.05, 4.0); Box c (kSwirl, { { "mode", 1.0 } }); within ("Rotovibe, the low E of a bass against 1 kHz, dB", rms (b.run (x).l, 2.0) - rms (c.run (sine (1000.0, 0.05, 4.0)).l, 2.0), -1.0, 0.5); }
    { Box b (kSwirl, { { "mode", 1.0 }, { "intensity", 0.0 } }), c (kSwirl, { { "mode", 1.0 }, { "intensity", 10.0 } }); const double small = phaseSpan (b, 700.0, 4.0), large = phaseSpan (c, 700.0, 4.0); within ("Rotovibe, Intensity at zero: 20k below the pot still move the phase of 700 Hz by, degrees", small, 20.0, 160.0); within ("Rotovibe, Intensity at its end moves it by, degrees", large, 200.0, 600.0); }
}
void microVibe()
{
    { Box b (kFirefly, { { "speed", 0.0 } }); within ("Micro Vibe, Speed at zero: turns in a second (from its parts: 0.68)", turns (course (b, 300.0, 9.0), 0.5, 0.95), 0.64, 0.71); }
    { Box b (kFirefly, { { "speed", 10.0 } }); within ("Micro Vibe, Speed at its end: turns in a second (from its parts: 4.9)", turns (course (b, 300.0, 4.0), 3.6, 7.0), 4.7, 5.2); }
    { Box b (kFirefly, { { "intensity", 0.0 } }), c (kFirefly, { { "intensity", 10.0 } }); within ("Micro Vibe, Intensity from end to end widens the course of 1 kHz by, dB", span (course (c, 1000.0, 4.0)) - span (course (b, 1000.0, 4.0)), 3.0, 60.0); }
    { Box b (kFirefly, { { "trimmer", 0.0 } }), c (kFirefly, { { "trimmer", 100.0 } }); const auto x = sine (2500.0, 0.05, 4.0); within ("Micro Vibe, a darker lamp moves the notches: mean level at 2.5 kHz changes by, dB", std::abs (line (b.run (x).l, 2500.0, 1.0, 4.0) - line (c.run (x).l, 2500.0, 1.0, 4.0)), 0.5, 40.0); }
    // The filament is in its place from the first sample on: the first turn is like the third.
    { Box b (kFirefly, { { "speed", 9.0 } }); const auto c = course (b, 400.0, 6.0); Box d (kFirefly, { { "speed", 9.0 } }); const auto first = d.run (sine (400.0, 0.05, 0.5)).l; double e = 0.0; const double hz = turns (c, 1.2, 2.2); const double lag = std::ceil (0.5 * hz) / hz; for (int k = 0; k < 20; ++k) e = std::max (e, std::abs (line (first, 400.0, 0.05 + 0.02 * k, 0.07 + 0.02 * k) - db (0.05) - c[(size_t) std::clamp ((int) std::lround ((0.05 + 0.02 * k + 2.0 * lag - 0.5) * 100.0), 0, (int) c.size() - 1)])); within ("Micro Vibe, the first turn after a start against a later one, dB", e, 0.0, 6.0); }
}
void stereoChorus()
{
    { Box b (kGold, { { "width", 0.0 }, { "manual", 0.0 } }); within ("M-134, Width at zero, Manual at zero: delay in ms (16)", echoMs (b, 1.0), 15.4, 16.8); }
    { Box b (kGold, { { "width", 0.0 }, { "manual", 10.0 } }); within ("M-134, Width at zero, Manual at its end: delay in ms (half of that)", echoMs (b, 1.0), 7.2, 8.6); }
    { Box b (kGold, { { "width", 10.0 }, { "manual", 0.0 } }), c (kGold, { { "width", 10.0 }, { "manual", 10.0 } }); within ("M-134, Width at its end: Manual moves the delay by, ms", std::abs (echoMs (b, 1.0) - echoMs (c, 1.0)), 0.0, 0.05); }
    {
        Box b (kGold, { { "output", 1.0 }, { "level", 0.0 } }); const auto x = sine (330.0, 0.05, 3.0); const auto y = b.run (x); Samples both (x.size()), apart (x.size()); for (size_t i = 0; i < x.size(); ++i) { both[i] = y.l[i] + y.r[i]; apart[i] = y.l[i] - y.r[i]; }
        within ("M-134, Stereo: both outputs added are the guitar alone, dB", line (both, 330.0, 1.0, 3.0) - db (0.1), -0.3, 0.3);
        Samples late (apart.begin() + 48000, apart.end()); within ("M-134, Stereo: their difference is the delayed sound, dB", db (peak (late)) - db (0.1), -2.0, 1.5);
    }
    { Box b (kGold, { { "contact", 1.0 }, { "output", 1.0 } }), c (kGold, { { "output", 1.0 } }); const auto wet = [] (Box& box) { const auto y = box.run (sine (330.0, 0.05, 2.0)); Samples d (y.l.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = y.l[i] - y.r[i]; return db (peak (d, 1.0)); }; within ("M-134, the switches inside closed: the delayed sound changes by, dB (from the parts: -3.7)", wet (b) - wet (c), -4.5, -2.8); }
    { double slow = 0.0, fast = 0.0; { Box b (kGold, { { "speed", 10.0 }, { "width", 6.0 } }); fast = turns (course (b, 440.0, 4.0), 5.0, 12.0); } { Box b (kGold, { { "speed", 4.0 }, { "width", 6.0 } }); slow = turns (course (b, 440.0, 14.0), 0.15, 1.2); } within ("M-134, Speed at its end: turns in a second (from the parts: 8.5)", fast, 8.1, 8.9); within ("M-134, Speed at 4: turns in a second", slow, 0.15, 1.0); }
}
void everyOne()
{
    for (const char* id : { kSwirl, kFirefly, kGold })
    {
        const std::string name (id + 11);
        for (double loud : { 1.0, 30.0 }) { Box b (id); Samples x (96000); uint32_t s = 7; for (auto& v : x) { s = s * 1664525u + 1013904223u; v = (float) (loud * ((double) s / 2147483648.0 - 1.0)); } within (name + ", noise far above full scale stays below, of full scale", peak (b.run (x).l), 0.0, 3.2); }
        { Box b (id); within (name + ", silence, dBFS", db (peak (b.run (Samples (96000, 0.0f)).l)), -400.0, -78.0); }
        {
            // What is neither the tone nor one of its harmonics, sidebands of the sweep left out: the sweep stands still in a vibrato of width 0.
            Box b (id, name == "goldenrod-chorus" ? Values { { "width", 0.0 } } : Values { { "intensity", 0.0 }, { "speed", 0.0 } }); const auto y = b.run (sine (1000.0, 0.1, 4.0)).l; double worst = -200.0; const double top = line (y, 1000.0, 1.0, 4.0);
            for (double hz = 1500.0; hz < 20000.0; hz += 500.0) if (std::fmod (hz, 1000.0) > 1.0) worst = std::max (worst, line (y, hz, 1.0, 4.0) - top); for (double hz : { 130.0, 390.0, 870.0 }) worst = std::max (worst, line (y, hz, 1.0, 4.0) - top);
            within (name + ", what is folded back from 1 kHz, dB", worst, -400.0, -60.0);
        }
        {
            const auto& params = Box (id).def->info.params; const auto x = [] { Samples n (72000); for (size_t i = 0; i < n.size(); ++i) { const double t = (double) i / kFs; for (double f : { 110.0, 164.8, 277.2, 1320.0 }) n[i] += (float) (0.03 * std::sin (kTwoPi * f * t)); } return n; }();
            for (size_t p = 0; p < params.size(); ++p)
            {
                double most = -200.0; std::vector<Samples> heard; const int steps = params[p].choices.empty() ? 2 : (int) params[p].choices.size();
                for (int k = 0; k < std::min (steps, 9); ++k) { Box b (id); const double v = params[p].choices.empty() ? (k == 0 ? params[p].min : params[p].max) : k; b.put (params[p].id, v); b.fx->reset(); auto y = b.run (x); y.l.insert (y.l.end(), y.r.begin(), y.r.end()); heard.push_back (std::move (y.l)); }
                for (size_t k = 1; k < heard.size(); ++k) { double e = 1.0e-20; for (size_t i = 0; i < heard[k].size(); ++i) { const double d = heard[k][i] - heard[0][i]; e += d * d; } most = std::max (most, 10.0 * std::log10 (e / (double) heard[k].size())); }
                within (name + ", " + params[p].name + " from end to end changes the sound by, dBFS", most, -60.0, 20.0);
            }
        }
    }
}
} // namespace

int main()
{
    rotovibe(); microVibe(); stereoChorus(); everyOne();
    std::printf ("%d checks, %d failed\n", total, failed);
    return failed != 0;
}
