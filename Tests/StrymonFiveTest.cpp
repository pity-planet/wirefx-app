// The five whole pedals of Source/dsp/effects/strymon: Tide and Tank (Flint), Twelve Winds (Mobius), Four Weirs (Riverside), Two Suns
// (Sunset), Three and a Room (Iridium). What their manuals say has to hold, every control has to do something where it belongs, nothing
// may be louder than it ought to be or keep sounding.
//
//   StrymonFiveTest            checks, prints a line for each figure
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Dsp.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace mr;

namespace
{
constexpr double fs = 48000.0; using Signal = std::vector<float>; struct Two { Signal l, r; }; int failures = 0;
void check (bool good, const std::string& what) { if (! good) { ++failures; std::printf ("FAIL  %s\n", what.c_str()); } }
void between (const std::string& what, double v, double lo, double hi) { const bool good = v >= lo && v <= hi; if (! good) ++failures; std::printf ("%s  %s: %.3g (%.3g to %.3g)\n", good ? "ok  " : "FAIL", what.c_str(), v, lo, hi); }
const Registry& registry() { static const Registry* const r = [] { auto* all = new Registry; registerAll (*all); return all; }(); return *r; }

class Box
{
public:
    explicit Box (const std::string& id, double rate = fs, int block = 64) : def_ (registry().find (id)), block_ (block) { if (def_ == nullptr) { std::printf ("FAIL  no %s\n", id.c_str()); std::exit (1); } e_ = def_->create(); e_->prepare (rate, block); int i = 0; for (const auto& p : def_->info.params) e_->setParameter (i++, p.def); e_->reset(); }
    Box& set (const std::string& id, double v) { for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) { e_->setParameter ((int) i, (float) v); return *this; } check (false, "no control " + id); return *this; }
    Box& settle() { e_->reset(); return *this; }
    Two run (const Signal& l, const Signal& r) { Two y { l, r }; for (size_t i = 0; i < l.size(); i += (size_t) block_) { Block b; b.left = y.l.data() + i; b.right = y.r.data() + i; b.numSamples = (int) std::min ((size_t) block_, l.size() - i); b.transport.bpm = 120.0; e_->process (b); } return y; }
    Two run (const Signal& x) { return run (x, x); }
    const EffectInfo& info() const { return def_->info; } Effect& effect() { return *e_; }
private:
    const EffectDef* def_; std::unique_ptr<Effect> e_; int block_;
};
double rms (const Signal& x, double from = 0.0, double to = 1.0e9) { const auto a = (size_t) (from * fs), b = std::min (x.size(), (size_t) (to * fs)); double s = 1.0e-30; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10.0 * std::log10 (s / (double) std::max<size_t> (1, b - a)); }
double peak (const Two& y) { double p = 1.0e-12; for (const auto* s : { &y.l, &y.r }) for (float v : *s) { if (! std::isfinite (v)) return 1.0e9; p = std::max (p, (double) std::abs (v)); } return 20.0 * std::log10 (p); }
Signal silence (double s) { return Signal ((size_t) (s * fs), 0.0f); }
Signal sine (double hz, double amp, double s) { Signal x ((size_t) (s * fs)); const double n = (double) x.size(); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (2.0 * dsp::kPi * hz * (double) i / fs) * std::min ({ 1.0, (double) i / 480.0, (n - (double) i) / 480.0 })); return x; }
Signal hiss (double s, double amp, uint32_t seed = 7) { dsp::Noise n (seed); Signal x ((size_t) (s * fs)); for (auto& v : x) v = (float) (amp * n.next()); return x; }
Signal joined (Signal a, const Signal& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
Signal notes (double seconds, double base = 130.8) { Signal x ((size_t) (seconds * fs), 0.0f); const double st[5] { 0, 7, 12, 3, 10 }; for (int n = 0; n * 0.4 < seconds - 0.4; ++n) { const double f = base * std::exp2 (st[n % 5] / 12.0); for (int k = 1; k < 13; ++k) for (size_t i = 0; i < (size_t) (0.39 * fs); ++i) { const double t = (double) i / fs; x[(size_t) (n * 0.4 * fs) + i] += (float) (0.12 / k * std::exp (-t * (3.0 + k)) * std::min (1.0, t / 0.002) * std::sin (2.0 * dsp::kPi * f * k * t)); } } return x; }
double tone (const Signal& x, double hz, double from, double to) { const auto a = (size_t) (from * fs), n = std::min (x.size(), (size_t) (to * fs)) - a; double c = 0, s = 0, all = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.42 - 0.5 * std::cos (2.0 * dsp::kPi * (double) i / (double) n) + 0.08 * std::cos (4.0 * dsp::kPi * (double) i / (double) n), p = 2.0 * dsp::kPi * hz * (double) i / fs; c += w * x[a + i] * std::cos (p); s += w * x[a + i] * std::sin (p); all += w; } return 20.0 * std::log10 (2.0 * std::hypot (c, s) / all + 1.0e-12); }
Signal less (const Signal& a, const Signal& b) { Signal d (std::min (a.size(), b.size())); for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i]; return d; }
double decay (const Signal& y, double from) { const double top = rms (y, from, from + 0.05); double a = -1, b = -1; for (double t = from; t + 0.05 < (double) y.size() / fs; t += 0.01) { const double v = rms (y, t, t + 0.05) - top; if (a < 0 && v < -5) a = t; if (v < -30) { b = t; break; } } return a < 0 || b < 0 ? 99.0 : (b - a) * 60.0 / 25.0; }

const char* const kFlint = "modulation.tide-and-tank"; const char* const kMobius = "modulation.twelve-winds"; const char* const kRiver = "drive.four-weirs"; const char* const kSunset = "drive.two-suns"; const char* const kIridium = "amp.three-and-room";

// What holds for all of them, whatever stands in front of it: `with` says which type plays.
using With = std::vector<std::pair<std::string, double>>;
void common (const std::string& id, const With& with, double most, double noisy)
{
    std::string name = id; for (const auto& [k, v] : with) name += " " + k + "=" + std::to_string ((int) v); const auto make = [&] (int block = 64) { Box b (id, fs, block); for (const auto& [k, v] : with) b.set (k, v); b.settle(); return b; };
    for (int end = 0; end < 2; ++end) { Box b (id); int i = 0; for (const auto& p : b.info().params) b.effect().setParameter (i++, end ? p.max : p.min); for (const auto& [k, v] : with) b.set (k, v); b.settle(); check (peak (b.run (hiss (2.0, 0.9))) < noisy, name + ": loud noise at the ends of the dials"); }
    { Box b = make(); check (peak (b.run (silence (0.6))) < -200.0, name + ": sounds without being played"); }
    { Box a = make (64), b = make (16); const auto x = notes (1.6); const auto p = a.run (x), q = b.run (x); check (p.l == q.l && p.r == q.r, name + ": other bits in blocks of 16"); }
    { Box b = make(); b.run (notes (1.0)); const double t = std::min (20.0, b.effect().tailSeconds()); const auto y = b.run (silence (t + 0.3)); check (rms (y.l, t, t + 0.3) < -70.0, name + ": sound after the tail that was announced"); }
    { Box b = make(); b.run (hiss (0.5, 0.1)); const auto x = notes (3.0); double best = 1e9; for (int k = 0; k < 3; ++k) { const auto from = std::chrono::steady_clock::now(); b.run (x); best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count() / 3.0); } between (name + ": percent of a core", 100.0 * best, 0.0, most); }
}
// Every control that `belongs` moves the sound, from one end of its travel to the other or from choice to choice (Bit Depth up to 16: more is below hearing).
void moves (const std::string& id, const With& with, const std::vector<std::string>& belongs, const Signal& x)
{
    Box probe (id); const auto& ps = probe.info().params; for (const auto& c : belongs) for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == c)
    {
        const int last = ps[i].choices.empty() ? 1 : c == "bits" ? 16 : (int) ps[i].choices.size() - 1; Two before; for (int v = 0; v <= last; ++v)
        {
            Box b (id); for (const auto& [k, w] : with) b.set (k, w); b.effect().setParameter ((int) i, ps[i].choices.empty() ? (v ? ps[i].max : ps[i].min) : (float) v); b.settle(); auto y = b.run (x);
            if (v > 0) { const double d = std::max (rms (less (y.l, before.l)), rms (less (y.r, before.r))) - rms (x); check (d > (ps[i].choices.size() > 12 ? -75.0 : -46.0), id + ": " + ps[i].name + " moves the sound by " + std::to_string (d) + " dB only, at " + std::to_string (v)); } before = std::move (y);
        }
    }
}

void flint()
{
    for (int k = 0; k < 3; ++k) common (kFlint, { { "tremolo", (double) k }, { "reverb", (double) k }, { "intensity", 8.0 } }, 6.0, 14.0); const auto x = joined (notes (2.4), silence (0.8));
    moves (kFlint, {}, { "tremolo", "intensity", "speed", "reverb", "mix", "decay", "color", "tremon", "verbon", "tremboost", "verbboost", "order", "predelay", "input" }, x);
    { Box a (kFlint), b (kFlint); a.set ("spill", 0).settle(); b.set ("spill", 1).settle(); check (b.effect().tailSeconds() > 3.0 * a.effect().tailSeconds(), "Spillover lets the reverb ring on"); }
    // Mix: no reverb at its left stop, half and half at three o'clock, no dry sound at its right one. Both boosts reach 3 dB.
    const auto plain = [&] (double mix) { Box b (kFlint); b.set ("tremon", 0).set ("mix", mix).set ("predelay", 120).settle(); Signal k = silence (0.1); k[10] = 1.0f; return (double) b.run (k).l[10]; }; between ("Flint, dry share at Mix 0", plain (0), 0.999, 1.001); between ("Flint, dry share at three o'clock", plain (10.0 * 5.0 / 6.0), 0.98, 1.02); between ("Flint, dry share at Mix 10", plain (10), -1e-4, 1e-4);
    { const auto at = [&] (double g) { Box b (kFlint); b.set ("verbon", 0).set ("tremboost", g).settle(); return rms (b.run (x).l); }; between ("Flint, Tremolo Boost up", at (3) - at (0), 2.95, 3.05); between ("Flint, Tremolo Cut", at (-3) - at (0), -3.05, -2.95); }
    // The three tremolos: Harmonic trades lows against highs, Tube goes to nothing and back, Photo is up for more than half of the turn.
    const auto course = [&] (int type, double hz) { Box b (kFlint); b.set ("verbon", 0).set ("tremolo", type).set ("intensity", 10).set ("speed", 2.0).settle(); const auto y = b.run (sine (hz, 0.1, 2.0)); std::vector<double> v; for (int i = 0; i < 20; ++i) v.push_back (rms (y.l, 0.5 + i * 0.025, 0.525 + i * 0.025)); return v; };
    { const auto lo = course (0, 110.0), hi = course (0, 4000.0); double same = 0, a = 0, b = 0, ml = 0, mh = 0; for (size_t i = 0; i < 20; ++i) { ml += lo[i] / 20; mh += hi[i] / 20; } for (size_t i = 0; i < 20; ++i) { same += (lo[i] - ml) * (hi[i] - mh); a += (lo[i] - ml) * (lo[i] - ml); b += (hi[i] - mh) * (hi[i] - mh); } between ("Harmonic: lows and highs go together (1) or against each other (-1)", same / std::sqrt (a * b), -1.0, -0.6); }
    { const auto v = course (1, 440.0); between ("Tube at full Intensity, from loudest to softest, dB", *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end()), 20.0, 60.0); }
    { const auto v = course (2, 440.0); const double top = *std::max_element (v.begin(), v.end()), low = *std::min_element (v.begin(), v.end()); between ("Photo at full Intensity, depth in dB", top - low, 10.0, 30.0); between ("Photo: share of the turn in the upper half", std::count_if (v.begin(), v.end(), [&] (double d) { return d > 0.5 * (top + low); }) / 20.0, 0.45, 0.85); }
    // '70s and '80s hardly end at the right stop; the spring does. The spring lets nothing through above the limit of its wire.
    for (int k = 0; k < 3; ++k) { Box b (kFlint); b.set ("tremon", 0).set ("mix", 10).set ("reverb", k).set ("decay", 10).set ("color", 10).settle(); const auto y = b.run (joined (hiss (1.0, 0.2), silence (6.0))); if (k == 0) between ("'60s, seconds at the end of Decay", decay (y.l, 1.02), 1.5, 5.0); else between (std::string (k == 1 ? "'70s" : "'80s") + ", dB lost from 2 to 6 s at the end of Decay", rms (y.l, 2, 2.5) - rms (y.l, 6, 6.5), -1.0, 6.0); }
}

void mobius()
{
    for (int m = 0; m < 12; ++m) common (kMobius, { { "machine", (double) m } }, 6.0, 21.0); const auto x = joined (notes (2.4), silence (0.6)); const With slow {};
    const std::vector<std::vector<std::string>> own { { "chorusmode", "chorusmix", "chorustone" }, { "flangermode", "regen", "manual", "flangermix" }, { "horn", "preamp", "pace", "cabside" }, { "vibeshape", "vibelow", "viberoom", "vibemode" }, { "phasermode", "phaserregen", "phasershape", "phaserroom", "phaserspread" }, { "filtermode", "filtershape", "filtermid", "resonance", "filterdry", "filterspread" }, { "vowel1", "vowel2", "vowelshape", "vowelspread" }, { "tremtype", "trempan" }, { "patternshape", "beat1", "beat2", "beat3", "beat4", "patternpan" }, { "rise", "swellshape" }, { "bits", "small", "vinyl", "destroymix" }, { "quadmode", "shift", "quadshape", "quadmix" } };
    for (int m = 0; m < 12; ++m) { auto all = own[(size_t) m]; all.push_back ("speed"); all.push_back ("depth"); all.push_back ("level"); moves (kMobius, { { "machine", (double) m }, { "speed", m == 8 ? 6.0 : 1.5 } }, all, x); }
    moves (kMobius, { { "machine", 2.0 }, { "pace", 0.0 } }, { "slow" }, x); moves (kMobius, { { "machine", 6.0 }, { "vowelshape", 6.0 } }, { "pedal" }, x); moves (kMobius, { { "machine", 8.0 }, { "speed", 8.0 }, { "beat5", 2.0 }, { "beat6", 3.0 }, { "beat7", 1.0 }, { "beat8", 4.0 } }, { "beat5", "beat6", "beat7", "beat8" }, x);
    { const auto turned = [&] (double haste) { Box b (kMobius); b.set ("machine", 2).set ("pace", 0).set ("haste", haste).settle(); b.run (notes (1.0)); b.set ("pace", 1); return b.run (x); }; check (rms (less (turned (0).l, turned (10).l)) - rms (x) > -20.0, "Acceleration: the way from slow to fast"); }
    // Level: 3 dB both ways, nothing at noon.
    { const auto at = [&] (double g) { Box b (kMobius); b.set ("level", g).settle(); return rms (b.run (x).l); }; between ("Mobius, Level up", at (3) - at (0), 2.95, 3.05); between ("Mobius, Level down", at (-3) - at (0), -3.05, -2.95); }
    // Detune: 25 cents at both ends of Speed. Two readers hand over to each other, so the tone is where the ear hears it: count its turns.
    for (int end = 0; end < 2; ++end) { Box b (kMobius); b.set ("chorusmode", 3).set ("chorusmix", 100).set ("depth", 0).set ("speed", end ? 20.0 : 0.1).settle(); const auto y = b.run (sine (1000.0, 0.2, 3.0)); double best = -200, at = 0; for (double f = 975.0; f < 1026.0; f += 0.25) { const double v = tone (y.l, f, 0.2, 2.9); if (v > best) { best = v; at = f; } } between (std::string ("Detune, cents at the ") + (end ? "right" : "left") + " end", 1200.0 * std::log2 (at / 1000.0), end ? 20.0 : -30.0, end ? 30.0 : -20.0); }
    // The shifter moves every tone by the same number of Hz, up with + and down with -, and the other side is not heard.
    for (int k = 0; k < 2; ++k) { Box b (kMobius); b.set ("machine", 11).set ("quadmode", 2 + k).set ("quadmix", 100).set ("depth", 0).set ("shift", 6).settle(); const double by = 0.4 * std::pow (5500.0, 0.6); const auto y = b.run (sine (1000.0, 0.2, 2.0)); between (std::string ("Shifter ") + (k ? "-" : "+") + ": the wrong side against the right one, dB", tone (y.l, 1000 + (k ? by : -by), 0.3, 1.9) - tone (y.l, 1000 + (k ? -by : by), 0.3, 1.9), -200.0, -55.0); }
    // Pattern Trem: Zero lets nothing through, Full everything.
    { Box b (kMobius); b.set ("machine", 8).set ("speed", 2).set ("depth", 10).set ("beat1", 16).set ("beat2", 17).set ("beat3", 18).settle(); const auto y = b.run (sine (440.0, 0.2, 2.0)); between ("Pattern: a beat of Zero against a beat of Full, dB", rms (y.l, 0.55, 0.95) - rms (y.l, 0.05, 0.45), -400.0, -60.0); }
    // Autoswell: a second after the stroke of a held note with a rise of 0.4 s it is all there, right behind the stroke it is not.
    { Box b (kMobius); b.set ("machine", 9).set ("depth", 0).set ("rise", 9).set ("swellshape", 2).settle(); const auto y = b.run (joined (silence (0.3), sine (220.0, 0.2, 1.6))); between ("Autoswell: 40 ms after the stroke against 1 s, dB", rms (y.l, 0.33, 0.35) - rms (y.l, 1.2, 1.4), -60.0, -14.0); }
}

void hushes (const char* id)
{
    // The expander closes over hum and stays open for a played note; the readout tells it.
    Box b (id); b.set ("noise", 6).settle(); const auto hum = b.run (hiss (1.5, 0.0012)); const double shut = b.effect().readout (0); check (std::string (b.effect().readoutName (0)) == "Gain", std::string (id) + ": readout"); Box o (id); o.set ("noise", 0).settle(); const auto free = o.run (hiss (1.5, 0.0012)); between (std::string (id) + ": expander over hiss, dB", rms (hum.l, 1.0, 1.5) - rms (free.l, 1.0, 1.5), -120.0, -15.0); check (shut < -10.0, std::string (id) + ": the readout falls when the door closes");
    Box p (id), q (id); p.set ("noise", 6).settle(); q.set ("noise", 0).settle(); const auto x = notes (1.6); between (std::string (id) + ": what it takes from played notes, dB", rms (p.run (x).l) - rms (q.run (x).l), -0.6, 0.1);
}
double folded (Box& b, double amp) { const auto y = b.run (sine (1013.0, amp, 1.2)); const double g = tone (y.l, 1013, 0.3, 1.1); double worst = -200; for (int n = 24; n < 200; ++n) { double at = std::fmod (n * 1013.0, fs); if (at > fs / 2) at = fs - at; const double m = std::fmod (at, 1013.0); if (at < 60 || m < 25 || m > 988) continue; worst = std::max (worst, tone (y.l, at, 0.3, 1.1) - g); } return worst; }

void drives()
{
    const auto x = joined (notes (2.0), silence (0.3)); for (int k = 0; k < 2; ++k) common (kRiver, { { "gain", (double) k } }, 6.0, 26.0); moves (kRiver, {}, { "drive", "level", "bass", "middle", "treble", "gain", "push", "presence", "booston" }, x); moves (kRiver, { { "booston", 1.0 } }, { "boost" }, x); hushes (kRiver);
    { const auto at = [&] (double on, double db) { Box b (kRiver); b.set ("booston", on).set ("boost", db).settle(); return rms (b.run (x).l); }; between ("Riverside, Boost at its end, dB", at (1, 6) - at (0, 6), 5.95, 6.05); }
    { Box b (kRiver); between ("Riverside, folded tones at the default, dB", folded (b, 0.1), -200.0, -60.0); }
    // Push stands behind the transistor. With Drive down only the transistor bends: were Push in front of it, the second harmonic would rise by the 8 dB of Push; behind it, Push lifts the tone more than its harmonic.
    { const auto second = [] (int push) { Box b (kRiver); b.set ("drive", 0).set ("push", push).settle(); const auto y = b.run (sine (680.0, 0.3, 1.0)).l; return tone (y, 1360.0, 0.3, 0.9) - tone (y, 680.0, 0.3, 0.9); }; between ("Riverside, what Push does to the second harmonic of the transistor, dB", second (1) - second (0), -9.0, 3.0); }
    // Low lets a low B through, High holds it back; High has more gain.
    { const auto at = [] (int g, double hz) { Box b (kRiver); b.set ("gain", g).set ("drive", 5).settle(); return tone (b.run (sine (hz, 0.0006, 1.0)).l, hz, 0.3, 0.9); }; between ("Riverside Low, 41 Hz against 500 Hz, dB", at (0, 41.2) - at (0, 500.0), -8.0, 1.0); check (at (1, 41.2) - at (1, 500.0) < at (0, 41.2) - at (0, 500.0) - 6.0, "High is tighter than Low"); check (at (1, 500.0) > at (0, 500.0) + 6.0, "High has more gain than Low"); }
    for (int k = 0; k < 3; ++k) { common (kSunset, { { "a", (double) k }, { "b", (double) k }, { "onb", 1.0 } }, 6.0, 30.0); moves (kSunset, { { "a", (double) k } }, { "drivea", "tonea", "levela" }, x); moves (kSunset, { { "b", (double) k }, { "ona", 0.0 }, { "onb", 1.0 } }, { "driveb", "toneb", "levelb" }, x); }
    moves (kSunset, { { "onb", 1.0 } }, { "a", "b", "ona", "onb", "bright", "config" }, x); hushes (kSunset); { Box b (kSunset); between ("Sunset, folded tones at the default, dB", folded (b, 0.1), -200.0, -60.0); }
    // The transistor in front of both: Treble has no other bend before its supply ends, so the second harmonic is that of the way in. It grows with Drive, and it is there whichever channel plays.
    { const auto second = [] (int a, int b2, double on, double drive, double amp) { Box b (kSunset); b.set ("a", a).set ("b", b2).set ("ona", on).set ("onb", 1.0 - on).set ("drivea", drive).set ("driveb", drive).settle(); const auto y = b.run (sine (300.0, amp, 1.0)).l; return tone (y, 600.0, 0.3, 0.9) - tone (y, 300.0, 0.3, 0.9); };
      between ("Sunset, second harmonic of the way in at Drive 0, dB", second (2, 0, 1, 0, 0.05), -90.0, -45.0); between ("and at Drive 10", second (2, 0, 1, 10, 0.05), -40.0, -18.0); between ("Sunset, channel B hears it too (Hard is even by itself)", second (0, 1, 0, 6, 0.05), -60.0, -12.0); }
    // Treble: Tone takes the lows away. Ge: the clean way fades as Drive goes up. Both off is a wire.
    { const auto at = [] (double t, double hz) { Box b (kSunset); b.set ("a", 2).set ("drivea", 2).set ("tonea", t).settle(); return tone (b.run (sine (hz, 0.01, 1.0)).l, hz, 0.3, 0.9); }; between ("Treble, 110 Hz from one end of Tone to the other, dB", at (10, 110) - at (0, 110), -40.0, -12.0); between ("Treble, 4 kHz on the same way, dB", at (10, 4000) - at (0, 4000), -1.5, 5.0); }
    { Box b (kSunset); b.set ("ona", 0).set ("onb", 0).settle(); const auto y = b.run (x); check (rms (less (y.l, x)) < -120.0, "Sunset with both channels off is a wire"); }
}

void iridium()
{
    const auto x = joined (notes (2.0), silence (0.4)); for (int k = 0; k < 3; ++k) { common (kIridium, { { "amp", (double) k }, { "cab", (double) k }, { "roomsize", (double) k } }, 20.0, 12.0); moves (kIridium, { { "amp", (double) k } }, { "cab", "drive", "level", "bass", "middle", "treble", "room", "roomsize", "output", "input", "trim" }, x); Box b (kIridium); b.set ("amp", k).set ("room", 0).set ("output", 2).settle(); between ("Iridium amp " + std::to_string (k) + ", folded tones at the default, dB", folded (b, 0.1), -200.0, k == 0 ? -60.0 : -55.0); }
    moves (kIridium, {}, { "amp" }, x);
    // Middle is a cut on Chime: turned up it takes the top; on Round it lifts the middle.
    const auto at = [] (int amp, double mid, double hz) { Box b (kIridium); b.set ("amp", amp).set ("middle", mid).set ("drive", 1).set ("room", 0).set ("output", 2).settle(); return tone (b.run (sine (hz, 0.002, 1.0)).l, hz, 0.3, 0.9); };
    between ("Chime, 5 kHz from one end of Middle to the other, dB", (at (1, 10, 5000) - at (1, 10, 400)) - (at (1, 0, 5000) - at (1, 0, 400)), -30.0, -6.0); between ("Round, 400 Hz on the same way, dB", at (0, 10, 400) - at (0, 0, 400), 4.0, 30.0);
    // Trim: -20 to +3 dB. A room that is longer the larger it is.
    { const auto level = [&] (double t) { Box b (kIridium); b.set ("trim", t).settle(); return rms (b.run (x).l); }; between ("Level Trim at its left end, dB", level (-20) - level (0), -20.05, -19.95); between ("and at its right one", level (3) - level (0), 2.95, 3.05); }
    double last = 0.0; for (int k = 0; k < 3; ++k) { Box b (kIridium), c (kIridium); for (auto* e : { &b, &c }) e->set ("output", 1).set ("roomsize", k); b.set ("room", 10).settle(); c.set ("room", 0).settle(); const auto n = joined (hiss (0.5, 0.2), silence (3.0)); const double t = decay (less (b.run (n).l, c.run (n).l), 0.52); between ("Room " + std::to_string (k) + ", seconds for 60 dB", t, last + 0.05, 4.0); last = t; }
}
} // namespace

int main() { flint(); mobius(); drives(); iridium(); std::printf (failures ? "%d failed\n" : "all good\n", failures); return failures != 0; }
