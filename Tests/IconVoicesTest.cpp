// The filters, pitch devices, compressors and equalisers that were missing: first what must hold for every one of them,
// then the figures that do not come from the code: responses worked out by hand or by the solver in core/Circuit.h, the
// makers' own numbers, and how far each one is from its nearest neighbour in the list.
//   IconVoicesTest             prints failures only
//   IconVoicesTest --all       prints every number
//   IconVoicesTest --near      the distances and the load
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/CircuitEffect.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

using namespace mr;
using dsp::kPi;
using Signal = std::vector<float>;
using Complex = std::complex<double>;

namespace
{
int failed = 0, total = 0;
bool talk = false;
void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; if (! ok) ++failed;
    if (talk || ! ok) std::printf ("%s  %-84s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
void near (const std::string& name, double got, double want, double tolerance) { between (name, got, want - tolerance, want + tolerance); }
void yes (const std::string& name, bool ok) { between (name, ok ? 1 : 0, 1, 1); }
const Registry& all() { static const Registry r = [] { Registry x; registerAll (x); return x; }(); return r; }

struct Entry { const char* id; const char* other; std::map<std::string, double> set; double folding = -60.0; std::map<std::string, double> mine {}; };
// `other`: the block of the catalogue that is nearest to it, `set` brings it as near as its controls allow, `mine` is for the block itself. "#3" is the fourth control.
const std::vector<Entry> kEntries {
    { "fuzz.cellar", "pitch.stair-sub", { { "oct1", 0 }, { "oct2", 10 }, { "direct", 5 } } },
    { "filter.env-duck", "filter.env-opto", { { "gain", 1 } } }, { "filter.env-current", "filter.env-opto", { { "gain", 1 } } }, { "filter.env-coil", "filter.env-touch", {} }, { "filter.env-chopped", "filter.env-opto", { { "mode", 0 } } },
    { "filter.env-tongue", "filter.env-opto", { { "gain", 1 }, { "peak", 5 } } }, { "filter.env-course", "filter.env-opto", { { "mode", 0 } } }, { "filter.wah-shutter", "filter.wah-buffered", {} }, { "filter.wah-spring", "filter.wah-reso", {} },
    { "filter.eq-compact7", "filter.eq-octave7", { { "#0", -9 }, { "#3", 12 }, { "#5", 9 } }, -60.0, { { "#0", -9 }, { "#3", 12 }, { "#5", 9 } } }, { "filter.eq-small6", "filter.eq-compact7", { { "#0", -9 }, { "#3", 12 }, { "#5", 9 } }, -60.0, { { "#0", -9 }, { "#3", 12 }, { "#5", 9 } } },
    { "dynamics.buffered-sustain", "dynamics.ota-squash", {} }, { "dynamics.trimmed-squash", "dynamics.ota-squash", {} }, { "dynamics.photo-tilt", "dynamics.opto-bass", {} }, { "dynamics.valve-lights", "dynamics.photo-tilt", {} }, { "dynamics.fet-parallel", "dynamics.fet-limiter", {} },
    { "pitch.low-switch", "pitch.stair-sub", { { "oct2", 0 } } }, { "pitch.splice-box", "pitch.twin-shift", {} }, { "pitch.lever-shifter", "pitch.twin-shift", {} }, { "pitch.four-hands", "pitch.key-voices", {} }, { "pitch.standing-air", "pitch.lifted-dampers", {} },
    { "pitch.nine-tapes", "pitch.ensemble-haze", {} }, { "pitch.ten-doors", "modulation.still-detune", {} }, { "modulation.walnut-ring", "modulation.carrier-ring", {} }, { "modulation.bell-machine", "modulation.carrier-ring", {} }, { "modulation.bread-knife", "modulation.pattern-slicer", {} } };

struct Unit
{
    explicit Unit (const std::string& id, double rate = 48000.0, int block = 64) : def (all().find (id)), fs (rate), size (block)
    {
        if (def == nullptr) { std::printf ("missing: %s\n", id.c_str()); std::exit (1); }
        fx = def->create(); fx->prepare (fs, 4096); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); fx->reset();
    }
    int index (const std::string& id) const { if (id[0] == '#') return std::atoi (id.c_str() + 1); for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) return (int) i; std::printf ("%s has no %s\n", def->info.id.c_str(), id.c_str()); std::exit (1); }
    Unit& set (const std::string& id, double v) { fx->setParameter (index (id), (float) v); return *this; }
    Unit& settle() { fx->reset(); return *this; }
    void run (Signal& l, Signal& r, const std::function<void (double)>& each = {})
    {
        for (size_t i = 0; i < l.size(); i += (size_t) size) { if (each) each ((double) i / fs); Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> ((size_t) size, l.size() - i); fx->process (b); }
    }
    Signal run (const Signal& x, const std::function<void (double)>& each = {}) { Signal l = x, r = x; run (l, r, each); return l; }
    float seen() const { return fx->readout (0); }
    const EffectDef* def; double fs; int size; std::unique_ptr<Effect> fx;
};
double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }
double undb (double x) { return std::pow (10.0, x / 20.0); }
Signal sine (double seconds, double hz, double dbfs, double fs = 48000.0) { Signal x ((size_t) (seconds * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (undb (dbfs) * std::sin (2.0 * kPi * hz * (double) i / fs)); return x; }
double rms (const Signal& x, double from = 0.0, double to = 1.0e9, double fs = 48000.0) { double s = 0.0; size_t n = 0; for (size_t i = (size_t) (from * fs); i < std::min (x.size(), (size_t) std::min (to * fs, 1.0e12)); ++i, ++n) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, n)); }
double peak (const Signal& x, double from = 0.0) { double m = 0.0; for (size_t i = (size_t) (from * 48000.0); i < x.size(); ++i) m = std::max (m, (double) std::abs (x[i])); return m; }
Complex line (const Signal& x, double hz, double from, double to, double fs = 48000.0)
{
    Complex s = 0.0; double w = 0.0; const size_t a = (size_t) (from * fs), n = (size_t) (to * fs) - a;
    for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n); s += h * (double) x[a + i] * std::polar (1.0, -2.0 * kPi * hz * (double) (a + i) / fs); w += h; }
    return 2.0 * s / w;
}
double level (const Signal& x, double hz, double from, double to) { return db (std::abs (line (x, hz, from, to))); }
// The strongest partial near a frequency, in cents from it.
double cents (const Signal& x, double hz, double from, double to, double reach = 70.0) { double best = 0.0, top = -1.0; for (double c = -reach; c <= reach; c += 0.5) { const double p = std::abs (line (x, hz * std::exp2 (c / 1200.0), from, to)); if (p > top) { top = p; best = c; } } return best; }
void pluck (Signal& s, double fs, double hz, double amp, double from, double length)
{
    const size_t a = (size_t) (from * fs), n = std::min ((size_t) (length * fs), s.size() - a);
    for (int k = 1; k <= 30 && k * hz < 9000.0; ++k) { Complex p = std::polar (amp * std::abs (std::sin (kPi * k * 0.23)) / std::pow (k, 1.15), 1.1 * k); const Complex step = std::polar (std::exp (-(0.9 + 0.3 * k) / fs), 2.0 * kPi * k * hz / fs); for (size_t i = 0; i < n; ++i) { s[a + i] += (float) (std::min (1.0, (double) i / (0.0015 * fs)) * std::min (1.0, (double) (n - i) / (0.01 * fs)) * p.imag()); p *= step; } }
}
Signal phrase (double fs, double seconds = 3.0) { Signal s ((size_t) (seconds * fs), 0.0f); const double notes[] { 110, 164.8, 220, 130.8, 196, 261.6, 146.8 }; for (int k = 0; 0.02 + 0.42 * k + 0.45 < seconds; ++k) pluck (s, fs, notes[k % 7], 0.16, 0.02 + 0.42 * k, 0.40); return s; }

// --- what holds for every block -----------------------------------------------------------------------------------------
double folding (Unit& u)
{
    const double f = 1000.0 * 1.0003; const Signal y = u.run (sine (4.0, f, -18.0)); const size_t n = 65536, from = y.size() - n - 100; std::vector<Complex> z (n);
    for (size_t i = 0; i < n; ++i) { const double t = 2.0 * kPi * (double) i / (double) n; z[i] = y[from + i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)); }
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (z[i], z[j]); }
    for (size_t l = 2; l <= n; l <<= 1) { const Complex w = std::polar (1.0, -2.0 * kPi / (double) l); for (size_t i = 0; i < n; i += l) { Complex c = 1; for (size_t k = 0; k < l / 2; ++k) { const Complex a = z[i + k], b = z[i + k + l / 2] * c; z[i + k] = a + b; z[i + k + l / 2] = a - b; c *= w; } } }
    double top = 0.0, bad = 0.0; const double bin = 48000.0 / (double) n;
    // What the block makes on purpose lies on multiples of a quarter of the tone; an alias does not.
    for (size_t i = 20; i < n / 2; ++i) { const double m = std::abs (z[i]), at = (double) i * bin, base = 0.25 * f; top = std::max (top, m); if (std::abs (at - std::round (at / base) * base) > 14.0) bad = std::max (bad, m); }
    return db (bad / top);
}
bool shifts (const std::string& id) { return id.starts_with ("pitch.splice") || id.starts_with ("pitch.lever") || id.starts_with ("pitch.four") || id.starts_with ("pitch.ten") || id.starts_with ("pitch.nine") || id.starts_with ("pitch.standing") || id.starts_with ("modulation."); }

void contract()
{
    const Signal play = phrase (48000.0, 2.0); Signal hiss ((size_t) 24000); uint32_t s = 7; for (auto& v : hiss) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; v = (float) (0.8 * ((double) s / 2147483648.0 - 1.0)); }
    for (const auto& e : kEntries)
    {
        const std::string id = e.id; Unit u (id); const auto& ps = u.def->info.params;
        yes (id + ": reference, note and its own controls", ! u.def->info.reference.empty() && u.def->info.note.size() > 80 && ps.size() >= 4 && u.def->info.note.find ("dentical") == std::string::npos);
        const Signal first = u.run (play); u.run (hiss); u.settle(); const Signal again = u.run (play); double most = 0.0; for (size_t i = 0; i < play.size(); ++i) most = std::max (most, (double) std::abs (first[i] - again[i])); between (id + ": reset forgets", db (most), -300, -110);
        for (int size : { 1, 7, 2048 }) { Unit v (id, 48000.0, size); const Signal y = v.run (play); most = 0.0; for (size_t i = 0; i < y.size(); ++i) most = std::max (most, (double) std::abs (y[i] - first[i])); between (id + ": blocks of " + std::to_string (size), db (most), -300, -95); }
        between (id + ": loudness against bypass, dB", db (rms (first) / rms (play)), -9.0, 6.0);
        { Unit v (id); between (id + ": silence stays silence, dBFS", db (peak (v.run (Signal (48000, 0.0f)))), -300, -95); }
        { Unit v (id); v.run (play); const double tail = std::min (v.fx->tailSeconds(), 12.0); const Signal y = v.run (Signal ((size_t) (48000 * (tail + 0.6)), 0.0f)); if (v.fx->tailSeconds() < 12.0) between (id + ": quiet after its tail, dB", db (peak (y, tail + 0.3) / std::max (1e-9, peak (first))), -300, -55); }
        // Nonsense in, something finite out, and it recovers.
        { Unit v (id); Signal bad = play; for (size_t i = 0; i < bad.size(); i += 97) bad[i] = i % 3 == 0 ? std::nanf ("") : 1.0e30f; v.run (bad); v.settle(); const Signal y = v.run (play); bool ok = true; for (float x : y) ok = ok && std::isfinite (x); yes (id + ": plays again after nonsense", ok); }
        for (double fs : { 44100.0, 96000.0, 192000.0 }) { Unit v (id, fs); const Signal x = phrase (fs, 2.0); between (id + ": level at " + std::to_string ((int) fs) + " against 48 kHz, dB", std::abs (db (rms (v.run (x), 0, 2, fs) / rms (first))), 0, 1.2); }
        // Knobs thrown about at four rates.
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Unit v (id, fs, 48); uint32_t r = 4711; const auto dice = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (double) r / 4294967296.0; }; double next = 0.0;
            const Signal y = v.run (phrase (fs, 2.0), [&] (double t) { if (t < next) return; next = t + 0.02; for (int k = 0; k < 3; ++k) { const size_t p = (size_t) (dice() * (double) ps.size()); const double a = dice(); v.fx->setParameter ((int) p, (float) (a < 0.2 ? ps[p].min : a > 0.8 ? ps[p].max : ps[p].min + (ps[p].max - ps[p].min) * a)); } });
            bool ok = true; double top = 0.0; for (float x : y) { ok = ok && std::isfinite (x); top = std::max (top, (double) std::abs (x)); } yes (id + ": finite with knobs thrown about", ok); between (id + ": and bounded, dBFS", db (top), -300, 32);
        }
        { Unit v (id); for (size_t p = 0; p < ps.size(); ++p) v.fx->setParameter ((int) p, std::nanf ("")); bool ok = true; for (float x : v.run (play)) ok = ok && std::isfinite (x); yes (id + ": survives a knob that is not a number", ok); }
        // Each knob turned from end to end and back while a low tone sounds: nothing above 7 kHz that is not there at rest.
        const auto treble = [] (const Signal& y) { dsp::Biquad a, b; a.highpass (48000.0, 7000.0, 0.7071); b.highpass (48000.0, 7000.0, 0.7071); double top = 0.0; for (size_t i = 0; i < y.size(); ++i) { const double v = b.process (a.process (y[i])); if (i > 14400) top = std::max (top, std::abs (v)); } return top; };
        const Signal tone = sine (1.2, 147.0, -18.0);
        for (size_t p = 0; p < ps.size(); ++p)
        {
            double still = 0.0; for (const float q : { ps[p].min, ps[p].max, ps[p].def, 0.5f * (ps[p].min + ps[p].max) }) { Unit v (id); v.fx->setParameter ((int) p, q); v.fx->reset(); still = std::max (still, treble (v.run (tone))); }
            Unit v (id); int at = 0; const Signal y = v.run (tone, [&] (double t) { const int k = (int) (t / 0.1); if (k != at) { at = k; v.fx->setParameter ((int) p, k % 2 ? ps[p].max : ps[p].min); } });
            between (id + ": no click from " + ps[p].name + ", dB over what is there at rest", db (treble (y) / std::max (still, 1.0e-2)), -300, shifts (id) ? 9.0 : 6.0);
        }
        if (! shifts (id)) { Unit v (id); between (id + ": folding of 1 kHz at the default, dB", folding (v), -300, e.folding); }
    }
}

// --- figures from elsewhere -----------------------------------------------------------------------------------------------
double gainAt (Unit& u, double hz, double dbfs = -60.0) { u.settle(); const double t = std::max (0.6, 40.0 / hz); const Signal x = sine (t + 0.6, hz, dbfs), y = u.run (x); return level (y, hz, 0.5, 0.5 + t) - dbfs; }
double solved (circuit::Circuit& c, double hz, double fs = 384000.0)
{
    c.reset(); const double t = std::max (0.25, 25.0 / hz); Complex s = 0.0, w = 0.0; const size_t skip = (size_t) (0.4 * fs), n = (size_t) (t * fs);
    for (size_t i = 0; i < skip + n; ++i) { const double p = 2.0 * kPi * hz * (double) i / fs, y = c.process (1.0e-3 * std::sin (p)); if (i >= skip) { const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - skip) / (double) n); s += h * y * std::polar (1.0, -p); w += h; } }
    return db (2.0 * std::abs (s / w) / 1.0e-3);
}

void compactSeven()
{
    struct Band { double ohms, first, second; }; constexpr Band parts[6] { { 100e3, 1.5e-6, 56e-9 }, { 82e3, .68e-6, 33e-9 }, { 100e3, .33e-6, 15e-9 }, { 100e3, .15e-6, 8.2e-9 }, { 82e3, .1e-6, 3.9e-9 }, { 82e3, 39e-9, 2.2e-9 } };
    const std::vector<std::array<double, 8>> settings { { 0, 0, 0, 0, 0, 0, 0, 0 }, { 15, 0, 0, -9, 0, 0, 6, 0 }, { -6, 3, 12, 12, -15, 9, 15, -7 }, { 0, 0, 0, 0, 0, 0, 0, 15 } };
    double worst = 0.0;
    for (const auto& set : settings)
    {
        circuit::Circuit c; const auto n = [] (const char* a, int k) { return std::string (a) + std::to_string (k); };
        c.input ("in"); c.opampIdeal ("in", "f", "a"); c.R ("a", "f", 4.7e3); c.R ("f", "g", 470); c.C ("g", "0", 15e-9);
        const double q = 0.5 + set[7] / 30.0; c.R ("a", "vp", 10e3); c.opampIdeal ("vp", "vm", "b"); c.R ("b", "vm", 10e3); c.R ("vp", "vw", 10e3 * q + 1); c.R ("vw", "vm", 10e3 * (1 - q) + 1); c.R ("vw", "vx", 2.2e3); c.C ("vx", "0", 10e-6);
        c.R ("b", "p", 3.3e3); c.opampIdeal ("p", "m", "o"); c.R ("o", "m", 3.3e3);
        for (int k = 0; k < 7; ++k)
        {
            const double t = 0.5 + set[(size_t) k] / 30.0; const auto w = n ("w", k), x = n ("x", k), y = n ("y", k), z = n ("z", k); c.R ("p", w.c_str(), 10e3 * t + 1); c.R (w.c_str(), "m", 10e3 * (1 - t) + 1);
            if (k == 6) { c.C (w.c_str(), x.c_str(), 47e-9); c.R (x.c_str(), "0", 820); continue; }
            c.C (w.c_str(), x.c_str(), parts[k].first); c.C (x.c_str(), y.c_str(), parts[k].second); c.R (y.c_str(), "0", parts[k].ohms); c.opampIdeal (y.c_str(), z.c_str(), z.c_str()); c.R (x.c_str(), z.c_str(), 330);
        }
        c.R ("o", "e", 4.7e3); c.R ("e", "h", 470); c.C ("h", "0", 15e-9); c.output ("e"); c.prepare (384000.0);
        Unit u ("filter.eq-compact7"); for (int k = 0; k < 7; ++k) u.set (n ("b", k + 1), set[(size_t) k]); u.set ("level", set[7]);
        for (double hz : { 60.0, 95.0, 200.0, 400.0, 790.0, 1600.0, 3300.0, 7000.0 }) { const double d = gainAt (u, hz) - solved (c, hz); worst = std::max (worst, std::abs (d)); if (talk) std::printf ("      GE-7 at %.0f Hz: %.2f dB apart\n", hz, d); }
    }
    between ("compact seven against its netlist in the other solver, 32 points, dB", worst, 0, 0.25);
    for (int k = 1; k <= 6; ++k) { Unit u ("filter.eq-compact7"); u.set ("b" + std::to_string (k), 15); double top = -99; for (double hz = 80; hz < 4000; hz *= 1.05) top = std::max (top, gainAt (u, hz)); between ("  slider " + std::to_string (k) + " alone at the top; the maker prints 15 dB", top, 12.5, 16.5); }
    { Unit u ("filter.eq-small6"); u.set ("b3", 18); near ("small six, one slider at the top; the maker prints 18 dB", gainAt (u, 400), 18, 1.5); u.set ("b3", -18); near ("  and at the bottom", gainAt (u, 400), -18, 1.5); }
}

void coilTouch()
{
    // The same filter in the other solver, for a photocell that is dark (330 k alone) and one of 5 k beside it, without the lamp.
    // At rest the block's cell stands where its own readout says; the frequency has to be the one of the netlist with that resistance.
    Unit u ("filter.env-coil"); u.set ("sens", 0).set ("peak", 10); u.run (Signal (4800, 0.0f)); const double rest = u.seen();
    const double gain = 1.0 / (470.0 + 0.02585 / 0.21e-3) / (1.0 / 22e3 + 1.0 / 100e3 + 1.0 / 470e3), grown = std::pow (1.0 / (2.0 * kPi * rest), 2.0) / (0.7 * 8.2e-9), back = (grown - 1.0) / gain * 150e3;
    circuit::Circuit c; c.input ("in"); c.C ("in", "a", 33e-9); c.R ("a", "b", 68e3); c.R ("b", "t", 1.5e3); c.L ("t", "l", 0.7); c.R ("l", "0", 55); c.R ("t", "0", 104.7e3); c.C ("t", "o", 8.2e-9);
    c.supply ("v", "0", 9.0); c.supply ("vr", "0", 5.1); circuit::BjtModel q; q.bf = 300; c.supply ("bias", "0", 1.413); c.C ("b", "bb", 1.0); c.R ("bb", "bias", 1.0e6);
    c.R ("v", "c", 22e3 * 1.0); c.bjt ("c", "bb", "e", q); c.R ("e", "0", 470); c.C ("c", "c1", 1.0); c.R ("c1", "i1", 100e3); c.opampIdeal ("0", "i1", "o1"); c.R ("i1", "o1", 100e3); c.C ("o1", "o2", 47e-9); c.R ("o2", "i2", 150e3); c.opampIdeal ("0", "i2", "o"); c.R ("i2", "o", back); c.C ("i2", "o", 220e-12); c.C ("c", "out", 1.0); c.R ("out", "0", 470e3); c.output ("out");
    if (! c.prepare (192000.0)) { yes ("coil touch: netlist", false); return; }
    double topA = -99, atA = 0, topB = -99, atB = 0; for (double hz = 200; hz < 700; hz *= 1.02) { const double a = gainAt (u, hz, -80), b = solved (c, hz, 192000.0); if (a > topA) { topA = a; atA = hz; } if (b > topB) { topB = b; atB = hz; } }
    near ("coil touch: resonance against the netlist, Hz", atA, atB, 0.04 * atB); near ("  and its height, dB", topA + 6.0, topB, 1.6);
}

void handFormulas()
{
    // Doctor Q in the dark: 47k, two 5 nF and 470k round an op-amp, by the textbook. sqrt (R1 R2) C, and R2 / 2 R1 at the top.
    { Unit u ("filter.env-duck"); u.set ("range", 0).set ("level", 0); double top = -99, at = 0; for (double hz = 120; hz < 400; hz *= 1.02) if (const double g = gainAt (u, hz); g > top) { top = g; at = hz; } near ("duck call at rest, Hz: 1 / 2 pi C sqrt (R1 R2)", at, 1.0 / (2.0 * kPi * 5.0e-9 * std::sqrt (47.0e3 * 470.0e3)), 6.0); near ("  its height, dB: R2 / 2 R1", top, db (5.0), 0.3); }
    // FX25: band-pass output at its own frequency is input share over feedback share.
    { Unit u ("filter.env-current"); u.set ("sense", 0).set ("range", 10).set ("level", 0); double top = -99; for (double hz = 35; hz < 80; hz *= 1.015) top = std::max (top, gainAt (u, hz, -70)); near ("current sweep at rest, height at Range 10, dB: 122k / 11k and the pull of two poles", top, db (122.0 / 11.0 * 1.0667), 1.5); between ("  shut near fifty hertz", u.seen(), 40, 60); }
    // MXR: the peak of the low-pass is Q sqrt-free: 240/200 and 200/47, less what gates of finite gain leave.
    { Unit u ("filter.env-chopped"); u.set ("threshold", 0).set ("tone", 1); u.run (Signal (4800, 0.0f)); const double f = u.seen(); double top = -99, at = 0; for (double hz = 0.6 * f; hz < 1.5 * f; hz *= 1.02) if (const double g = gainAt (u, hz, -70); g > top) { top = g; at = hz; } between ("chopped filter: where it stands against ideal gates", at / f, 0.86, 1.0); between ("  height of the hill, dB, below the 13.4 of ideal gates", top, 6.0, 13.4); }
    // Diamond: tilt round 900 Hz, by hand: A, B are the ends of a 50k track whose wiper is the op-amp's input.
    for (double turn : { 1.0, 5.0, 8.0 })
    {
        const auto tilt = [&] (double hz) { const Complex jw (0, 2 * kPi * hz), z = 15.0e3 + 1.0 / (jw * 5.6e-9), p = 1.0 / 47.5e3; const double f = 1.0 - turn / 10.0, ra = 50.0e3 * f + 1, rb = 50.0e3 * (1 - f) + 1; const Complex a = p + 1.0 / z + 1.0 / ra, b = p + 1.0 / z + 1.0 / rb; return db (std::abs ((p / a / ra + 1.0 / z / b / rb) / (1.0 / z / a / ra + p / b / rb))); };
        Unit u ("dynamics.photo-tilt"); u.set ("comp", 0).set ("eq", turn); const double at900 = gainAt (u, 900) - tilt (900); for (double hz : { 250.0, 4000.0 }) near ("level light: tilt at " + std::to_string ((int) hz) + " Hz, EQ " + std::to_string ((int) turn) + ", dB", gainAt (u, hz) - at900, tilt (hz), 0.25);
    }
    // Keeley: what Clip leaves in the bass, 2k and 15k behind the track.
    { Unit u ("dynamics.trimmed-squash"); u.set ("sustain", 0).set ("clip", 0); const double open = gainAt (u, 150, -80); u.set ("clip", 10); const double pot = 250e3 * 390e3 / 640e3; const Complex jw (0, 2 * kPi * 150.0), c = 1.0 / (1.0 / pot + jw * 2.2e-9), foot = 15.0e3 / (1.0 + jw * 15.0e3 * 10e-9) + 1.0 / (jw * 1e-6) + 2.0e3; near ("open clamp: what Clip takes away at 150 Hz, dB", gainAt (u, 150, -80) - open, db (std::abs (foot / (foot + c))), 0.8); }
}

void lowSwitchFilters()
{
    // Both filters of the octave pedal against the other solver, through the block: the unturned wave is there when nothing passes the detector's margin.
    for (double high : { 0.0, 5.0, 10.0 }) for (double bass : { 0.0, 7.0 })
    {
        circuit::Circuit c; c.input ("in"); c.R ("in", "a", 4.7e3); c.C ("a", "d", 150e-9); c.R ("a", "b", 22e3); c.C ("b", "d", 150e-9); c.R ("d", "0", 100e3 * high / 10 + 1); c.C ("d", "0", 22e-9); c.R ("b", "e", 18e3); c.C ("e", "o", 47e-9); c.R ("e", "f", 100e3 * (1 - bass / 10) + 1); c.C ("f", "0", 22e-9); c.opampIdeal ("f", "g", "o"); c.R ("g", "0", 47e3); c.R ("g", "o", 47e3); c.C ("g", "o", 22e-9); c.output ("o"); c.prepare (384000.0);
        Unit u ("pitch.low-switch"); u.set ("high", high).set ("bass", bass).set ("blend", 10).set ("level", 0); const double a = gainAt (u, 90, -90) - gainAt (u, 250, -90), b = solved (c, 90) - solved (c, 250);
        near ("low switch: slope of both filters, High " + std::to_string ((int) high) + " Bass " + std::to_string ((int) bass) + ", dB", a, b, 1.2);
    }
    for (double hz : { 82.4, 110.0, 196.0, 330.0 }) { Unit u ("pitch.low-switch"); u.set ("blend", 10); const Signal y = u.run (sine (1.5, hz, -18)); between ("low switch: the octave below " + std::to_string ((int) hz) + " Hz over the note, dB", level (y, 0.5 * hz, 0.5, 1.5) - level (y, hz, 0.5, 1.5), 1.0, 60.0); }
    for (double hz : { 164.8, 220.0, 440.0 }) { Unit u ("fuzz.cellar"); u.set ("blend", 10); const Signal y = u.run (sine (1.6, hz, -18)); near ("cellar steps: two octaves below " + std::to_string ((int) hz) + " Hz, cents", cents (y, 0.25 * hz, 0.6, 1.6), 0.0, 1.0); between ("  over everything between, dB", level (y, 0.25 * hz, 0.6, 1.6) - level (y, 0.5 * hz, 0.6, 1.6), 25, 200); }
    { Unit u ("fuzz.cellar"); u.run (sine (1.0, 220, -12)); const double held = u.seen(); u.run (Signal (2400, 0.0f)); between ("cellar steps: envelope while it plays, volts; 6.6 less two junctions and the load", held, 4.2, 5.6); between ("  50 ms after the note, share", u.seen() / held, 0.0, 0.25); }
}

void makersFigures()
{
    // Cali76: 19 % more output for twice the input at the lowest ratio, 3.5 % at the highest, at ten dB of reduction.
    for (int end = 0; end < 2; ++end)
    {
        const auto out = [&] (double dbfs) { Unit u ("dynamics.fet-parallel"); u.set ("ratio", end * 10).set ("attack", 10).set ("release", 0).set ("in", 3); const Signal y = u.run (sine (3.0, 1000, dbfs)); return std::pair { std::abs (line (y, 1000, 2.0, 3.0)), (double) u.seen() }; };
        double at = -40; while (at < 0 && out (at).second < 7.5) at += 0.5; const double rise = 100.0 * (out (at + 6.02).first / out (at).first - 1.0); between (end == 0 ? "twin river: more output for twice the input, lowest ratio, %; the manual says 19" : "  highest ratio, %; the manual says 3.5", rise, end == 0 ? 15 : 2.0, end == 0 ? 24 : 5.5);
        { Unit u ("dynamics.fet-parallel"); u.set ("ratio", end * 10).set ("attack", 10).set ("release", 0).set ("in", 10); u.run (sine (2.0, 1000, -12)); between ("  largest reduction for a strong guitar, dB; the manual says about 38, its lamp turns at 27", u.seen(), 24, 40); }
    }
    // CS-2: compression range of 38 dB, from the weakest to the strongest that comes out alike.
    { Unit u ("dynamics.buffered-sustain"); u.set ("sustain", 10); u.run (sine (2.0, 1000, -13)); near ("middle thread: reduction at the largest input, dB; the maker prints a range of 38", u.seen(), 38, 5); }
    // MF-102: ends of both ranges on the readout.
    for (const auto& [range, dial, hz] : { std::tuple { 0, 0.0, 0.6 }, std::tuple { 0, 10.0, 80.0 }, std::tuple { 1, 0.0, 30.0 }, std::tuple { 1, 10.0, 4000.0 } }) { Unit u ("modulation.walnut-ring"); u.set ("range", range).set ("frequency", dial).settle(); u.run (Signal (4800, 0.0f)); near ("walnut ring: carrier, Hz", u.seen(), hz, 0.01 * hz); }
    { Unit u ("modulation.walnut-ring"); u.set ("mix", 10).set ("frequency", 5).settle(); const Signal y = u.run (sine (1.5, 1000, -30)); const double c = u.seen(); near ("  sum and difference alike, dB", level (y, 1000 + c, 0.5, 1.5) - level (y, 1000 - c, 0.5, 1.5), 0, 0.5); between ("  the string itself is gone, dB", level (y, 1000, 0.5, 1.5) - level (y, 1000 + c, 0.5, 1.5), -200, -28); }
    // Ring Thing: one band each way, and the other one at the second output.
    { Unit u ("modulation.bell-machine"); u.set ("mode", 1).set ("wave", 5).set ("blend", 10).set ("filter", 10).set ("outputs", 1).settle(); Signal l = sine (1.5, 1000, -18), r = l; u.run (l, r); const double c = u.seen(); between ("bell machine: lower band in the upper one, dB", level (l, 1000 - c, 0.5, 1.5) - level (l, 1000 + c, 0.5, 1.5), -200, -60); between ("  and the other way round at the right", level (r, 1000 + c, 0.5, 1.5) - level (r, 1000 - c, 0.5, 1.5), -200, -60); }
    { Unit u ("modulation.bell-machine"); u.set ("tune", 1).set ("coarse", 5).settle(); u.run (sine (1.0, 196, -18)); near ("  Tune: the carrier is the note, cents", 1200 * std::log2 (u.seen() / 196.0), 0, 6); }
    // H949: ratios of the display, steps of the delay, 400 ms that repeat.
    for (const auto& [dial, ratio] : { std::pair { 0.0, 0.25 }, std::pair { 10.0 / 3.0, 0.5 }, std::pair { 20.0 / 3.0, 1.0 }, std::pair { 8.616, 1.5 }, std::pair { 10.0, 2.0 } }) { Unit u ("pitch.splice-box"); u.set ("function", 0).set ("manual", dial).set ("mix", 100).settle(); const Signal y = u.run (sine (2.0, 440, -18)); near ("splice box: " + std::to_string (ratio) + " of 440 Hz, cents", cents (y, 440 * ratio, 0.5, 2.0), 0, 8); }
    { Unit u ("pitch.splice-box"); u.set ("function", 2).set ("manual", 10).set ("mix", 100).settle(); u.run (sine (0.3, 440, -18)); near ("  widest micro shift; the manual says 1.07", u.seen(), 1.07, 0.0005); }
    { Unit u ("pitch.splice-box"); u.set ("function", 4).set ("mainDelay", 101).set ("mix", 100).settle(); Signal x (48000, 0.0f); x[4800] = 0.5f; const Signal y = u.run (x); size_t at = 0; for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[at])) at = i; near ("  delay in steps of 6.25 ms, ms", ((double) at - 4800.0) / 48.0, 100.0, 1.2); }
    { Unit u ("pitch.splice-box"); u.set ("function", 4).set ("mainDelay", 0).set ("mix", 100).settle(); const Signal y = u.run (phrase (48000, 3.0), [&] (double t) { if (t > 1.0) u.set ("repeat", 1); }); double same = 0, power = 1e-12; for (size_t i = 72000; i < 100000; ++i) { same += (double) y[i] * y[i + 19200]; power += (double) y[i] * y[i]; } between ("  Repeat: the last 400 ms come round, likeness", same / power, 0.98, 1.02); }
}

void keysAndThrows()
{
    // PS-6 in A minor: a third above A is C, above B it is D, above C it is E.
    for (const auto& [hz, to] : { std::pair { 220.0, 261.626 }, std::pair { 246.942, 293.665 }, std::pair { 261.626, 329.628 } }) { Unit u ("pitch.four-hands"); u.set ("balance", 10).set ("harmony", 5).set ("key", 9).set ("mode", 1).settle(); const Signal y = u.run (sine (2.0, hz, -18)); near ("four hands: third in A minor, cents", cents (y, to, 0.8, 2.0), 0, 6); }
    { Unit u ("pitch.four-hands"); u.set ("balance", 10).set ("harmony", 0).set ("outputs", 1).settle(); Signal l = sine (2.0, 220, -18), r = l; u.run (l, r); between ("  +1 oct at the left, dB over -1 oct", level (l, 440, 0.8, 2) - level (l, 110, 0.8, 2), 40, 300); between ("  -1 oct at the right", level (r, 110, 0.8, 2) - level (r, 440, 0.8, 2), 40, 300); }
    for (int k = 0; k < 11; ++k) { constexpr double first[] { 7, -24, -12, -7, -5, 3, 5, 7, 12, 24, 12 }; Unit u ("pitch.four-hands"); u.set ("balance", 10).set ("mode", 2).set ("pitch", k).settle(); const Signal y = u.run (sine (2.0, 330, -18)); near ("  Pitch Shifter at position " + std::to_string (k + 1) + ", cents", cents (y, 330 * std::exp2 (first[k] / 12), 0.8, 2.0), 0, 6); }
    { Unit u ("pitch.four-hands"); u.set ("mode", 4).set ("bend", 5).set ("rise", 500).set ("fall", 100).settle(); const Signal y = u.run (sine (3.0, 220, -18), [&] (double t) { u.set ("press", t >= 0.5 && t < 2.0 ? 1 : 0); }); near ("  S-Bend up an octave, cents", cents (y, 440, 1.2, 1.9), 0, 8); near ("  half way after half the rise", cents (y, 220 * std::exp2 (0.5), 0.73, 0.77, 300), 0, 110); near ("  and home again", cents (y, 220, 2.3, 3.0), 0, 4); }
    { Unit u ("pitch.lever-shifter"); u.set ("balance", 10).set ("mode", 2).set ("shift", 4).set ("key", 9).settle(); const Signal y = u.run (sine (2.0, 246.942, -18)); near ("lever shifter: third above B in A major, cents", cents (y, 293.665, 0.8, 2.0), 0, 8); }
    { Unit u ("pitch.ten-doors"); u.set ("effect", 3).set ("mix", 100).set ("pitchA", 24).set ("pitchB", 24).set ("depth", 0).set ("x", 0).settle(); Signal l = sine (2.0, 440, -18), r = l; u.run (l, r); near ("ten doors: MicroPitch up, cents; the guide says 50", cents (l, 440, 0.8, 2.0), 50, 2); near ("  and down", cents (r, 440, 0.8, 2.0), -50, 2); }
    // Superego: Latch goes on without the string, Gliss arrives.
    { Unit u ("pitch.standing-air"); u.set ("mode", 0).set ("dry", 0).set ("effect", 7).settle(); Signal x (48000 * 5, 0.0f); pluck (x, 48000, 220, 0.6, 0.1, 1.0); const Signal y = u.run (x, [&] (double t) { u.set ("press", t > 0.3 && t < 0.5 ? 1 : 0); }); near ("standing air: Latch after 1 and after 4 s, dB", db (rms (y, 3.9, 4.4) / rms (y, 0.9, 1.4)), 0, 1.5); near ("  still in tune, cents", cents (y, 220, 3.5, 4.5), 0, 4); }
    { Unit u ("pitch.standing-air"); u.set ("mode", 2).set ("dry", 0).set ("speed", 10).set ("gliss", 6).settle(); Signal x (48000 * 4, 0.0f); pluck (x, 48000, 220, 0.6, 0.1, 1.4); pluck (x, 48000, 330, 0.6, 1.6, 1.4); const Signal y = u.run (x); between ("  Gliss: on the way, the old note over the new one, dB", level (y, 330, 1.72, 1.78) - level (y, 330, 3.3, 3.9), -100, -6); near ("  and there at last, cents", cents (y, 330, 3.0, 3.9), 0, 6); }
    // Mel9: a chord of three notes comes out as these three notes.
    { Unit u ("pitch.nine-tapes"); u.set ("dry", 0).set ("preset", 1).set ("wow", 0).settle(); Signal x (48000 * 2, 0.0f); for (double hz : { 220.0, 277.18, 329.63 }) pluck (x, 48000, hz, 0.3, 0.05, 1.9); const Signal y = u.run (x); for (double hz : { 220.0, 277.18, 329.63 }) between ("nine tapes: " + std::to_string ((int) hz) + " Hz over what lies a quarter tone beside, dB", level (y, hz, 0.4, 1.9) - level (y, hz * 1.0293, 0.4, 1.9), 8, 200); }
    // SL-20: pattern 2 of bank 1 at 120 beats a minute strikes every eighth and is silent between.
    { Unit u ("modulation.bread-knife"); u.set ("pattern", 1).set ("tempo", 2).set ("duty", 3).settle(); const Signal y = u.run (sine (2.0, 600, -18)); double on = 0, off = 0; for (int k = 0; k < 7; ++k) { on += rms (y, 0.25 * k + 0.01, 0.25 * k + 0.04); off += rms (y, 0.25 * k + 0.09, 0.25 * k + 0.24); } between ("bread knife: slices over the gaps, dB", db (on / std::max (off, 1e-9)), 60, 300); }
    // Bad Horsie: a foot at the heel is bypass, and it takes the set time to get there.
    { Unit u ("filter.wah-spring"); u.set ("offDelay", 500).settle(); const Signal x = sine (2.0, 3000, -18), y = u.run (x, [&] (double t) { u.set ("position", t < 0.5 ? 5 : 0); }); between ("spring wah: 3 kHz while the wah is in, dB", db (rms (y, 0.2, 0.5) / rms (x)), -60, -8); between ("  0.3 s after the foot left", db (rms (y, 0.75, 0.8) / rms (x)), -60, -8); near ("  0.7 s after: the string as it was", db (rms (y, 1.2, 2.0) / rms (x)), 0, 0.05); }
}

// --- neighbours --------------------------------------------------------------------------------------------------------------
std::vector<double> colour (const Signal& y) { std::vector<double> c; for (int k = 0; k < 9; ++k) { dsp::Biquad f, g; const double hz = 45.0 * std::exp2 (k * 0.95); f.bandpass (48000, hz, 1.4); g.bandpass (48000, hz, 1.4); Signal b (y.size()); for (size_t i = 0; i < y.size(); ++i) b[i] = (float) g.process (f.process (y[i])); for (int t = 0; t < 24; ++t) c.push_back (db (rms (b, 0.02 + 0.105 * t, 0.02 + 0.105 * (t + 1)))); } return c; }
void neighbours (bool print)
{
    const Signal x = phrase (48000.0, 3.0);
    for (const auto& e : kEntries)
    {
        Unit a (e.id), b (e.other); for (const auto& [what, v] : e.set) b.set (what, v); for (const auto& [what, v] : e.mine) a.set (what, v); a.settle(); b.settle();
        // The treadles go down and up once in two seconds, as a foot would.
        const auto foot = [&e] (Unit& u) { return [&e, &u] (double t) { if (std::string (e.id).starts_with ("filter.wah")) u.set ("position", 5.0 - 5.0 * std::cos (kPi * t)); }; };
        const Signal y = a.run (x, foot (a)), z = b.run (x, foot (b)); auto c = colour (y), d = colour (z); const double shift = db (rms (y) / rms (z)), top = *std::max_element (c.begin(), c.end());
        double sum = 0.0; int n = 0; for (size_t i = 0; i < c.size(); ++i) { d[i] += shift; if (std::max (c[i], d[i]) < top - 40) continue; sum += std::abs (std::max (c[i], top - 55) - std::max (d[i], top - 55)); ++n; }
        double load = 1e9; for (int k = 0; k < 3; ++k) { Unit u (e.id); const auto t = std::chrono::steady_clock::now(); u.run (x); load = std::min (load, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 3.0 * 100.0); }
        if (print) std::printf ("%-28s %5.1f dB from %-28s %5.2f %% of a core\n", e.id, sum / std::max (1, n), e.other, load);
        between (std::string (e.id) + ": mean distance to " + e.other + " at one loudness, dB", sum / std::max (1, n), std::string (e.id).starts_with ("dynamics.") ? 0.6 : 1.0, 1e9); between (std::string (e.id) + ": load, % of a core", load, 0, 9.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    talk = argc > 1 && std::strcmp (argv[1], "--all") == 0; const bool only = argc > 1 && std::strcmp (argv[1], "--near") == 0;
    if (! only) { contract(); compactSeven(); coilTouch(); handFormulas(); lowSwitchFilters(); makersFigures(); keysAndThrows(); }
    neighbours (only || talk);
    std::printf ("%d checks, %d failed\n", total, failed); return failed ? 1 : 0;
}
