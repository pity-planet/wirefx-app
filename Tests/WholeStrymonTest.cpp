// The two Strymon pedals that are here as a whole, Weather Map (BigSky) and Clock Tower (TimeLine): every machine is played, every
// control has to do something on the machine it belongs to, and what is published about a machine has to hold.
//
//   WholeStrymonTest            checks, prints a line for each
//
// Nobody has listened to any of this.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/plugin/Kinds.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../Source/plugin/Kinds.cpp"

using namespace mr;

namespace
{
constexpr double fs = 48000.0;
using Signal = std::vector<float>;
struct Pair { Signal l, r; };
int failures = 0;
void check (bool good, const std::string& what) { if (! good) { ++failures; std::printf ("FAIL  %s\n", what.c_str()); } }
void between (const std::string& what, double v, double lo, double hi) { const bool good = v >= lo && v <= hi; if (! good) ++failures; std::printf ("%s  %s: %.3g (%.3g to %.3g)\n", good ? "ok  " : "FAIL", what.c_str(), v, lo, hi); }

const Registry& registry() { static const Registry* const r = [] { auto* all = new Registry; registerAll (*all); return all; }(); return *r; }
class Box
{
public:
    Box (const char* id, double rate = fs, int block = 64) : def_ (registry().find (id)), block_ (block) { if (def_ == nullptr) { std::printf ("FAIL  no %s\n", id); std::exit (1); } e_ = def_->create(); e_->prepare (rate, block); int i = 0; for (const auto& p : def_->info.params) e_->setParameter (i++, p.def); }
    Box& set (const char* id, double v) { for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) { e_->setParameter ((int) i, (float) v); return *this; } std::printf ("FAIL  no control %s\n", id); ++failures; return *this; }
    Box& settle() { e_->reset(); return *this; }
    Pair run (const Signal& l, const Signal& r) { Pair y { l, r }; for (size_t i = 0; i < l.size(); i += (size_t) block_) { Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = (int) std::min ((size_t) block_, l.size() - i); b.transport.bpm = 120.0; e_->process (b); } return y; }
    Pair run (const Signal& x) { return run (x, x); }
    const EffectInfo& info() const { return def_->info; }
    Effect& effect() { return *e_; }
private:
    const EffectDef* def_; std::unique_ptr<Effect> e_; int block_;
};

double rms (const Signal& x, double from = 0.0, double to = 1.0e9, double rate = fs) { const auto a = (size_t) (from * rate), b = std::min (x.size(), (size_t) (to * rate)); double s = 1.0e-30; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10.0 * std::log10 (s / (double) std::max<size_t> (1, b - a)); }
double peak (const Pair& y) { double p = 1.0e-12; for (const auto* s : { &y.l, &y.r }) for (float v : *s) { if (! std::isfinite (v)) return 1.0e9; p = std::max (p, (double) std::abs (v)); } return 20.0 * std::log10 (p); }
Signal silence (double seconds) { return Signal ((size_t) (seconds * fs), 0.0f); }
Signal sine (double hz, double amp, double seconds, double fade = 0.01) { Signal x ((size_t) (seconds * fs)); const double n = (double) x.size(); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (2.0 * dsp::kPi * hz * (double) i / fs) * std::min ({ 1.0, (double) i / (fade * fs), (n - (double) i) / (fade * fs) })); return x; }
Signal hiss (double seconds, double amp, uint32_t seed = 7) { dsp::Noise n (seed); Signal x ((size_t) (seconds * fs)); for (auto& v : x) v = (float) (amp * n.next()); return x; }
Signal joined (Signal a, const Signal& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
Signal notes (double seconds) { Signal x ((size_t) (seconds * fs), 0.0f); const double st[5] { 0, 7, 12, 3, 10 }; for (int n = 0; n * 0.4 < seconds - 0.4; ++n) { const double f = 130.8 * std::exp2 (st[n % 5] / 12.0); for (int k = 1; k < 9; ++k) for (size_t i = 0; i < (size_t) (0.39 * fs); ++i) { const double t = (double) i / fs; x[(size_t) (n * 0.4 * fs) + i] += (float) (0.08 / k * std::exp (-t * (3.0 + k)) * std::min (1.0, t / 0.002) * std::sin (2.0 * dsp::kPi * f * k * t)); } } return x; }
double tone (const Signal& x, double hz, double from, double to, double rate = fs) { const auto a = (size_t) (from * rate), n = std::min (x.size(), (size_t) (to * rate)) - a; double c = 0, s = 0, all = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.42 - 0.5 * std::cos (2.0 * dsp::kPi * (double) i / (double) n) + 0.08 * std::cos (4.0 * dsp::kPi * (double) i / (double) n), p = 2.0 * dsp::kPi * hz * (double) i / rate; c += w * x[a + i] * std::cos (p); s += w * x[a + i] * std::sin (p); all += w; } return 20.0 * std::log10 (2.0 * std::hypot (c, s) / all + 1.0e-12); }
Signal less (const Signal& a, const Signal& b) { Signal d (std::min (a.size(), b.size())); for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i]; return d; }
// Seconds for 60 dB, from the slope between -5 and -30 dB below the end of a burst.
double decay (const Signal& y, double from) { const double top = rms (y, from, from + 0.05); double a = -1, b = -1; for (double t = from; t + 0.05 < (double) y.size() / fs; t += 0.01) { const double v = rms (y, t, t + 0.05) - top; if (a < 0 && v < -5) a = t; if (v < -30) { b = t; break; } } return a < 0 || b < 0 ? 99.0 : (b - a) * 60.0 / 25.0; }
// When the echo of a short knock is loudest.
double comes (const Signal& y, double from, double to) { double best = 0, at = 0; for (double t = from; t < to; t += 0.0005) { const double v = std::pow (10.0, 0.1 * rms (y, t, t + 0.006)); if (v > 1.0001 * best) { best = v; at = t; } } return 1000.0 * at; }

const char* const kSky = "reverb.weather-map";
const char* const kTower = "delay.clock-tower";
// What the manual of the BigSky prints for each machine (page 4), in seconds. Magneto's "1.50mS" is read as 1.5 s.
constexpr double kTimes[12][2] { { 0.2, 20.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 0.8, 10.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 1.0, 50.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 0.2, 1.5 }, { 0.05, 2.0 }, { 0.133, 0.4 } };
double dialFor (int m, double seconds) { return 10.0 * std::log (seconds / kTimes[m][0]) / std::log (kTimes[m][1] / kTimes[m][0]); }

void everyMachine (const char* id, const char* loudest)
{
    Box probe (id); const auto& params = probe.info().params; const auto& types = params[0].choices; check (types.size() == 12, std::string (id) + " has twelve machines"); check ((int) params.size() == (std::strcmp (id, kSky) == 0 ? 36 : 45), std::string (id) + ": number of controls");
    const auto play = joined (notes (2.0), silence (1.0)); double worst = 0.0;
    std::vector<Signal> sounds;
    for (int m = 0; m < 12; ++m)
    {
        const std::string name = std::string (id) + " " + types[(size_t) m];
        // Finite with full noise into every end of every dial, and the same sound for blocks of any size.
        for (int all = 0; all < 2; ++all) { Box b (id); int i = 0; for (const auto& p : params) { if (i > 0 && p.id != "transport") b.effect().setParameter (i, all ? p.max : p.min); ++i; } b.set ("machine", m).set ("mix", 100).set ("hold", 0).settle(); const auto y = b.run (hiss (6.0, 0.9)); check (peak (y) < (all ? 26.0 : 12.0), name + ": loud noise at the ends of the dials, " + std::to_string (peak (y)) + " dB"); }
        { Box a (id), b (id, fs, 37); a.set ("machine", m).settle(); b.set ("machine", m).settle(); const auto p = a.run (play), q = b.run (play); double d = 0; for (size_t i = 0; i < play.size(); ++i) d = std::max ({ d, (double) std::abs (p.l[i] - q.l[i]), (double) std::abs (p.r[i] - q.r[i]) }); check (d < 2.0e-3, name + ": blocks of 37 and of 64 samples, " + std::to_string (d)); }
        // Other rates give the same level.
        { const auto level = [&] (double rate) { Box b (id, rate); b.set ("machine", m).set ("mix", 100).settle(); dsp::Noise n (3); Signal x ((size_t) (2.0 * rate)); double low = 0; for (auto& v : x) { low += (1.0 - std::exp (-2.0 * dsp::kPi * 900.0 / rate)) * (n.next() * std::sqrt (rate / 48000.0) - low); v = (float) (0.2 * low); } const auto y = b.run (x); return rms (y.l, 1.0, 2.0, rate); }; const double d = level (96000.0) - level (48000.0), e = level (44100.0) - level (48000.0); check (std::abs (d) < 2.5 && std::abs (e) < 2.5, name + ": level at 96 and 44.1 kHz against 48, " + std::to_string (d) + ", " + std::to_string (e)); }
        // Mix at nothing is a wire.
        { Box b (id); b.set ("machine", m).set ("mix", 0).settle(); const auto y = b.run (play); if (! (std::strcmp (id, kSky) == 0 && m == 11)) check (rms (less (y.l, play)) < -140.0, name + ": Mix at 0"); }
        // Silence in, silence out.
        { Box b (id); b.set ("machine", m).settle(); const auto y = b.run (silence (1.0)); check (peak (y) < -200.0, name + ": hum without playing"); }
        // A knock that is over is over: what tailSeconds() says covers the way down to -60 dB.
        { Box b (id); b.set ("machine", m).set ("mix", 100).settle(); b.run (notes (1.0)); const double t = std::min (30.0, b.effect().tailSeconds()); const auto y = b.run (silence (t + 0.5)); check (rms (y.l, t, t + 0.5) < -85.0, name + ": sound after the tail that was announced, " + std::to_string (rms (y.l, t, t + 0.5))); }
        { Box b (id); b.set ("machine", m).set ("mix", 100); if (types[(size_t) m] == "Lo-Fi") b.set ("samplerate", 4); b.settle(); const auto y = b.run (play); Signal both (y.l.size()); for (size_t i = 0; i < both.size(); ++i) both[i] = y.l[i] + 0.5f * y.r[i]; sounds.push_back (both); }
        { Box b (id); b.set ("machine", m).settle(); b.run (hiss (1.0, 0.1)); const auto x = hiss (4.0, 0.1); double best = 1.0e9; for (int k = 0; k < 3; ++k) { const auto from = std::chrono::steady_clock::now(); b.run (x); best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count() / 4.0); } worst = std::max (worst, 100.0 * best); }
    }
    between (std::string (id) + ": load of its heaviest machine (" + loudest + "), percent of a core", worst, 0.0, 6.0);
    // No machine is another one with other values: the sounds are apart in time and in colour.
    double nearest = 99.0; std::string who; for (size_t a = 0; a < 12; ++a) for (size_t b = a + 1; b < 12; ++b) { double d = 0; int n = 0; for (double hz = 90.0; hz < 9000.0; hz *= 1.6) { dsp::Biquad p, q; p.bandpass (fs, hz, 2.0); q.bandpass (fs, hz, 2.0); Signal x (play.size()), y (play.size()); for (size_t i = 0; i < play.size(); ++i) { x[i] = (float) p.process (sounds[a][i]); y[i] = (float) q.process (sounds[b][i]); } for (double t = 0.0; t < 2.9; t += 0.1) { const double one = std::max (-90.0, rms (x, t, t + 0.1)), two = std::max (-90.0, rms (y, t, t + 0.1)); if (std::max (one, two) < -65.0) continue; d += std::abs (one - two); ++n; } } if (d / n < nearest) { nearest = d / n; who = types[a] + " and " + types[b]; } }
    between (std::string (id) + ": the two machines that are most alike, " + who + ", mean dB apart", nearest, 0.4, 60.0);

    // Every control does something on every machine that its name says, on whichever side it is.
    for (int m = 0; m < 12; ++m) for (size_t i = 1; i < params.size(); ++i)
    {
        const auto& p = params[i]; const auto open = p.name.find ('('); if (open != std::string::npos && p.name.find (types[(size_t) m], open) == std::string::npos) continue; const std::string what = p.id;
        // Shared by a few machines, as their notes say.
        if ((what == "size" && m > 2) || (what == "diffusion" && m != 0 && m != 6 && m != 9 && m != 10) || ((what == "ratio" || what == "lfodepth") && m != 7 && m != 8)) continue;
        const bool sky = std::strcmp (id, kSky) == 0; if (sky && m == 11 && (what == "hold" || what == "holdmode")) continue;       // Reflections keeps nothing
        if (what == "transport") continue;                                                                                          // the looper has a check of its own
        if (! sky && m >= 10 && what == "smear") continue;                                                                           // no smear on tape and buckets
        const auto x = joined (notes (2.0), silence (1.5)); Pair got[2]; for (int k = 0; k < 2; ++k)
        {
            Box b (id); b.set ("machine", m).set ("mix", 40); if (what == "latedecay" || what == "modspeed") b.set ("latelevel", 6); if (what == "ratio" || what == "location" || what == "wave" || what == "travel") b.set ("lfodepth", 9).set ("ratio", 11); if (what == "lofimix" || what == "samplerate" || what == "bitdepth") b.set ("samplerate", 5).set ("bitdepth", 4);
            const bool loops = what == "place" || what == "half" || what == "backward" || what == "looplevel"; if (what == "holdmode") b.set ("hold", 0); b.settle();
            if (loops) { b.effect().setParameter ((int) i, k ? p.max : p.min); b.set ("transport", 1); b.run (notes (1.0)); b.set ("transport", 2); got[k] = b.run (x); continue; }
            if (what == "hold" || what == "holdmode" || what == "trails") { b.effect().setParameter ((int) i, k ? p.max : p.min); if (what == "hold") b.set ("hold", 0); b.run (notes (1.0)); if (what == "hold" || what == "holdmode") b.set ("hold", what == "hold" ? k : 1); got[k] = b.run (x); continue; }
            b.effect().setParameter ((int) i, k ? p.max : p.min); b.settle(); got[k] = b.run (x);
        }
        const double moved = std::max (rms (less (got[0].l, got[1].l)), rms (less (got[0].r, got[1].r))) - rms (x); check (moved > -45.0, std::string (id) + " " + types[(size_t) m] + ": " + p.name + " moves the sound by " + std::to_string (moved) + " dB only");
    }
}

// Machines whose sound is made of other tones by nature are left out: shifted voices, moving singers, slices, pulses, poor converters.
void aliasing (const char* id, std::initializer_list<int> machines)
{
    for (const int m : machines)
    {
    // Harmonics above half the rate come back folded, at places that can be told beforehand. 1013 Hz, so that none of them falls on a harmonic.
    Box b (id); b.set ("machine", m).set ("mix", 100).set (std::strcmp (id, kSky) == 0 ? "mod" : "depth", 0).set (std::strcmp (id, kSky) == 0 ? "tone" : "speed", 0).settle(); const auto y = b.run (sine (1013.0, 0.25, 6.0)); const double one = tone (y.l, 1013.0, 3.0, 5.0); double worst = -200.0; for (int k = 24; k < 190; ++k) { const double hz = std::abs (std::remainder (k * 1013.0, fs)); if (std::abs (std::remainder (hz, 1013.0)) > 6.0) worst = std::max (worst, tone (y.l, hz, 3.0, 5.0) - one); } between (std::string (id) + " " + b.info().params[0].choices[(size_t) m] + ": what folds back from a tone of 1 kHz, dB", worst, -200.0, -60.0);
    }
}

void sky()
{
    const auto alone = [] (int m) { Box b (kSky); b.set ("machine", m).set ("mix", 100).set ("predelay", 0); return b; };
    // The tanks last as long as the dial says, in the middle of the range.
    const char* const tanks[] { "Room", "Hall", "Plate", "Spring", "Swell", "Bloom", "Cloud", "Chorale", "Shimmer" };
    for (int m = 0; m < 9; ++m) { auto b = alone (m); b.set ("decay", dialFor (m, 3.0)).set ("mod", 1).set ("amount", 0).set ("feedback", 0).set ("diffusion", 4).set ("rise", 0.08).settle(); auto x = hiss (1.5, 0.2, 11); dsp::Biquad f; f.bandpass (fs, 700.0, 1.0); for (float& v : x) v = (float) f.process (v); const auto y = b.run (joined (x, silence (5.0))); between (std::string ("BigSky ") + tanks[m] + ": decay with the dial at 3 s", decay (y.l, 1.65), 2.1, 3.9); }
    // The dial of a machine goes from end to end of what the manual prints for it, and the readout says so.
    { Box b (kSky); int says = -1; for (int i = 0; i < b.effect().numReadouts(); ++i) if (std::strcmp (b.effect().readoutName (i), "Decay, s") == 0) says = i; check (says >= 0, "BigSky: the time of Decay is a readout"); if (says >= 0) for (int m = 0; m < 12; ++m) for (int end = 0; end < 2; ++end) { b.set ("machine", m).set ("decay", 10.0 * end).settle(); const double v = b.effect().readout (says); check (std::abs (v / kTimes[m][end] - 1.0) < 1.0e-3, "BigSky " + b.info().params[0].choices[(size_t) m] + ": the end " + std::to_string (end) + " of Decay says " + std::to_string (v)); } }
    // And the sound does what the readout says, also near the ends: the tanks at a fifth and at four fifths of the dial, at 700 Hz.
    for (int m = 0; m < 9; ++m) for (double dial : { 2.0, 8.0 }) { const double t = kTimes[m][0] * std::pow (kTimes[m][1] / kTimes[m][0], 0.1 * dial); auto b = alone (m); b.set ("decay", dial).set ("mod", 1).set ("amount", 0).set ("feedback", 0).set ("diffusion", 4).set ("length", 1).set ("rise", 0.08).settle(); auto x = hiss (1.5, 0.2, 11); dsp::Biquad f; f.bandpass (fs, 700.0, 1.0); for (float& v : x) v = (float) f.process (v); const auto y = b.run (joined (x, silence (1.2 * t + 0.6))); between (std::string ("BigSky ") + tanks[m] + (dial < 5.0 ? ": decay low on the dial, against what it says" : ": decay high on the dial, against what it says"), decay (y.l, 1.65) / t, dial < 5.0 ? 0.6 : 0.65, dial < 5.0 ? 1.7 : 1.3); }
    // The last head of Magneto and the end of Nonlinear's burst, at both ends of the dial.
    for (int end = 0; end < 2; ++end) { const double t = kTimes[9][end]; auto b = alone (9); b.set ("decay", 10.0 * end).set ("heads", 0).set ("mod", 0).set ("diffusion", 0).set ("tone", 8).settle(); const auto y = b.run (joined (sine (900.0, 0.3, 0.01, 0.002), silence (2.0))); between (end == 0 ? "BigSky Magneto: the last head at the left end, ms" : "BigSky Magneto: the last head at the right end, ms", comes (y.l, 0.9 * t, 1.15 * t), 1000.0 * t - 12.0, 1000.0 * t + 8.0); }
    for (int end = 0; end < 2; ++end) { const double t = kTimes[10][end]; auto b = alone (10); b.set ("shape", 3).set ("decay", 10.0 * end).set ("diffusion", 0).set ("mod", 0).set ("tone", 10).settle(); auto x = silence (3.0); x[0] = 1.0f; const auto y = b.run (x); double top = 0; size_t first = 0, last = 0; for (float v : y.l) top = std::max (top, (double) std::abs (v)); for (size_t i = 0; i < y.l.size(); ++i) if (std::abs (y.l[i]) > 0.25 * top) { if (first == 0) first = i; last = i; } between (end == 0 ? "BigSky Nonlinear, Gate: length of the burst at the left end, ms" : "BigSky Nonlinear, Gate: length of the burst at the right end, ms", 1000.0 * (double) (last - first) / fs, 940.0 * t, 1020.0 * t + 1.0); }
    // Hall has a tank of its own: every band goes its own ways, so a click comes back as a cloud
    // without single echoes soon after the row of taps in front. And nothing is heard beside a steady tone.
    for (int size = 0; size < 2; ++size)
    {
        const std::string name = size == 0 ? "BigSky Hall, Concert" : "BigSky Hall, Arena"; auto b = alone (1); b.set ("size", size).set ("decay", dialFor (1, 3.0)).set ("mod", 0).settle(); auto x = silence (3.0); x[0] = 1.0f; const auto y = b.run (x);
        double full = 0.0; int count = 0; for (double t = size == 0 ? 0.12 : 0.22; t < 1.5; t += 0.06) { const auto i0 = (size_t) (t * fs); double p = 0; for (size_t i = i0; i < i0 + 960; ++i) p += (double) y.l[i] * y.l[i]; p = std::sqrt (p / 960.0); int over = 0; for (size_t i = i0; i < i0 + 960; ++i) over += std::abs (y.l[i]) > p; full += over / 960.0 / 0.3173; ++count; } between (name + ": echoes as dense as noise (1) from early on", full / count, 0.9, 1.15);
        double lr = 0, ll = 0, rr = 0; for (size_t i = (size_t) (0.25 * fs); i < y.l.size(); ++i) { lr += (double) y.l[i] * y.r[i]; ll += (double) y.l[i] * y.l[i]; rr += (double) y.r[i] * y.r[i]; } between (name + ": left and right have nothing in common", std::abs (lr) / std::sqrt (ll * rr), 0.0, 0.15);
        b.settle(); const auto z = b.run (sine (1013.0, 0.25, 9.0)); const double one = tone (z.l, 1013.0, 6.0, 8.5); double worst = -200.0; for (int k = -1; k < 12; ++k) if (k != 0) worst = std::max (worst, tone (z.l, std::abs (1013.0 + 750.0 * k), 6.0, 8.5) - one); between (name + ": ghosts of a steady tone, 750 Hz apart, dB", worst, -200.0, -58.0);
        for (double hz : { 250.0, 1000.0, 4000.0 }) { b.settle(); auto n = hiss (1.5, 0.2, 11); dsp::Biquad f, g; f.bandpass (fs, hz, 2.0); g.bandpass (fs, hz, 2.0); for (float& v : n) v = (float) g.process (f.process (v)); int band = 0; while (std::abs (std::atof (b.effect().readoutName (band) + 4) * (std::strstr (b.effect().readoutName (band), "kHz") ? 1000.0 : 1.0) - hz) > 1.0) ++band; const double says = b.effect().readout (band); between (name + ": decay at " + std::to_string ((int) hz) + " Hz against its readout", decay (b.run (joined (n, silence (5.0))).l, 1.65) / says, 0.75, 1.3); }
    }
    { auto b = alone (1); b.set ("predelay", 400).settle(); const auto y = b.run (joined (sine (900.0, 0.3, 0.01, 0.002), silence (1.0))); check (rms (y.l, 0.02, 0.395) < -120.0 && rms (y.l, 0.41, 0.6) > -70.0, "BigSky: Pre-Delay of 400 ms"); }
    { auto b = alone (4); b.set ("rise", 1.0).set ("decay", dialFor (4, 2.0)).settle(); const auto y = b.run (joined (sine (330.0, 0.2, 2.5), silence (0.5))); between ("BigSky Swell: from 0.15 to 1.4 s the reverb rises, dB", rms (y.l, 1.35, 1.45) - rms (y.l, 0.14, 0.18), 12.0, 80.0); }
    { Box b (kSky); b.set ("machine", 4).set ("swellmode", 1).set ("mix", 0).set ("rise", 1.0).settle(); const auto y = b.run (sine (330.0, 0.2, 1.5)); between ("BigSky Swell, dry: the dry sound rises, dB", rms (y.l, 1.2, 1.4) - rms (y.l, 0.10, 0.15), 10.0, 80.0); }
    { auto b = alone (8); b.set ("shimmermode", 0).set ("amount", 10).set ("mod", 0).set ("tone", 7).settle(); const auto band = [] (const Signal& x, double hz) { dsp::Biquad p, q; p.bandpass (fs, hz, 14.0); q.bandpass (fs, hz, 14.0); double s = 0; for (size_t i = 0; i < x.size(); ++i) { const double v = q.process (p.process (x[i])); if (i > (size_t) fs) s += v * v; } return s; }; double one = 0, two = 0, half = 0; for (double hz : { 353.0, 400.0, 431.0, 467.0, 509.0, 557.0 }) { b.settle(); const auto y = b.run (joined (sine (hz, 0.2, 2.5), silence (0.1))); Signal held (y.l.begin(), y.l.begin() + (int) (2.4 * fs)); one += band (held, hz); two += band (held, 2.0 * hz); half += band (held, 1.5 * hz); } between ("BigSky Shimmer: the octave over the note, dB", 10.0 * std::log10 (two / one), -9.0, 9.0); between ("BigSky Shimmer: the fifth between them stays away, dB", 10.0 * std::log10 (half / two), -200.0, -18.0); }
    { auto b = alone (8); b.set ("decay", 10).set ("shimmermode", 2).set ("amount", 10).set ("shift2", 21).set ("tone", 10).set ("lowend", 10).settle(); b.run (hiss (4.0, 0.3)); const auto y = b.run (silence (60.0)); between ("BigSky Shimmer with everything up: level after a minute against after a second, dB", rms (y.l, 58.0, 60.0) - rms (y.l, 1.0, 3.0), -200.0, 0.0); }
    { auto b = alone (9); b.set ("decay", dialFor (9, 1.0)).set ("heads", 1).set ("mod", 0).set ("diffusion", 0).set ("tone", 8).settle(); const auto y = b.run (joined (sine (900.0, 0.3, 0.01, 0.002), silence (1.5))); between ("BigSky Magneto: four even heads, the first one of 1 s, ms", comes (y.l, 0.1, 0.4), 240.0, 256.0); between ("BigSky Magneto: the last one, ms", comes (y.r, 0.85, 1.2), 985.0, 1006.0); between ("BigSky Magneto: the readout of the time", b.effect().readout (7), 0.98, 1.02); }
    { const auto shape = [&] (int s, double from, double to) { auto b = alone (10); constexpr double t = 0.4; b.set ("shape", s).set ("decay", dialFor (10, t)).set ("diffusion", 0).set ("mod", 0).settle(); double sum = 0; for (uint32_t k = 0; k < 4; ++k) sum += std::pow (10.0, 0.1 * rms (b.run (joined (hiss (0.01, 0.4, 5 + k), silence (1.5))).l, 0.01 + from * t, 0.01 + to * t)); return 10.0 * std::log10 (sum); };
      between ("BigSky Nonlinear, Reverse: the end over the beginning, dB", shape (1, 0.7, 0.9) - shape (1, 0.05, 0.25), 10.0, 60.0); between ("BigSky Nonlinear, Gate: the end over the beginning, dB", shape (3, 0.7, 0.9) - shape (3, 0.1, 0.3), -4.0, 4.0); between ("BigSky Nonlinear, Gate: what is left behind the gate, dB", shape (3, 1.3, 1.6) - shape (3, 0.7, 0.9), -300.0, -50.0); between ("BigSky Nonlinear, Gauss: the middle over the ends, dB", shape (4, 0.4, 0.6) - shape (4, 0.0, 0.12), 12.0, 90.0); between ("BigSky Nonlinear, Bounce: the middle under the ends, dB", shape (5, 0.44, 0.56) - shape (5, 0.02, 0.2), -40.0, -5.0); }
    // Pre-Delay is feedback here: none, a few rounds, and nearly for ever at the right stop. It may grow with a long loud noise, but not without end.
    { const auto falls = [&] (double pre) { auto b = alone (10); b.set ("shape", 3).set ("decay", dialFor (10, 0.4)).set ("mod", 0).set ("predelay", pre).settle(); const auto y = b.run (joined (hiss (0.3, 0.2), silence (12.0))); return rms (y.l, 10.0, 12.0) - rms (y.l, 0.7, 1.5); };
      between ("BigSky Nonlinear, feedback at the end: 10 s later, dB", falls (1500.0), -14.0, -1.0); between ("BigSky Nonlinear, feedback half way: 10 s later, dB", falls (750.0), -300.0, -60.0);
      auto b = alone (10); b.set ("decay", dialFor (10, 0.4)).set ("predelay", 1500).settle(); const auto y = b.run (joined (hiss (12.0, 0.4), silence (2.0))); double top = 0; for (const float v : y.l) top = std::max (top, (double) std::abs (v)); between ("BigSky Nonlinear, feedback at the end under noise: highest peak", top, 0.2, 12.0); }
    { Box b (kSky); b.set ("machine", 11).set ("mix", 0).set ("locationx", -50).settle(); const auto y = b.run (sine (330.0, 0.2, 0.5)); between ("BigSky Reflections: the dry sound at the left, dB", rms (y.l, 0.1) - rms (y.r, 0.1), 10.0, 40.0); }
    { const auto size = [&] (double d) { auto b = alone (11); b.set ("decay", d).set ("tone", 8).settle(); return decay (b.run (joined (hiss (0.6, 0.2), silence (1.0))).l, 0.6); }; between ("BigSky Reflections: 60 dB in a room of 100 sq ft, s", size (0.0), 0.118, 0.150); between ("BigSky Reflections: 60 dB in a room of 1000 sq ft, s", size (10.0), 0.36, 0.44); }
    // Hold.
    for (int m = 0; m < 10; ++m) { auto b = alone (m); b.set ("decay", m < 9 ? dialFor (m, 4.0) : 5.0).set ("mod", 0).set ("predelay", m == 9 ? 400 : 0).settle(); b.run (notes (2.0)); b.set ("hold", 1); const auto y = b.run (silence (22.0)); const double lost = rms (y.l, 19.0, 21.0) - rms (y.l, 1.0, 3.0); if (std::abs (lost) > 3.0) { ++failures; std::printf ("FAIL  "); } else std::printf ("ok    "); std::printf ("BigSky Hold on %s: 18 s later %.1f dB\n", b.info().params[0].choices[(size_t) m].c_str(), lost); }
    { auto b = alone (6); b.set ("holdmode", 1).settle(); b.run (notes (1.0)); b.set ("hold", 1); b.run (silence (0.5)); const double before = rms (b.run (silence (1.5)).l), after = (b.run (hiss (1.0, 0.3)), rms (b.run (silence (1.5)).l)); between ("BigSky Freeze: new notes change what is held by, dB", after - before, -1.5, 1.5); }
    // A bass: the dry sound keeps its low B, and the room under it does not grow without end.
    { Box b (kSky); b.settle(); const auto x = sine (30.87, 0.3, 4.0); const auto y = b.run (x); between ("BigSky as it comes: low B, dB against the dry one", rms (y.l, 2.0, 3.8) - rms (x, 2.0, 3.8), -5.0, 5.0); }
}

void tower()
{
    const auto alone = [] (int m) { Box b (kTower); b.set ("machine", m).set ("mix", 100).set ("depth", 0).set ("speed", 0).set ("grit", m == 10 ? 1.7 : 0).set ("filter", m == 11 ? 5 : 0); return b; };
    const auto knock = joined (sine (800.0, 0.3, 0.012, 0.004), silence (2.5)); const char* const names[] { "Digital", "Dual", "Pattern", "Reverse", "Ice", "Duck", "Swell", "Trem", "Filter", "Lo-Fi", "dTape", "dBucket" };
    for (int m : { 0, 1, 5, 7, 8, 9, 10, 11 }) { auto b = alone (m); b.set ("time", 300).set ("repeats", 5).set ("lfodepth", 0).set ("config", 0).set ("range", 1).set ("mix2", m == 1 ? 0.01 : 0).settle(); const auto y = b.run (knock); between (std::string ("TimeLine ") + names[m] + ": the first echo of 300 ms", comes (y.l, 0.1, 0.45), 296.0, 306.0); between (std::string ("TimeLine ") + names[m] + ": the second", comes (y.l, 0.5, 0.75), 594.0, 610.0); }
    { auto b = alone (11); b.set ("time", 2000).set ("range", 0).settle(); between ("TimeLine dBucket, one chip: the longest time, ms", comes (b.run (knock).l, 0.1, 1.2), 394.0, 408.0); auto c = alone (11); c.set ("time", 2000).set ("range", 1).settle(); between ("TimeLine dBucket, two chips", comes (c.run (knock).l, 0.1, 1.2), 794.0, 808.0); }
    { auto b = alone (10); b.set ("time", 2500).set ("tapespeed", 1).settle(); between ("TimeLine dTape, fast: the longest time, ms", comes (b.run (knock).l, 0.1, 2.4), 1245.0, 1258.0); }
    // Filter of nine machines (manual, page 4): flat at the left stop, an analog delay's curve at noon, darkest between 12 and 2 o'clock, then
    // the bass goes and the top returns, a tape's curve at the right stop. One echo, Grit at nothing. A clock face: 12 is 0.5 of the way, 2 is 0.7.
    for (int m : { 0, 1, 2, 3, 4, 5, 6, 7, 9 })
    {
        const auto curve = [&] (double filter) { std::array<double, 5> g {}; constexpr double hz[5] { 60.0, 250.0, 1000.0, 2000.0, 4000.0 }; for (size_t k = 0; k < 5; ++k) { auto b = alone (m); b.set ("time", 100).set ("repeats", 0).set ("filter", filter).set ("lfodepth", 0).set ("sensitivity", 0).set ("samplerate", 20).set ("bitdepth", 20).set ("blend", 0).set ("rise", 0.1).set ("config", 0).set ("mix2", 0.01).settle(); g[k] = rms (b.run (sine (hz[k], 0.1, 1.6)).l, 0.8, 1.5); } return g; };
        const auto wire = curve (0.0); const auto at = [&] (double filter) { auto g = curve (filter); for (size_t k = 0; k < 5; ++k) g[k] -= wire[k]; return g; }; const auto quarter = at (2.5), noon = at (5.0), one = at (6.0), two = at (7.0), four = at (8.5), end = at (10.0); const std::string name = std::string ("TimeLine ") + names[m];
        check (std::abs (wire[4] - wire[1] - (m == 0 ? 1.4 : m == 2 ? 2.8 : 0.0)) < 0.4, name + ": Filter at the left stop is flat, " + std::to_string (wire[4] - wire[1])); check (quarter[4] > noon[4] + 4.0 && quarter[4] < -0.5, name + ": darker from the left stop on");
        check (noon[4] < -7.0 && noon[4] > -16.0 && noon[2] > -2.0 && noon[0] > -1.0, name + ": an analog delay's curve at noon, " + std::to_string (noon[4])); check (one[4] < noon[4] - 4.0 && one[4] < two[4] && two[4] < noon[4], name + ": darkest between 12 and 2 o'clock");
        check (four[0] < two[0] - 3.0 && end[0] < four[0] - 3.0 && end[0] < -10.0 && end[1] > -3.0, name + ": then the bass goes, " + std::to_string (end[0])); check (four[4] > two[4] + 5.0 && end[4] > four[4] + 3.0 && end[4] < -0.5 && end[4] > -6.0, name + ": and the top returns, as from a tape, " + std::to_string (end[4]));
        if (m == 0) std::printf ("      Filter on Digital, 4 kHz: 9 o'clock %.1f, noon %.1f, 1 o'clock %.1f, 2 o'clock %.1f, right stop %.1f dB; 60 Hz there %.1f dB\n", quarter[4], noon[4], one[4], two[4], end[4], end[0]);
    }
    // The 27 ratios of Dual (page 9): the list, and that the second delay keeps to it.
    { const std::vector<std::string> printed { "1:8", "1:7", "1:6", "1:5", "1:4", "1:3", "2:5", "1:2", "2:3", "3:4", "4:5", "5:6", "7:8", "1:1", "5:4", "4:3", "3:2", "5:3", "2:1", "5:2", "3:1", "7:2", "4:1", "5:1", "6:1", "7:1", "8:1" }; Box b (kTower); for (const auto& p : b.info().params) if (p.id == "time2") { check (p.choices == printed, "TimeLine Dual: the 27 ratios of the manual"); check (p.choices[(size_t) p.def] == "3:4", "TimeLine Dual: comes with 3:4"); }
      for (size_t k = 0; k < printed.size(); ++k) { const double ratio = std::atof (printed[k].c_str()) / std::atof (printed[k].c_str() + 2), first = 280.0; auto d = alone (1); d.set ("time", first).set ("time2", (double) k).set ("config", 1).set ("repeats", 0).set ("mix2", 100).settle(); const double want = first * ratio, got = comes (d.run (knock).r, std::max (0.005, 0.0007 * want), 0.0013 * want + 0.01); check (std::abs (got - want) < 7.0, "TimeLine Dual " + printed[k] + ": the second delay comes after " + std::to_string (got) + " ms, not " + std::to_string (want)); } }
    // The 30 intervals of Ice (page 12), each measured on a tone.
    { const std::vector<std::string> printed { "Octave down", "Major 7th down", "Minor 7th down", "Major 6th down", "Minor 6th down", "5th down", "Tritone down", "4th down", "Major 3rd down", "Minor 3rd down", "Major 2nd down", "Minor 2nd down", "-50 cents", "-25 cents", "+25 cents", "+50 cents", "Minor 2nd", "Major 2nd", "Minor 3rd", "Major 3rd", "4th", "Tritone", "5th", "Minor 6th", "Major 6th", "Minor 7th", "Major 7th", "Octave", "Octave + 5th", "2 Octaves" };
      constexpr double semis[30] { -12, -11, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1, -0.5, -0.25, 0.25, 0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 19, 24 }; Box b (kTower); for (const auto& p : b.info().params) if (p.id == "interval") { check (p.choices == printed, "TimeLine Ice: the 30 intervals of the manual"); check (p.choices[(size_t) p.def] == "Octave", "TimeLine Ice: comes with the octave"); }
      // One long slice, so that the pitch can be read between two cuts: it is counted from where a tone correlates best.
      for (int k = 0; k < 30; ++k) { auto d = alone (4); d.set ("time", 1600).set ("slice", 2).set ("blend", 10).set ("repeats", 0).set ("interval", k).settle(); const auto y = d.run (sine (600.0, 0.2, 4.0)); double best = -200.0, where = 0.0; const double want = 600.0 * std::exp2 (semis[k] / 12.0); for (double cents = -120.0; cents <= 120.0; cents += 2.5) { const double v = tone (y.l, want * std::exp2 (cents / 1200.0), 2.62, 2.94); if (v > best) { best = v; where = cents; } } check (std::abs (where) <= 7.5, "TimeLine Ice " + printed[(size_t) k] + ": off by " + std::to_string (where) + " cents"); } }
    // One chip at 400 ms runs at 5.1 kHz: what lies above half of that folds. Two chips do not at the same time.
    { const auto folds = [&] (int range) { auto b = alone (11); b.set ("time", 400).set ("range", range).set ("repeats", 0).settle(); const auto y = b.run (sine (3000.0, 0.2, 2.0)); return tone (y.l, 2120.0, 1.0, 1.9) - tone (y.l, 3000.0, 1.0, 1.9); }; between ("TimeLine dBucket: 3 kHz comes back as 2.12 kHz with one chip, dB", folds (0), -12.0, 12.0); between ("TimeLine dBucket: with two chips, dB", folds (1), -200.0, -40.0); }
    { auto b = alone (3); b.set ("time", 500).set ("repeats", 0).settle(); Signal x = silence (3.0); const auto n = sine (700.0, 0.3, 0.02, 0.005); for (size_t i = 0; i < n.size(); ++i) { x[(size_t) (0.5 * fs) + i] = n[i]; x[(size_t) (0.6 * fs) + i] = 2.0f * n[i]; } const auto y = b.run (x); const double first = comes (y.l, 1.0, 1.44), second = comes (y.l, 1.445, 1.6); between ("TimeLine Reverse: the last note of a phrase of 0.5 s comes first, ms", first, 1370.0, 1410.0); between ("TimeLine Reverse: and its first one last, ms", second, 1470.0, 1510.0); }
    { auto b = alone (4); b.set ("time", 400).set ("blend", 10).set ("repeats", 0).set ("interval", 25).settle(); const auto y = b.run (sine (400.0, 0.2, 2.5)); between ("TimeLine Ice: 800 Hz over 400 Hz, dB", tone (y.l, 800.0, 1.0, 2.4) - tone (y.l, 400.0, 1.0, 2.4), 15.0, 120.0); }
    { auto b = alone (5); b.set ("time", 300).set ("sensitivity", 6).set ("release", 0.2).settle(); const auto y = b.run (joined (sine (500.0, 0.3, 2.0), silence (1.0))); (void) y; auto c = alone (5); c.set ("time", 300).set ("sensitivity", 6).settle(); c.run (sine (500.0, 0.3, 1.5)); between ("TimeLine Duck: gain reduction while a note rings, dB", c.effect().readout (0), 10.0, 42.0); c.run (silence (2.0)); between ("TimeLine Duck: and after it", c.effect().readout (0), 0.0, 0.2); }
    { const auto level = [&] (int on) { auto b = alone (0); b.set ("time", 200).set ("repeats", 8).set ("dynamics", on).settle(); return rms (b.run (knock).l, 1.6, 2.2); }; between ("TimeLine Repeat Dynamics: the eighth echo is quieter by, dB", level (0) - level (1), 10.0, 300.0); }
    { auto b = alone (6); b.set ("time", 100).set ("rise", 1.0).set ("repeats", 0).settle(); const auto y = b.run (sine (330.0, 0.2, 2.0)); between ("TimeLine Swell: from 0.2 to 1.5 s the echo rises, dB", rms (y.l, 1.45, 1.55) - rms (y.l, 0.18, 0.22), 8.0, 80.0); }
    { auto b = alone (7); b.set ("time", 500).set ("ratio", 12).set ("wave", 1).set ("lfodepth", 10).set ("repeats", 0).settle(); const auto y = b.run (sine (500.0, 0.2, 3.0)); double top = -200, low = 200; for (double t = 1.0; t < 2.9; t += 0.02) { const double v = rms (y.l, t, t + 0.02); top = std::max (top, v); low = std::min (low, v); } between ("TimeLine Trem, square, full depth: from loud to soft, dB", top - low, 30.0, 300.0); }
    { const auto noise = [&] (int bits) { auto b = alone (9); b.set ("samplerate", 20).set ("bitdepth", bits).set ("repeats", 0).set ("time", 100).settle(); const auto y = b.run (sine (997.0, 0.5, 1.5)); Signal rest = y.l; const double one = tone (rest, 997.0, 0.5, 1.4); return 20.0 * std::log10 (std::sqrt (std::max (1.0e-20, std::pow (10.0, 0.1 * rms (y.l, 0.5, 1.4)) - 0.5 * std::pow (10.0, 0.1 * one)))) - one; }; between ("TimeLine Lo-Fi: noise and distortion of 4 bits, dB", noise (0), -26.0, -14.0); between ("TimeLine Lo-Fi: of 8 bits, dB", noise (8), -52.0, -38.0); }
    // The loops stay where they are at the end of the dial, and Infinite Repeats loses nothing.
    for (int m = 0; m < 12; ++m) { auto b = alone (m); b.set ("time", 350).set ("repeats", 5).set ("lfodepth", 0).set ("sensitivity", 0).settle(); b.run (notes (2.0)); b.set ("hold", 1); const auto y = b.run (silence (22.0)); const double lost = rms (y.l, 18.0, 21.0) - rms (y.l, 1.0, 4.0); const bool good = std::abs (lost) < (m >= 10 ? 9.0 : 1.5); if (! good) ++failures; std::printf ("%s  TimeLine, Infinite Repeats on %s: 17 s later %.1f dB\n", good ? "ok  " : "FAIL", names[m], lost); }
    for (int m = 0; m < 12; ++m) { Box b (kTower); b.set ("machine", m).set ("mix", 100).set ("repeats", 10).set ("grit", 10).settle(); b.run (hiss (10.0, 0.5)); const auto y = b.run (silence (10.0)); check (peak (y) < 5.0, std::string ("TimeLine ") + names[m] + ": Repeats and Grit at the end, " + std::to_string (peak (y))); }
    // The looper: a second of notes comes round again, twice as low at half speed, and backwards.
    { Box b (kTower); b.set ("mix", 0).settle(); const auto one = joined (sine (440.0, 0.2, 0.5), silence (0.5)); b.set ("transport", 1); b.run (one); b.set ("transport", 2); const auto y = b.run (silence (2.0)); check (tone (y.l, 440.0, 0.05, 0.45) > -20.0 && rms (y.l, 0.6, 0.95) < -80.0 && tone (y.l, 440.0, 1.05, 1.45) > -20.0, "TimeLine looper: what was recorded comes round");
      b.set ("half", 1); const auto h = b.run (silence (2.0)); check (tone (h.l, 220.0, 0.1, 0.9) > -20.0, "TimeLine looper: an octave down at half speed"); b.set ("transport", 0); b.run (silence (0.5)); check (peak (b.run (silence (0.5))) < -100.0, "TimeLine looper: Stop"); }
    // A bass: the digital machines keep the low B, tape and buckets nearly so.
    for (int m : { 0, 2, 10, 11 }) { auto b = alone (m); b.set ("time", 300).set ("repeats", 0).set ("pattern", 0).settle(); const double low = rms (b.run (sine (30.87, 0.1, 3.0)).l, 1.5, 2.8); auto c = alone (m); c.set ("time", 300).set ("repeats", 0).settle(); const double mid = rms (c.run (sine (247.0, 0.1, 3.0)).l, 1.5, 2.8); if (m != 2) between (std::string ("TimeLine ") + names[m] + ": low B against the B three octaves above, dB", low - mid, m >= 10 ? -2.0 : -0.3, 3.5); }
}

// The parts that the whole pedals replace: they are still known, stand behind the whole one in the table that keeps them out of the lists, and
// a rig that has them sounds as it did. The figures were taken from the two blocks as they stood before the pedals came: the
// level of a phrase in octaves, dBFS, left and right, at the defaults and with every dial at a quarter and at three quarters.
void before()
{
    struct Old { const char* id; const char* whole; double level[3][12]; };
    static const Old kOld[] {
        { "reverb.cumulus", "reverb.weather-map", { { -31.92, -30.70, -34.75, -38.96, -44.73, -51.85, -32.80, -32.03, -35.18, -39.25, -44.95, -52.13 },
            { -77.26, -76.41, -80.17, -84.12, -89.87, -97.03, -77.34, -76.29, -80.00, -84.07, -89.77, -96.94 },
            { -44.18, -44.07, -47.65, -52.09, -57.75, -64.87, -44.44, -44.03, -47.85, -52.34, -58.04, -65.14 } } },
        { "delay.frost", "delay.clock-tower", { { -33.86, -32.33, -34.83, -38.61, -43.57, -49.72, -33.85, -32.31, -34.80, -38.68, -43.59, -49.73 },
            { -49.81, -47.47, -51.21, -55.60, -61.49, -68.58, -50.11, -48.33, -51.71, -55.88, -61.72, -68.86 },
            { -33.94, -29.79, -29.32, -31.94, -35.87, -41.03, -33.98, -29.83, -29.43, -31.99, -35.91, -41.03 } } },
    };
    for (const auto& o : kOld)
    {
        const auto* d = registry().find (o.id); check (d != nullptr, std::string (o.id) + " is still known"); if (d == nullptr) continue; check (replacedBy (o.id) == o.whole, std::string (o.id) + " gives way to " + o.whole); double worst = 0.0;
        for (int set = 0; set < 3; ++set)
        {
            Box b (o.id); if (set > 0) for (size_t i = 0; i < d->info.params.size(); ++i) { const auto& p = d->info.params[i]; double v = p.min + (p.max - p.min) * std::pow (set == 1 ? 0.25 : 0.75, 1.0 / p.skew); if (p.unit == Unit::choice || p.unit == Unit::onOff) v = std::floor (v); b.set (p.id.c_str(), v); } b.settle(); const auto y = b.run (joined (notes (3.0), silence (1.0)));
            for (int k = 0; k < 12; ++k) { const auto& s = k < 6 ? y.l : y.r; dsp::Biquad f; f.bandpass (fs, 125.0 * std::exp2 (k % 6), 1.4); Signal z (s.size()); for (size_t i = 0; i < s.size(); ++i) z[i] = (float) f.process (s[i]); const double v = rms (z); worst = std::max (worst, std::abs (v - o.level[set][k])); }
        }
        between (std::string (o.id) + " sounds as before, most dB apart", worst, 0.0, 0.06);
    }
}
} // namespace

int main()
{
    everyMachine (kSky, "Spring"); aliasing (kSky, { 0, 1, 2, 3, 4, 5, 6, 9, 10, 11 }); sky();
    everyMachine (kTower, "Reverse"); aliasing (kTower, { 0, 1, 2, 5, 6, 10, 11 }); tower();
    before();
    std::printf (failures == 0 ? "all good\n" : "%d failed\n", failures); return failures == 0 ? 0 : 1;
}
