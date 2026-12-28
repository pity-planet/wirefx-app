// Hall of Fame, M300, Wet, Dispatch Master and the Echorec for the pedalboard: what their manuals and one patent say of them has to hold,
// every type is played at four sample rates with all dials anywhere, and nothing may run away or sound by itself.
//
//   WantedRoomTest            checks, prints a line for each
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/effects/delay/register.h"
#include "../Source/dsp/effects/reverb/register.h"
#include "../Source/engine/EngineDsp.h"
#include "../Source/dsp/core/Effect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace mr;

namespace
{
constexpr double kFs = 48000.0; using Signal = std::vector<float>; struct Pair { Signal l, r; }; using Set = std::vector<std::pair<const char*, double>>;
int total = 0, failed = 0;
void within (const std::string& name, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; failed += ok ? 0 : 1; std::printf ("%s  %-82s %-9.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi); }
void yes (const std::string& name, bool ok) { ++total; failed += ok ? 0 : 1; if (! ok) std::printf ("FAIL  %s\n", name.c_str()); }
const Registry& registry() { static const Registry* const r = [] { auto* all = new Registry; registerReverb (*all); registerDelay (*all); return all; }(); return *r; }
constexpr const char* kIds[] { "reverb.grand-foyer", "reverb.six-lamps", "reverb.still-lake", "delay.far-call", "delay.gilt-heads" };

class Box
{
public:
    Box (const char* id, const Set& to, double fs = kFs) : def (registry().find (id)), fx (def->create()) { fx->prepare (fs, 128); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); for (const auto& [n, v] : to) put (n, v); fx->reset(); }
    void put (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return; } std::printf ("FAIL  no control %s\n", id.c_str()); ++failed; }
    Pair run (Signal l, Signal r) { for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx->process (b); } return { std::move (l), std::move (r) }; }
    Pair run (const Signal& x) { return run (x, x); }
    const EffectDef* def; std::unique_ptr<Effect> fx;
};
double level (const Signal& x, double from, double to) { double s = 1.0e-30; const auto a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs)); for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10.0 * std::log10 (s / (double) std::max<size_t> (1, b - a)); }
double tone (const Signal& x, double hz, double from, double to) { double c = 0, s = 0, w = 0; const auto a = (size_t) (from * kFs), b = std::min (x.size(), (size_t) (to * kFs)); for (size_t i = a; i < b; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * dsp::kPi * (double) (i - a) / (double) (b - a)), p = 2.0 * dsp::kPi * hz * (double) i / kFs; c += h * x[i] * std::cos (p); s += h * x[i] * std::sin (p); w += h; } return dsp::gainToDb (2.0 * std::hypot (c, s) / w); }
Signal click (double seconds, double at = 0.0) { Signal x ((size_t) (seconds * kFs), 0.0f); x[(size_t) (at * kFs)] = 1.0f; return x; }
Signal sine (double hz, double peak, double seconds) { Signal x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * dsp::kPi * hz * (double) i / kFs) * std::min (1.0, (double) i / 480.0)); return x; }
Signal burst (double seconds, double noise) { Signal x ((size_t) (seconds * kFs), 0.0f); dsp::Noise dice (5); for (size_t i = 0; i < (size_t) (noise * kFs); ++i) x[i] = (float) (0.2 * dice.next()); return x; }
double t60 (const Signal& y, double from, double hz) { dsp::Biquad a, b; a.bandpass (kFs, hz, 1.4); b.bandpass (kFs, hz, 1.4); Signal z (y.size()); for (size_t i = 0; i < y.size(); ++i) z[i] = (float) b.process (a.process (y[i])); const double top = level (z, from, from + 0.06); double p = -1, q = -1; for (double t = from; (t + 0.06) * kFs < (double) z.size(); t += 0.01) { const double v = level (z, t, t + 0.06) - top; if (p < 0 && v < -5) p = t; if (v < -35) { q = t; break; } } return p < 0 || q < 0 ? 1.0e3 : 2.0 * (q - p); }
double says (Box& b, const std::string& name) { for (int i = 0; i < b.fx->numReadouts(); ++i) if (name == b.fx->readoutName (i)) return b.fx->readout (i); return -1.0e3; }
// The highest sample within a millisecond around a time.
double at (const Signal& x, double seconds) { double top = 0; for (auto i = (size_t) ((seconds - 0.0012) * kFs); i < (size_t) ((seconds + 0.0012) * kFs); ++i) top = std::max (top, (double) std::abs (x[i])); return top; }

void anywhere()
{
    std::puts ("\nAll dials anywhere, four sample rates, noise at full scale and then silence");
    for (const char* id : kIds) { double top = 0.0, idle = 0.0, rest = -400.0; bool finite = true; dsp::Noise dice (77);
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int k = 0; k < 14; ++k)
        {
            Box b (id, {}, fs); for (const auto& p : b.def->info.params) { double v = p.min + (p.max - p.min) * (0.5 + 0.5 * dice.next()); if (k == 0) v = p.max; if (k == 1) v = p.min; if (p.unit == Unit::choice || p.unit == Unit::onOff) v = std::round (v); b.put (p.id, v); } b.fx->reset();
            Signal quiet ((size_t) (0.2 * fs), 0.0f); for (const auto& y : { b.run (quiet) }) for (float v : y.l) idle = std::max (idle, (double) std::abs (v));
            Signal x ((size_t) (1.5 * fs)); for (size_t i = 0; i < x.size(); ++i) x[i] = i < x.size() / 2 ? (float) dice.next() : 0.0f; if (k % 3 == 2) x[200] = 40.0f; const auto y = b.run (x, Signal (x.rbegin(), x.rend())); for (size_t i = 0; i < x.size(); ++i) { finite = finite && std::isfinite (y.l[i]) && std::isfinite (y.r[i]); if (k % 3 != 2) top = std::max ({ top, (double) std::abs (y.l[i]), (double) std::abs (y.r[i]) }); }
        }
        yes (std::string (id) + " stays finite", finite); within (std::string (id) + ": highest wave", top, 0.2, 14.0); within (std::string (id) + ": sounds by itself", idle, 0.0, 1.0e-6); (void) rest; }
}

void wet()
{
    std::puts ("\nWet: the manual of the fifth version, page 2, and US 8204240"); const char* id = "reverb.still-lake";
    { Box dry (id, { { "mix", 0 } }), all (id, { { "mix", 100 } }); const auto x = sine (1000, 0.1, 1.0); within ("Mix at its start is all dry, dB", level (dry.run (x).l, 0.3, 1.0) - level (x, 0.3, 1.0), -0.01, 0.01); const auto y = all.run (click (0.2)); within ("Mix at its end leaves nothing of the dry sound, dBFS", dsp::gainToDb (std::abs (y.l[0])), -200, -100); }
    { Box a (id, { { "mix", 100.0 * 5.0 / 6.0 } }); const auto y = a.run (click (0.1)); within ("at three o'clock the dry sound is half of the power, dB", dsp::gainToDb (std::abs (y.l[0])), -3.1, -2.9); }
    {
        const std::string n = "Original"; double lo = 0, hi = 0, mid = 0; for (double t : { 0.0, 100.0 }) { Box b (id, { { "mix", 100 }, { "tone", t } }), c (id, { { "mix", 100 }, { "tone", 50 } }); const auto x = burst (4.0, 4.0); const auto y = b.run (x).l, z = c.run (x).l; const auto band = [] (const Signal& s, double hz) { dsp::Biquad p, q; p.bandpass (kFs, hz, 5.0); q.bandpass (kFs, hz, 5.0); Signal o (s.size()); for (size_t i = 0; i < s.size(); ++i) o[i] = (float) q.process (p.process (s[i])); return level (o, 0.5, 4.0); }; const double at500 = band (y, 500) - band (z, 500), up = band (y, 4000) - band (z, 4000); mid = std::max (mid, std::abs (at500)); (t == 0.0 ? lo : hi) = up; }
        within (n + ": Tone turns around 500 Hz, dB there", mid, 0.0, 0.35); within (n + ": Tone down, dB at 4 kHz", lo, -11.0, -8.0); within (n + ": Tone up, dB at 4 kHz", hi, 5.0, 8.0);
        double last = 0; for (double depth : { 10.0, 45.0, 80.0 }) { Box b (id, { { "mix", 100 }, { "depth", depth } }); const auto y = b.run (burst (14.0, 1.0)).l; const double t = t60 (y, 1.15, 500), s = says (b, "T60 500 Hz"); within (n + ", Depth " + std::to_string ((int) depth) + ": seconds against those it says", t / s, 0.82, 1.2); yes ("Depth makes it longer", t > last); last = t; }
        Box b (id, { { "mix", 100 }, { "depth", 100 } }); Signal x = burst (24.0, 20.0); const auto y = b.run (x).l; within (n + ": the longest tail does not grow under 20 s of noise, dB", level (y, 18, 20) - level (y, 8, 10), -1.5, 1.5);
    }
    // Three delays of 87.5, 66.7 and 50 ms: the first one speaks to nobody's ear, so the left ear waits 66.7 ms less the smear and the right one for the way over the sum.
    Box b (id, { { "mix", 100 } }); const auto y = b.run (click (0.3), Signal ((size_t) (0.3 * kFs), 0.0f)); double left = 0, right = 0; for (size_t i = 0; i < y.l.size(); ++i) { if (left == 0 && std::abs (y.l[i]) > 1.0e-3) left = 1000.0 * i / kFs; if (right == 0 && std::abs (y.r[i]) > 1.0e-3) right = 1000.0 * i / kFs; } within ("Original: first sound on the left, ms", left, 42.0, 45.5); within ("Original: first sound on the right, over the sum, ms", right, 70.0, 95.0);
}

void lamps()
{
    std::puts ("\nM300: its manual, controls and reverb styles"); const char* id = "reverb.six-lamps"; const char* const names[6] { "Plate", "Spring", "Epic", "Mod", "Room", "Pad" };
    for (int k = 0; k < 6; ++k)
    {
        Box half (id, { { "type", k }, { "mix", 100 } }), wetOnly (id, { { "type", k }, { "mix", 100 }, { "wet", 1 } }); Signal x (6 * 48000, 0.0f); const double st[5] { 0, 7, 12, 3, 10 }; for (int n = 0; n < 14; ++n) for (int h = 1; h < 9; ++h) for (size_t i = 0; i < 18720; ++i) { const double t = (double) i / kFs; x[(size_t) n * 19200 + i] += (float) (0.08 / h * std::exp (-t * (3.0 + h)) * std::min (1.0, t / 0.002) * std::sin (2.0 * dsp::kPi * 130.8 * std::exp2 (st[n % 5] / 12.0) * h * t)); }
        const auto w = wetOnly.run (x), h = half.run (x); within (std::string (names[k]) + ": Mix at its end is an even half, wet against dry in dB", 0.5 * (level (w.l, 0, 6) + level (w.r, 0, 6)) - level (x, 0, 6), -2.0, 2.5); double off = 0; for (size_t i = 0; i < x.size(); ++i) off = std::max (off, (double) std::abs (h.l[i] - w.l[i] - x[i])); yes (std::string (names[k]) + ": the dry sound stays as it is", off < 1.0e-4);
        if (k == 5) continue; double last = 0; for (double d : { 1.0, 5.0, 8.5 }) { Box b (id, { { "type", k }, { "mix", 100 }, { "wet", 1 }, { "decay", d } }); const auto y = b.run (burst (20.0, 1.2)).l; const double t = t60 (y, 1.35, 500); within (std::string (names[k]) + ", Decay " + std::to_string (d).substr (0, 3) + ": seconds against those it says", t / says (b, "T60 500 Hz"), 0.7, 1.35); yes ("Decay makes it longer", t > last); last = t; }
    }
    for (double t : { 0.0, 5.0, 10.0 }) { Box b (id, { { "type", 5 }, { "mix", 100 }, { "wet", 1 }, { "tone", t } }); const auto y = b.run (sine (440, 0.2, 6.0)).l; const double low = std::max ({ tone (y, 220, 3, 6), tone (y, 219, 3, 6), tone (y, 221, 3, 6) }), high = std::max ({ tone (y, 880, 3, 6), tone (y, 879, 3, 6), tone (y, 881, 3, 6) }); within ("Pad, Tone at " + std::to_string ((int) t) + ": octave above against octave below, dB", high - low, t == 0 ? -200 : t == 5 ? -16 : 12, t == 0 ? -20 : t == 5 ? 14 : 200); }
    // In a coil the low notes run ahead of the high ones.
    { Box b (id, { { "type", 1 }, { "mix", 100 }, { "wet", 1 }, { "tone", 10 } }); const auto y = b.run (click (0.3)).l; const auto first = [&] (double hz) { dsp::Biquad p, q; p.bandpass (kFs, hz, 4.0); q.bandpass (kFs, hz, 4.0); Signal z (y.size()); double top = 0; for (size_t i = 0; i < y.size(); ++i) { z[i] = (float) q.process (p.process (y[i])); if (i < 3600) top = std::max (top, (double) std::abs (z[i])); } for (size_t i = 0; i < z.size(); ++i) if (std::abs (z[i]) > 0.5 * top) return 1000.0 * i / kFs; return 0.0; }; within ("Spring: 3.4 kHz comes later than 600 Hz by ms", first (3400) - first (600), 8.0, 40.0); }
}

void foyer()
{
    std::puts ("\nHall of Fame: its manual, pages 7 to 10 and 13"); const char* id = "reverb.grand-foyer"; const char* const names[12] { "Room", "Hall", "Spring", "Plate", "Church", "Mod", "LoFi", "Tile", "Ambient", "Gate", "TonePrint", "Shimmer" }; double longest[12] {};
    for (int k = 0; k < 12; ++k)
    {
        Box none (id, { { "type", k }, { "level", 0 } }), dead (id, { { "type", k }, { "level", 0 }, { "killdry", 1 } }); const auto x = burst (0.5, 0.5); const auto y = none.run (x).l; double off = 0; for (size_t i = 0; i < x.size(); ++i) off = std::max (off, (double) std::abs (y[i] - x[i])); yes (std::string (names[k]) + ": the direct sound passes at unity", off < 1.0e-6); within (std::string (names[k]) + ": Kill Dry takes it out, dBFS", level (dead.run (x).l, 0, 0.5), -400, -200);
        if (k == 9 || k == 11) continue; double last = 0; for (double d : { 1.5, 5.0, 9.0 }) { Box b (id, { { "type", k }, { "level", 100 }, { "killdry", 1 }, { "decay", d } }); const auto z = b.run (burst (22.0, 1.2)).l; const double t = t60 (z, 1.3, 700), s = says (b, "T60 500 Hz"); if (k != 10) within (std::string (names[k]) + ", Decay " + std::to_string (d).substr (0, 3) + ": seconds against those it says", t / s, 0.62, 1.4); yes ("Decay makes it longer", t > last); last = t; } longest[k] = last;
    }
    yes ("the longest decay belongs to the type: Church over Hall over Room over Ambient", longest[4] > longest[1] && longest[1] > longest[0] && longest[0] > longest[8]);
    { Box s (id, { { "type", 3 }, { "level", 100 }, { "killdry", 1 }, { "predelay", 0 } }), l (id, { { "type", 3 }, { "level", 100 }, { "killdry", 1 }, { "predelay", 1 } }); const auto first = [] (const Signal& y) { for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 1.0e-3) return 1000.0 * i / kFs; return 0.0; }; within ("Pre-Delay, long against short, ms", first (l.run (click (0.4)).l) - first (s.run (click (0.4)).l), 44, 48); }
    { Box b (id, { { "type", 9 }, { "level", 100 }, { "killdry", 1 }, { "decay", 5 } }); const auto y = b.run (burst (2.0, 0.3)).l; within ("Gate: the tail stands while the door is open, dB against the sound itself", level (y, 0.32, 0.42) - level (y, 0.15, 0.3), -8.0, 3.0); within ("Gate: and is cut off, dB", level (y, 0.9, 1.0) - level (y, 0.32, 0.42), -400, -70); within ("Gate: the readout says so, dB", says (b, "Gain"), -60, -50); }
    { const auto how = [&] (double g) { Box b (id, { { "type", 10 }, { "level", 100 }, { "killdry", 1 } }); auto x = burst (3.0, 3.0); for (auto& v : x) v *= (float) g; return level (b.run (x).l, 1, 3) - level (x, 1, 3); }; within ("TonePrint: louder playing gets more spring, dB for 24 dB", how (1.0) - how (0.0631), 7.0, 12.0); }
    { Box b (id, { { "type", 11 }, { "level", 100 }, { "killdry", 1 }, { "decay", 5 } }); const auto y = b.run (sine (330, 0.2, 6.0)).l; within ("Shimmer: the octave above is in the tail, dB against the note", std::max (tone (y, 660, 3, 6), tone (y, 661, 3, 6)) - tone (y, 330, 3, 6), -30.0, 3.0); Box c (id, { { "type", 11 }, { "level", 100 }, { "killdry", 1 }, { "decay", 10 } }); const auto z = c.run (burst (30.0, 26.0)).l; within ("Shimmer: at its longest it does not grow, dB", level (z, 23, 26) - level (z, 12, 15), -2.0, 2.0); }
}

void dispatch()
{
    std::puts ("\nDispatch Master: the card of the third version"); const char* id = "delay.far-call"; const Set only { { "mix", 100 }, { "reverb", 0 }, { "width", 100 } };
    const auto with = [&] (Set more) { Set s = only; for (const auto& m : more) s.push_back (m); return s; };
    { Box b (id, with ({ { "time", 1500 }, { "repeats", 0 } })); const auto y = b.run (click (2.0)).l; yes ("1500 ms, one echo and no more", at (y, 1.5) > 0.7 && level (y, 1.51, 2.0) < -60); }
    { Box b (id, with ({ { "time", 400 }, { "repeats", 100 } })); const auto y = b.run (burst (40.0, 0.2)).l; within ("Repeats at its end: after 40 s against the first echo, dB", level (y, 39.2, 40.0) - level (y, 0.4, 1.2), -1.0, 0.5); Box c (id, with ({ { "time", 400 }, { "repeats", 100 } })); const auto z = c.run (burst (40.0, 40.0)).l; double top = 0; for (float v : z) top = std::max (top, (double) std::abs (v)); within ("and played into all the time it does not run away, highest wave", top, 0.3, 1.6); }
    { Box b (id, with ({ { "time", 400 }, { "repeats", 100 }, { "reverb", 60 } })); const auto y = b.run (burst (20.0, 0.2)).l; within ("the same with the room in it: it only fades, dB", level (y, 18, 20) - level (y, 1, 3), -30.0, 0.0); }
    double last = 0; for (double r : { 0.0, 50.0, 100.0 }) { Box b (id, { { "mix", 100 }, { "time", 0 }, { "reverb", 70 }, { "repeats", r } }); const auto y = b.run (burst (14.0, 1.0)).l; const double t = t60 (y, 1.02, 500); if (last > 0) within ("Time down, Repeats " + std::to_string ((int) r) + ": the room is longer by a factor of", t / last, 1.12, 9.0); last = t; }
    { double most = -400; for (double ms : { 0.0, 0.2, 0.5, 0.9, 1.6, 3.0, 9.0, 20.0, 120.0 }) for (double r : { 15.0, 35.0, 60.0, 100.0 }) { Box b (id, { { "mix", 100 }, { "time", ms }, { "reverb", r }, { "repeats", 100 } }); const auto y = b.run (burst (12.0, 0.4)).l; most = std::max (most, level (y, 9, 12) - level (y, 0.5, 2)); } within ("Repeats at its end, short times and any room: it never grows, dB", most, -400.0, 0.1); }
    // Reverb only moves sound from the echo into the room.
    { double most = 0; for (double r : { 0.0, 40.0, 100.0 }) { Box b (id, { { "mix", 100 }, { "time", 100 }, { "repeats", 0 }, { "reverb", r } }); const auto x = burst (8.0, 1.0); const auto y = b.run (x); most = std::max (most, 0.5 * (level (y.l, 0, 8) + level (y.r, 0, 8)) - level (x, 0, 8)); } within ("Reverb adds no energy, dB against what goes in", most, -1.0, 1.0); }
}

void echorec()
{
    std::puts ("\nEchorec for the pedalboard: programs, range, tone, preamplifier"); const char* id = "delay.gilt-heads"; constexpr std::array<int, 12> heads { 8, 3, 6, 12, 5, 10, 9, 7, 14, 11, 13, 15 }; const Set bare { { "mix", 100 }, { "swell", 0 }, { "wobble", 0 }, { "time", 800 } };
    for (int k = 0; k < 12; ++k) { Set s = bare; s.push_back ({ "program", k }); Box b (id, s); Signal x (72000, 0.0f); for (int i = 0; i < 200; ++i) x[(size_t) i] = 0.2f; const auto y = b.run (x).l; bool right = true; for (int h = 0; h < 4; ++h) { const double v = level (y, 0.2 * (h + 1) - 0.002, 0.2 * (h + 1) + 0.010); right = right && ((heads[(size_t) k] >> h & 1) != 0 ? v > -34.0 : v < -50.0); } yes ("program " + std::to_string (k + 1) + ": its heads and no others, at even quarters", right); }
    { const auto band = [&] (double toneAt, double hz) { Set s = bare; s.push_back ({ "tone", toneAt }); s.push_back ({ "program", 0 }); s.push_back ({ "time", 100 }); Box b (id, s); return tone (b.run (sine (hz, 0.02, 1.0)).l, hz, 0.4, 1.0) - tone (sine (hz, 0.02, 1.0), hz, 0.4, 1.0); }; within ("Tone in the middle: 200 Hz against 2 kHz, dB", band (5, 200) - band (5, 2000), -1.2, 1.2); within ("Tone up: more top, dB at 4 kHz", band (10, 4000) - band (5, 4000), 5.0, 9.0); within ("and less bass, dB at 150 Hz", band (10, 150) - band (5, 150), -9.0, -5.0); }
    { const auto bend = [&] (double trim, double volts, double peak) { Box b (id, { { "mix", 0 }, { "preamp", trim }, { "volts", volts } }); const auto y = b.run (sine (300, peak, 1.0)).l; return std::max (tone (y, 600, 0.3, 1.0), tone (y, 900, 0.3, 1.0)) - tone (y, 300, 0.3, 1.0); }; within ("trimmer down: a guitar stays clean, strongest partial in dB", bend (0, 0, 0.08), -80.0, -34.0); within ("trimmer up on 9 V: heavy overdrive", bend (10, 0, 0.25), -16.0, -2.0); yes ("18 V bend later", bend (7, 1, 0.09) < bend (7, 0, 0.09) - 12.0); within ("trimmer down, a string struck hard: much clean headroom on 9 V, strongest partial in dB", bend (0, 0, 0.5), -140.0, -50.0); Box u (id, { { "mix", 0 } }); within ("trimmer down is unity, dB", tone (u.run (sine (300, 0.01, 1.0)).l, 300, 0.3, 1.0) - tone (sine (300, 0.01, 1.0), 300, 0.3, 1.0), -0.1, 0.1); }
    // Every head hears another stretch of the drum's turn, and what it is off by leads or lags by half the angle between: 16 degrees more from head to head. Clicks, and when their echoes come.
    {
        constexpr double T = 0.8, turn = 2.82 * T, gap = 1.0; Box b (id, { { "mix", 100 }, { "swell", 0 }, { "wobble", 10 }, { "time", 1000.0 * T } }); Signal x ((size_t) (150.0 * kFs), 0.0f); const int many = (int) (148.0 / gap); for (int n = 0; n < many; ++n) x[(size_t) (n * gap * kFs)] = 0.3f; const auto y = b.run (x).l; double phase[4], size[4];
        for (int h = 0; h < 4; ++h)
        {
            const double place = 0.25 * (h + 1) * T; std::vector<double> t, d; double m = 0; for (int n = 2; n < many - 1; ++n) { const double when = (double) (size_t) (n * gap * kFs) / kFs + place; double e = 0, c = 0; for (auto i = (size_t) ((when - 0.004) * kFs); i < (size_t) ((when + 0.006) * kFs); ++i) { const double p = (double) y[i] * y[i]; e += p; c += p * ((double) i / kFs - when); } t.push_back (when); d.push_back (c / e); m += c / e; } m /= (double) d.size();
            double c = 0, q = 0; for (size_t i = 0; i < d.size(); ++i) { c += (d[i] - m) * std::cos (2.0 * dsp::kPi * t[i] / turn); q += (d[i] - m) * std::sin (2.0 * dsp::kPi * t[i] / turn); } phase[h] = std::atan2 (q, c) * 180.0 / dsp::kPi; size[h] = 2.0e6 * std::hypot (c, q) / (double) d.size();
        }
        for (int h = 1; h < 4; ++h) { double by = phase[h] - phase[h - 1]; while (by > 180) by -= 360; while (by < -180) by += 360; within ("Modulation: head " + std::to_string (h + 1) + " is behind head " + std::to_string (h) + " by degrees of the turn", by, 12.0, 20.0); } within ("Modulation: the last head bends more than the first, by a factor", size[3] / size[0], 2.4, 4.4);
    }
    { Box b (id, { { "mix", 100 }, { "swell", 100 }, { "program", 0 }, { "time", 300 } }); const auto y = b.run (burst (30.0, 0.3)).l; double top = 0; for (float v : y) top = std::max (top, (double) std::abs (v)); within ("Swell at its end goes on and on, dB after 20 s against the first", level (y, 20, 21) - level (y, 0.3, 0.6), -14.0, 14.0); within ("and stays in bounds", top, 0.05, 2.5); }
}

void bass()
{
    std::puts ("\nA low B, 31 Hz, at the settings they come with: the string itself has to be there");
    for (const char* id : kIds) { Box b (id, {}); const auto x = sine (30.9, 0.2, 5.0); const auto y = b.run (x); within (std::string (id) + ", dB against the input", 0.5 * (tone (y.l, 30.9, 2, 5) + tone (y.r, 30.9, 2, 5)) - tone (x, 30.9, 2, 5), -3.5, 5.0); }
}
} // namespace

int main() { const engine::FlushDenormals flush; anywhere(); wet(); lamps(); foyer(); dispatch(); echorec(); bass(); std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0; }
