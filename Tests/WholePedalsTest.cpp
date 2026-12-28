// The pedals that stood here in pieces and are whole now (drive/registerWhole.cpp, filter/Switchyard.cpp, filter/TreadleTrio.cpp).
//
//   WholePedalsTest                  the checks
//   WholePedalsTest --near [file]    the nearest neighbour of each in the whole list; file keeps the portraits of all others
//   WholePedalsTest --cpu            time of this thread per second of sound
//   WholePedalsTest --edge           where a guitar begins to break up on the gain dial, and what a level a default has
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/effects/drive/Net.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace mr;
namespace
{
constexpr double kFs = 48000.0, kPi = 3.14159265358979; using Samples = std::vector<float>; using Cx = std::complex<double>;
const std::vector<std::string> kWhole { "drive.plumbline", "drive.cathedral", "drive.escarpment", "drive.reliquary", "filter.switchyard", "filter.treadle-trio" };
int checks = 0, failed = 0;
void within (const std::string& what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++checks; if (! ok) ++failed; std::printf ("%s  %-74s %-10.4g %.4g .. %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), got, lo, hi); }
double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-9)); }

struct Subject
{
    const EffectDef* def; std::unique_ptr<Effect> fx;
    explicit Subject (const EffectDef& d) : def (&d), fx (d.create()) { fx->prepare (kFs, 128); defaults(); fx->reset(); }
    int index (const std::string& id) const { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) return (int) i; std::printf ("FAIL  %s has no %s\n", def->info.id.c_str(), id.c_str()); ++failed; return 0; }
    void defaults() { for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); }
    Subject& set (const std::string& id, double v) { fx->setParameter (index (id), (float) v); return *this; }
    void run (Samples& l, Samples& r) { for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i); b.transport.bpm = 120.0; fx->process (b); } }
    Samples run (const Samples& x, bool fresh = true) { if (fresh) fx->reset(); Samples l = x, r = x; run (l, r); return l; }
};
Samples sine (double hz, double peak, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
Samples phrase (double peak, double low = 82.4)
{
    Samples x (32768); const double steps[] { 1.0, 1.4983, 2.0, 2.5198, 2.9966, 4.0 };
    for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; const double t = (double) i / kFs, u = std::fmod (t, 0.34); for (double f : steps) v += std::exp (-3.0 * u) * (std::sin (2.0 * kPi * f * low * t) + 0.4 * std::sin (4.0 * kPi * f * low * t)) / 6.0; x[i] = (float) (1.6 * peak * v); }
    return x;
}
double line (const Samples& x, double hz, size_t n) { const size_t from = x.size() - n; Cx s = 0.0; double w = 0.0; for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n), p = 2.0 * kPi * hz * (double) (from + i) / kFs; s += h * x[from + i] * Cx (std::cos (p), -std::sin (p)); w += h; } return std::abs (2.0 * s / w); }
double rms (const Samples& x, size_t from = 0) { double s = 0.0; for (size_t i = from; i < x.size(); ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) (x.size() - from)); }
double gainAt (Subject& s, double hz, double peak = 1.0e-3) { const auto y = s.run (sine (hz, peak, 0.9)); return db (line (y, hz, 24000) / peak); }
double dirt (Subject& s, double hz, double peak) { const auto y = s.run (sine (hz, peak, 0.6)); double sum = 0.0; for (int n = 2; n < 12; ++n) sum += std::pow (line (y, n * hz, 14400), 2.0); return 100.0 * std::sqrt (sum) / std::max (1.0e-9, line (y, hz, 14400)); }
void transform (std::vector<Cx>& a) { const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); } for (size_t m = 2; m <= n; m <<= 1) { const Cx w = std::polar (1.0, -2.0 * kPi / (double) m); for (size_t i = 0; i < n; i += m) { Cx u = 1.0; for (size_t k = 0; k < m / 2; ++k) { const Cx p = a[i + k], q = a[i + k + m / 2] * u; a[i + k] = p + q; a[i + k + m / 2] = p - q; u *= w; } } } }
std::vector<double> thirds (const Samples& y, double from = 40.0)
{
    std::vector<Cx> a (32768); for (size_t i = 0; i < a.size(); ++i) a[i] = i < y.size() ? y[i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) a.size())) : 0.0; transform (a); std::vector<double> band;
    for (double f = from; f < 11000.0; f *= std::pow (2.0, 1.0 / 3.0)) { double e = 0.0; for (size_t b = (size_t) (f / 1.1225 * 32768.0 / kFs); (double) b * kFs / 32768.0 < f * 1.1225; ++b) e += std::norm (a[b]); band.push_back (std::max (-90.0, 10.0 * std::log10 (e / 6.7e7 + 1.0e-20))); }
    return band;
}
// Notes as strings give them, with partials up to 9 kHz, so that a filter shows what it takes.
const Samples& strings()
{
    static const Samples made = [] { Samples x (32768); const double notes[] { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }; for (int k = 0; k < 6; ++k) for (int h = 1; h * notes[k] < 9000.0; ++h) { const double w = 2.0 * kPi * notes[k] * h / kFs, a = std::sin (0.9 * h) / h / 3.0, fall = 2.0 + 0.12 * h; for (size_t i = 0; i < x.size(); ++i) x[i] += (float) (a * std::exp (-fall * std::fmod ((double) i / kFs, 0.34)) * std::sin (w * (double) i)); } return x; }();
    return made;
}
// What tells two effects apart: a phrase in third octaves, its loudness taken out, and the harmonics of one tone, at three strengths.
struct Portrait { std::vector<double> bands, harmonics; };
Portrait portrait (const EffectDef& d)
{
    Subject s (d); Portrait p;
    for (double level : { -36.0, -24.0, -12.0 })
    {
        const double peak = std::pow (10.0, level / 20.0); auto notes = strings(); for (float& v : notes) v *= (float) peak; auto t = thirds (s.run (notes)); double top = -200.0; for (double v : t) top = std::max (top, v); double mean = 0.0; for (double& v : t) { v = std::max (v, top - 60.0); mean += v / (double) t.size(); } for (double v : t) p.bands.push_back (v - mean);
        const auto y = s.run (sine (220.0, peak, 0.4)); const double one = std::max (1.0e-7, line (y, 220.0, 9600)); for (int n = 2; n < 10; ++n) p.harmonics.push_back (std::clamp (db (line (y, 220.0 * n, 9600) / one), -70.0, 20.0));
    }
    return p;
}
double apart (const Portrait& a, const Portrait& b) { double x = 0.0, y = 0.0; for (size_t i = 0; i < a.bands.size(); ++i) x += std::abs (a.bands[i] - b.bands[i]) / (double) a.bands.size(); for (size_t i = 0; i < a.harmonics.size(); ++i) y += std::abs (a.harmonics[i] - b.harmonics[i]) / (double) a.harmonics.size(); return 0.5 * (x + y); }
double spent()
{
   #ifdef _WIN32
    FILETIME a, b, c, d; GetThreadTimes (GetCurrentThread(), &a, &b, &c, &d); const auto n = [] (FILETIME f) { return (double) (((unsigned long long) f.dwHighDateTime << 32) | f.dwLowDateTime); }; return 1.0e-7 * (n (c) + n (d));
   #else
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
   #endif
}
double cost (Subject& s) { const auto x = phrase (0.25); double best = 1.0e9; for (int k = 0; k < 3; ++k) { const double t = spent(); for (int n = 0; n < 6; ++n) s.run (x, false); best = std::min (best, spent() - t); } return 100.0 * best / (6.0 * 32768.0 / kFs); }

// Folding of a 1 kHz tone: the loudest line that is no harmonic. 997 Hz, so that what comes back falls between the harmonics.
double folding (Subject& s, double peak)
{
    const double hz = 997.0; auto y = s.run (sine (hz, peak, 1.4)); std::vector<Cx> a (32768); const size_t from = y.size() - a.size();
    for (size_t i = 0; i < a.size(); ++i) { const double w = 2.0 * kPi * (double) i / (double) a.size(); a[i] = y[from + i] * (0.35875 - 0.48829 * std::cos (w) + 0.14128 * std::cos (2 * w) - 0.01168 * std::cos (3 * w)); }
    transform (a); double top = 0.0, rest = 0.0; for (size_t b = 20; b < a.size() / 2; ++b) { const double f = (double) b * kFs / 32768.0, n = std::round (f / hz); const double e = std::abs (a[b]); if (n >= 1.0 && std::abs (f - n * hz) < 9.0) top = std::max (top, e); else if (f > 60.0) rest = std::max (rest, e); }
    return db (rest / std::max (top, 1.0e-12));
}
void common (const EffectDef& d)
{
    const auto& id = d.info.id; std::printf ("\n%s   %s\n", id.c_str(), d.info.reference.c_str());
    {   // Anything may come in, and what comes out stays a sound.
        Subject s (d); double most = 0.0; bool fine = true; dsp::Noise n;
        for (int part = 0; part < 6; ++part)
        {
            Samples l (4800), r (4800); for (size_t i = 0; i < l.size(); ++i) { const double v = part == 0 ? n.next() : part == 1 ? ((i / 50) % 2 ? 4.0 : -4.0) : part == 2 ? (i == 100 ? 1.0e6 : 0.0) : part == 3 ? (i % 700 == 3 ? std::nan ("") : 0.1) : part == 4 ? 1.0e-30 * n.next() : 0.5; l[i] = (float) v; r[i] = (float) (part == 1 ? 0.0 : v); }
            s.run (l, r); for (size_t i = 0; i < l.size(); ++i) { fine = fine && std::isfinite (l[i]) && std::isfinite (r[i]); most = std::max ({ most, (double) std::abs (l[i]), (double) std::abs (r[i]) }); }
        }
        within ("finite whatever comes in", fine ? 1 : 0, 1, 1); within ("  and never more than", most, 0.0, 40.0);
        Samples q (96000, 0.0f); s.run (q, false); Samples l (48000, 0.0f), r = l; s.run (l, r); double left = 0.0; for (float v : l) left = std::max (left, (double) std::abs (v)); within ("silence after it, dBFS", db (left), -200.0, -80.0);
    }
    {   // Every control does something: from end to end, everything else as it comes, at a place where it can be heard.
        for (size_t i = 0; i < d.info.params.size(); ++i)
        {
            const auto& p = d.info.params[i]; double most = 0.0; const bool list = p.unit == Unit::choice || p.unit == Unit::onOff; const int steps = list ? (int) (p.max - p.min) : 1;
            for (double peak : { 0.02, 0.25 })
            {
                Subject s (d); for (size_t k = 0; k < d.info.params.size(); ++k) if (const auto& o = d.info.params[k]; k != i && o.unit == Unit::onOff && o.id != "single") s.fx->setParameter ((int) k, 1.0f);
                if (id == "filter.switchyard") s.set ("depth", 5.0); if (id == "drive.reliquary" && p.id.rfind ("clean", 0) == 0) s.set ("channel", 1.0);
                auto x = phrase (peak, 61.7); const auto quiet = x.size() / 2; for (size_t k = quiet; k < quiet + 6000; ++k) x[k] *= 0.003f;
                s.fx->setParameter ((int) i, p.min); auto before = s.run (x);
                for (int k = 1; k <= steps; ++k) { s.fx->setParameter ((int) i, list ? p.min + (float) k : p.max); const auto after = s.run (x); double a = 0.0, b = 0.0; for (size_t n = 0; n < x.size(); ++n) { a += std::pow ((double) after[n] - before[n], 2.0); b += std::pow ((double) before[n], 2.0) + std::pow ((double) after[n], 2.0); } most = std::max (most, std::sqrt (a / std::max (b, 1.0e-12))); if (list && std::sqrt (a / std::max (b, 1.0e-12)) < 0.003) most = std::min (most, 0.002); before = after; }
            }
            within ("  " + p.name + " from end to end changes the sound by, dB below it", db (most), -45.0, 6.0);
        }
    }
    { Subject s (d); const bool lfo = id == "filter.switchyard"; if (lfo) s.set ("depth", 0.0); double worst = -200.0; for (double peak : { 0.1, 0.35 }) worst = std::max (worst, folding (s, peak)); within ("folding of 1 kHz at the default, dB", worst, -200.0, -60.0); }
    { Subject s (d); const auto x = phrase (0.12); const auto y = s.run (x); s.set (d.info.params[0].id, d.info.params[0].max); s.run (x, false); s.defaults(); s.fx->reset(); const auto z = s.run (x, false); double most = 0.0; for (size_t i = 0; i < y.size(); ++i) most = std::max (most, (double) std::abs (y[i] - z[i])); within ("the same after reset, dBFS", db (most), -200.0, -80.0); }
    {   // A second effect takes over when a scene moves far: it has to stand at rest with its values from the first sample on.
        dsp::Noise n (77u); double most = 0.0; for (int k = 0; k < 12; ++k) { Subject s (d); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& p = d.info.params[i]; if (p.id == "resonance") continue; const double t = 0.5 + 0.5 * n.next(); const double v = p.min + t * (p.max - p.min); s.fx->setParameter ((int) i, (float) (p.unit == Unit::choice || p.unit == Unit::onOff ? std::round (v) : v)); } const auto y = s.run (Samples (9600, 0.0f)); for (float v : y) most = std::max (most, (double) std::abs (v)); }
        within ("at rest from the first sample, 12 settings, dBFS", db (most), -200.0, -80.0);
    }
    {   // Both sides on their own, and the same whatever the size of the blocks.
        Subject s (d), t (d); if (id == "filter.switchyard") { s.set ("depth", 0); t.set ("depth", 0); } s.fx->reset(); t.fx->reset(); auto l = phrase (0.1), r = phrase (0.13, 110.0); const auto left = t.run (l), right = t.run (r); auto a = l, b = r; s.fx->reset(); s.run (a, b); double off = 0.0; for (size_t i = 0; i < a.size(); ++i) off = std::max ({ off, (double) std::abs (a[i] - left[i]), (double) std::abs (b[i] - right[i]) });
        within ("left and right do not hear each other, dBFS", db (off), -200.0, -80.0);
    }
    { Subject s (d); within ("processor, % of a core", cost (s), 0.0, 9.0); }
}
// The same circuit solved in two ways: the engine of the whole pedal against the netlist of the part that stood here before.
void same (const Registry& r, const char* what, Subject& a, Subject& b, double tolerance, double shift = 0.0)
{
    double worst = 0.0; for (double hz : { 82.0, 200.0, 500.0, 1200.0, 3000.0, 7000.0 }) worst = std::max (worst, std::abs (gainAt (a, hz) - gainAt (b, hz) - shift)); (void) r;
    within (std::string (what) + ": six tones, soft, worst dB between the two", worst, 0.0, tolerance);
    const auto x = a.run (sine (200.0, 0.05, 0.5)), y = b.run (sine (200.0, 0.05, 0.5)); double off = 0.0; for (int n = 3; n < 8; n += 2) off = std::max (off, std::abs (db (line (x, 200.0 * n, 9600) / line (x, 200.0, 9600)) - db (line (y, 200.0 * n, 9600) / line (y, 200.0, 9600))));
    within ("  its odd harmonics up to the seventh at 0.2 V, worst dB", off, 0.0, 1.0);
}
double hz (const Samples& y) { int n = 0; double first = 0.0, last = 0.0; for (size_t i = y.size() / 2; i + 1 < y.size(); ++i) if (y[i] <= 0.0f && y[i + 1] > 0.0f) { const double at = (double) i + (double) -y[i] / ((double) y[i + 1] - y[i]); if (n++ == 0) first = at; last = at; } return n > 1 ? (n - 1) * kFs / (last - first) : 0.0; }
double peakOf (Subject& s, double from, double to) { double best = 0.0, top = -200.0; for (double f = from; f < to; f *= 1.04) if (const double g = gainAt (s, f); g > top) { top = g; best = f; } return best; }
void own (const Registry& r)
{
    const auto get = [&] (const char* id) { return Subject (*r.find (id)); };
    std::printf ("\nWhat each is known for\n");
    { auto a = get ("drive.plumbline"), b = get ("drive.needle"); a.set ("drive", 3).set ("volume", 8).set ("attack", 2).set ("gate", 0); b.set ("drive", 3).set ("level", 8).set ("attack", 3); same (r, "Precision Drive", a, b, 1.0, 0.5); }
    {
        auto s = get ("drive.plumbline"); const auto closes = [&] (double knob, double peak) { s.set ("gate", knob); s.run (sine (110.0, peak, 0.6)); return (double) s.fx->readout (0); };
        within ("  gate at 0 leaves even hiss alone, dB", closes (0.0, 1.0e-4), 0.0, 0.0); within ("  gate at 4 closes on hiss, dB", closes (4.0, 3.0e-4), -90.0, -15.0); within ("  and lets a soft note through, dB", closes (4.0, 0.02), -0.5, 0.0); within ("  hard at 10: a dying note is cut, dB", closes (10.0, 0.01), -110.0, -60.0);
        s.set ("gate", 10.0); s.fx->reset(); auto x = sine (110.0, 0.2, 0.5); for (size_t i = 12000; i < x.size(); ++i) x[i] *= 1.0e-4f; const auto y = s.run (x); double late = 0.0; for (size_t i = 12000 + 2400; i < x.size(); ++i) late = std::max (late, (double) std::abs (y[i])); within ("  50 ms after the mute it is silent, dBFS", db (late), -200.0, -100.0);
    }
    { auto a = get ("drive.escarpment"), b = get ("drive.cliff"); a.set ("drive", 6).set ("volume", 4); b.set ("drive", 6).set ("level", 4); same (r, "Box of Rock, drive", a, b, 0.4); a.defaults(); a.set ("drive-on", 0).set ("boost-on", 1).set ("boost", 6); auto c = get ("drive.ridge"); c.set ("boost", 6).set ("level", 0); same (r, "Box of Rock, boost", a, c, 0.4);
      a.defaults(); a.set ("volume", 0.2).set ("boost", 5); const double alone = gainAt (a, 400.0); a.set ("boost-on", 1); within ("  the boost behind the drive makes it louder, dB", gainAt (a, 400.0) - alone, 8.0, 40.0); }
    { auto a = get ("drive.cathedral"), b = get ("drive.monsoon"); a.set ("octave", 0).set ("distortion", 5).set ("filter", 7).set ("amplitude", 8); b.set ("octave", 0).set ("distortion", 5).set ("filter", 3).set ("level", 8); same (r, "Life Pedal, distortion", a, b, 0.6);
      a.set ("octave", 10).set ("distortion", 0); const auto y = a.run (sine (330.0, 0.03, 0.5)); within ("  octave full up: the octave over the note, dB", db (line (y, 660.0, 9600) / line (y, 330.0, 9600)), 12.0, 60.0);
      a.defaults(); a.set ("octave-distortion", 0).set ("booster", 1).set ("magnitude", 6); auto c = get ("drive.drizzle"); c.set ("boost", 6); same (r, "Life Pedal, boost", a, c, 0.4); }
    {
        auto s = get ("drive.reliquary"); s.set ("channel", 1); double least = 0.0, low = 200.0; for (double f = 150.0; f < 3000.0; f *= 1.06) if (const double g = gainAt (s, f); g < low) { low = g; least = f; } within ("VLD1, clean: the tone network is lowest at, Hz (its maker: 600 to 700)", least, 350.0, 900.0);
        const double plain = gainAt (s, 10000.0); s.set ("clean-presence", 1); within ("  Presence at 10 kHz, dB (drawing: 9)", gainAt (s, 10000.0) - plain, 7.5, 10.5); within ("  clean at 0.2 V, %", dirt (s, 200.0, 0.05), 0.0, 3.0);
        // Both channels as one netlist each, written from the drawing once more and solved part by part by the solver of the other pedals.
        const auto whole = [] (const char* text, const Samples& x) { drive::Net n; drive::Net::State state; Samples y (x.size()); if (! n.compile (text, {}) || ! n.prepare (8.0 * kFs, state)) { std::printf ("FAIL  %s\n", n.error().c_str()); ++failed; return y; } n.settle (state); dsp::Oversampler o; o.setFactor (8); o.reset(); const double rest = n.process (state, 0.0); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) o.process (4.3629 * x[i], [&] (double v) { return n.process (state, v) - rest; }); return y; };
        const char* const drivenNet = R"(V B b 0 260; IN in; R G in g1 1k; R R1 g1 0 220k; C M1 g1 0 110p; T V1 p1 g1 k1 12AX7; R R3 b p1 220k; R R2 k1 0 910; C C1 k1 0 1u;
C C2 p1 a 47n; R R16 a 0 4.7M; C C11 a d 2.2n; R PA d g2 462.5k; R PB g2 0 37.5k; C C12 g2 0 670p; T V2 p2 g2 k2 12AX7; R R10 b p2 220k; C C23 p2 0 560p; R R9 k2 0 1.5k; C C13 k2 0 1u;
C C14 p2 e 2.2n; R R17 e 0 1M; R R11 e f 470k; C C24 e f 560p; C C25 f g3 4.7n; R R26 g3 0 68k; C M3 g3 0 110p; T V3 p3 g3 k3 12AX7; R R19 b p3 150k; C C38 p3 0 1.12n; R R12 k3 0 3.3k;
R R62 p3 h 470k; C C27 p3 h1 560p; R R30 h1 h 220k; C C26 h g4 2.2n; R R63 g4 0 470k; C M4 g4 0 110p; T V4 p4 g4 k4 12AX7; R R13 b p4 220k; C C18 p4 0 560p; R R18 k4 0 2.2k; C C15 k4 0 47u;
C C8 p4 t 10n; R R14 t u 100k; R BA u w 500k; R BB w v 500k; C C54 u w 10n; C C28 w v 11.1n; R MID v 0 8k; R R15 w o 100k; C C19 t q 250p; R TA q o 500k; R TB o r 500k; C C21 r 0 2.2n; C C22 o x 33n; R R58 x y 47k; R VA y z 500k; R VB z 0 500k; R PR z z1 75k; C C58 z1 0 2.2n; R LD z 0 213k; OUT z;)";
        const char* const plainNet = R"(V B b 0 260; IN in; R G in g1 1k; R R1 g1 0 220k; C M1 g1 0 110p; T V1 p1 g1 k1 12AX7; R R3 b p1 220k; R R2 k1 0 910; C C1 k1 0 1u;
C C2 p1 t 47n; R R4 t u 100k; R BA u w 500k; R BB w v 500k; C C3 u w 4.7n; C C4 w v 22n; R MID v 0 8k; R R5 w o 100k; C C5 t q 250p; R TA q o 500k; R TB o r 500k; C C6 r 0 2.2n; C C17 o x 10n; R R67 x y 470k; R R66 y 0 220k; R VA y g2 600k; R VB g2 0 400k; C C63 g2 0 192p;
T V2 p2 g2 k2 12AX7; R R7 b p2 220k; R R6 k2 0 1.5k; C C10 p2 z 47n; R LD z 0 213k; OUT z;)";
        for (int side = 0; side < 2; ++side)
        {
            s.defaults(); s.set ("channel", side); double least2 = 100.0, most2 = -100.0, off = 0.0; const double gives = (side == 0 ? 1.0 : 4.0) * 0.36 * 0.15 / 4.3629;
            for (double f : { 82.0, 200.0, 500.0, 1000.0, 2500.0, 6000.0 }) { const auto x = sine (f, 2.0e-4, 0.6); const double apartBy = db (line (s.run (x), f, 14400)) - db (gives * line (whole (side == 0 ? drivenNet : plainNet, x), f, 14400)); least2 = std::min (least2, apartBy); most2 = std::max (most2, apartBy); }
            within (side == 0 ? "  drive channel against the netlist of the drawing, soft, dB: lowest" : "  clean channel against it, soft, dB: lowest", least2, -1.5, 1.5); within ("    and highest", most2, -1.5, 1.5);
            const auto x = sine (220.0, side == 0 ? 0.02 : 0.2, 0.6), y = s.run (x), z = whole (side == 0 ? drivenNet : plainNet, x); for (int n = 2; n < 6; ++n) if (line (z, 220.0 * n, 14400) > 0.01 * line (z, 220.0, 14400)) off = std::max (off, std::abs (db (line (y, 220.0 * n, 14400) / line (y, 220.0, 14400)) - db (line (z, 220.0 * n, 14400) / line (z, 220.0, 14400)))); within ("    harmonics above 1 %, worst dB apart", off, 0.0, 3.0);
        }
        s.defaults(); s.set ("drive", 1.0); const double less = gainAt (s, 1000.0, 1.0e-4); s.set ("gain", 1); within ("  Gain switch, dB", gainAt (s, 1000.0, 1.0e-4) - less, 0.3, 12.0); const double at = gainAt (s, 200.0, 1.0e-4); s.set ("gain", 0); within ("    and lower down", at - gainAt (s, 200.0, 1.0e-4), 5.0, 12.0);
        s.defaults(); s.set ("presence", 0); const double dark = gainAt (s, 5000.0, 1.0e-4); s.set ("presence", 10); within ("  Presence of the drive channel at 5 kHz, dB", gainAt (s, 5000.0, 1.0e-4) - dark, 6.0, 40.0);
    }
    {
        auto s = get ("filter.switchyard"); s.set ("depth", 0).set ("resonance", 0).set ("frequency", 500); within ("Filter Factory: two poles fall an octave by, dB", gainAt (s, 4000.0) - gainAt (s, 8000.0), 11.0, 13.5); s.set ("four-poles", 1); within ("  four poles, dB", gainAt (s, 4000.0) - gainAt (s, 8000.0), 22.5, 26.5);
        s.defaults(); s.set ("depth", 0).set ("resonance", 10).set ("frequency", 700); auto x = sine (100.0, 0.0, 2.0); x[10] = 0.5f; const auto y = s.run (x); within ("  full resonance sings at, Hz", hz (y), 630.0, 740.0); within ("    as loud as, dBFS", db (rms (y, 48000)), -26.0, -3.0);
        s.defaults(); s.set ("resonance", 0).set ("waveform", 3).set ("speed", 10).set ("frequency", 400).set ("depth", 6); const auto z = s.run (sine (2000.0, 0.2, 1.0)); int flips = 0; bool open = false; double level = 0.0; for (size_t i = 4800; i < z.size(); ++i) { level += 0.01 * (std::abs (z[i]) - level); const bool now = level > (open ? 0.01 : 0.04); if (now != open) ++flips; open = now; } within ("  the square at 10 Hz opens and shuts in 0.9 s, times", flips, 16, 20);
    }
    {
        auto s = get ("filter.treadle-trio"); s.set ("level", 0).set ("position", 0); const double heel = peakOf (s, 80.0, 4000.0); s.set ("position", 10); const double toe = peakOf (s, 80.0, 4000.0); within ("Wah-Fuzz-Swell: heel at, Hz", heel, 120.0, 420.0); within ("  toe is higher by, times", toe / heel, 3.0, 15.0);
        s.set ("treadle", 1).set ("position", 5); within ("  Swell in the middle, dB", gainAt (s, 500.0), -6.5, -5.5); s.set ("position", 0); within ("    and heel down, dB", gainAt (s, 500.0), -200.0, -60.0); s.set ("position", 10).set ("fuzz", 1); within ("  the fuzz at 0.1 V, %", dirt (s, 200.0, 0.025), 20.0, 90.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    Registry registry; registerAll (registry); const std::string what = argc > 1 ? argv[1] : ""; std::vector<const EffectDef*> mine; for (const auto& id : kWhole) if (const auto* d = registry.find (id)) mine.push_back (d);
    if (what == "--cpu") { for (const auto* d : mine) { Subject s (*d); std::printf ("%-24s %5.2f %%\n", d->info.id.c_str(), cost (s)); } return 0; }
    if (what == "--fold") { for (int k = 2; k < argc; ++k) if (const auto* d = registry.find (argv[k])) { Subject s (*d); std::printf ("%-24s at 0.03 %.1f   0.1 %.1f   0.35 %.1f dB\n", argv[k], folding (s, 0.03), folding (s, 0.1), folding (s, 0.35)); } return 0; }
    if (what == "--with" && argc > 3) { Subject s (*registry.find (argv[2])); for (int k = 4; k + 1 < argc; k += 2) s.set (argv[k], std::atof (argv[k + 1])); const double peak = std::atof (argv[3]); std::printf ("folding %.1f  level %+.1f dB  dirt %.1f %%  gain", folding (s, peak), db (rms (s.run (phrase (peak))) / rms (phrase (peak))), dirt (s, 200.0, peak)); for (double f : { 31.0, 82.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) std::printf (" %.0f:%+.1f", f, gainAt (s, f)); const auto y = s.run (sine (220.0, peak, 0.4)); std::printf ("  harmonics"); for (int n = 2; n < 8; ++n) std::printf (" %+.1f", db (line (y, 220.0 * n, 9600) / line (y, 220.0, 9600))); std::printf ("\n"); return 0; }
    if (what == "--near")
    {
        std::map<std::string, Portrait> others; const std::string file = argc > 2 ? argv[2] : ""; if (std::ifstream in (file); in) for (std::string l; std::getline (in, l);) { std::istringstream w (l); std::string id; size_t n = 0; w >> id >> n; auto& p = others[id]; p.bands.resize (n); for (double& v : p.bands) w >> v; w >> n; p.harmonics.resize (n); for (double& v : p.harmonics) w >> v; }
        if (others.empty())
        {
            std::ofstream out (file.empty() ? "near.txt" : file); for (const auto& d : registry.all()) { if (d->info.instrument || std::find (kWhole.begin(), kWhole.end(), d->info.id) != kWhole.end()) continue; const auto p = others[d->info.id] = portrait (*d); out << d->info.id << ' ' << p.bands.size(); for (double v : p.bands) out << ' ' << v; out << ' ' << p.harmonics.size(); for (double v : p.harmonics) out << ' ' << v; out << '\n'; }
        }
        for (const auto* d : mine) others[d->info.id] = portrait (*d);
        for (const auto* d : mine) { std::vector<std::pair<double, std::string>> closest; for (const auto& [id, p] : others) if (id != d->info.id) closest.push_back ({ apart (others[d->info.id], p), id }); std::sort (closest.begin(), closest.end()); std::printf ("%-22s", d->info.id.c_str()); for (int k = 0; k < 4; ++k) std::printf ("  %s %.1f dB", closest[(size_t) k].second.c_str(), closest[(size_t) k].first); std::printf ("\n"); }
        return 0;
    }
    if (what == "--edge")
    {
        const std::map<std::string, const char*> knob { { "drive.plumbline", "drive" }, { "drive.cathedral", "distortion" }, { "drive.escarpment", "drive" }, { "drive.reliquary", "drive" } };
        for (const auto* d : mine)
        {
            Subject s (*d); constexpr bool bass = false; const auto x = phrase (0.125, bass ? 41.2 : 82.4); // As the app plays it: with the input level of the block in front and taken back behind it.
            const float pad = (float) std::pow (10.0, 0.05 * d->info.inputDb); auto softer = x; for (float& v : softer) v *= pad; std::printf ("%-22s level at the default %+.1f dB", d->info.id.c_str(), db (rms (s.run (softer)) / rms (softer)));
            if (const auto k = knob.find (d->info.id); k != knob.end()) for (double v = 0.0; v <= 10.0; v += 1.25) { s.set (k->second, v); std::printf ("  | %.2f: %.1f %.1f %.1f %%", v, dirt (s, bass ? 80.0 : 200.0, 0.015 * pad), dirt (s, bass ? 80.0 : 200.0, 0.06 * pad), dirt (s, bass ? 80.0 : 200.0, 0.2 * pad)); }
            std::printf ("\n");
        }
        return 0;
    }
    for (const auto* d : mine) if (what.empty() || d->info.id.find (what) != std::string::npos) common (*d);
    if (what.empty() || what == "own") own (registry);
    std::printf ("\n%d checks, %d failed\n", checks, failed); return failed ? 1 : 0;
}
