// What makes synth.partial-bank itself: lists of 64 partials that the dials rewrite, a morph from one list to the other,
// a formant filter of semitone bands that stays where it is whatever key is played, courses of their own, no folding.
#include "../Source/dsp/core/Effect.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace mr::synth { void addPartialBank (mr::Registry&); }
using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kPi = 3.14159265358979323846; int checks = 0, bad = 0; Registry registry; const EffectDef* def = nullptr;
void check (const std::string& what, bool ok, double value = 0.0) { ++checks; if (! ok) ++bad; std::printf ("%s  %-88s %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), value); }
struct At { int at; NoteEvent e; };
NoteEvent on (int note, float v = 1.0f) { NoteEvent e; e.note = (unsigned char) note; e.value = v; return e; }
int index (const std::string& id) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) return (int) i; std::printf ("FAIL  no parameter %s\n", id.c_str()); ++bad; return -1; }
using Set = std::map<std::string, float>;
void set (Effect& fx, const Set& s) { for (const auto& [id, v] : s) fx.setParameter (index (id), v); }
int soundOf (const std::string& name) { const auto& c = def->info.params[0].choices; for (size_t i = 0; i < c.size(); ++i) if (c[i] == name) return (int) i; std::printf ("FAIL  no sound %s\n", name.c_str()); ++bad; return 0; }
std::unique_ptr<Effect> make (const Set& s) { auto fx = def->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); set (*fx, s); fx->reset(); return fx; }
std::vector<float> play (Effect& fx, const std::vector<At>& what, int total)
{
    std::vector<float> l ((size_t) total), r ((size_t) total); size_t next = 0; std::vector<NoteEvent> now;
    for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = std::max (0, what[next].at - at); ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); fx.process (b); }
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * (l[i] + r[i]); return l;
}
double line (const std::vector<float>& x, int from, int n, double hz) { std::complex<double> s {}; double w = 0.0; for (int i = 0; i < n; ++i) { const double p = 2.0 * kPi * i / n, v = 0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p); w += v; s += v * (double) x[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * i / kRate); } return 2.0 * std::abs (s) / w; }
double dB (double a) { return 20.0 * std::log10 (a + 1.0e-12); }
double hertz (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
void transform (std::vector<std::complex<double>>& x) { const size_t n = x.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (x[i], x[j]); } for (size_t len = 2; len <= n; len <<= 1) { const auto w1 = std::polar (1.0, -2.0 * kPi / (double) len); for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1.0; for (size_t k = 0; k < len / 2; ++k, w *= w1) { const auto a = x[i + k], b = w * x[i + k + len / 2]; x[i + k] = a + b; x[i + k + len / 2] = a - b; } } } }
double bend2 (const std::vector<float>& x, int a, int b) { double m = 0.0; for (int i = std::max (2, a); i < b; ++i) m = std::max (m, (double) std::abs (x[(size_t) i] - 2.0f * x[(size_t) i - 1] + x[(size_t) i - 2])); return m; }
const Set plain { { "ff-depth", 0.0f }, { "balance", 0.0f }, { "bright", 128.0f }, { "vel-bright", 0.0f }, { "vel-loud", 0.0f }, { "sustain", 100.0f }, { "width", 0.0f }, { "detune", 0.0f }, { "attack", 1.0f }, { "touch", 0.0f } };
Set with (Set a, const Set& b) { for (const auto& [k, v] : b) a[k] = v; return a; }
} // namespace

int main()
{
    synth::addPartialBank (registry); def = registry.find ("synth.partial-bank"); if (def == nullptr) return 1; const int sec = (int) kRate, n = 16384, from = sec / 4;
    const auto tone = [&] (const Set& s, int note = 45, int length = 0) { auto fx = make (with (plain, s)); return play (*fx, { { 0, on (note) } }, length > 0 ? length : sec); };
    const float saw = (float) soundOf ("From sine to saw"), open = (float) soundOf ("Open spectrum"); check ("sounds of our own (at least 12)", def->info.params[0].choices.size() >= 12, (double) def->info.params[0].choices.size());

    // The list is what is heard: a sine, a saw, and in the middle of the morph the mean of their levels in decibels.
    { const auto x = tone ({ { "sound", saw } }), y = tone ({ { "sound", saw }, { "morph", 100.0f } }); const double one = line (x, from, n, 110.0), two = line (y, from, n, 110.0); check ("morph 0: one partial only, the second in dB", dB (line (x, from, n, 220.0) / one) < -100.0, dB (line (x, from, n, 220.0) / one)); double worst = 0.0; for (int k = 2; k <= 24; ++k) worst = std::max (worst, std::abs (dB (line (y, from, n, 110.0 * k) / two * k))); check ("morph 100: a saw, furthest of 24 partials from 1/n, dB", worst < 0.1, worst); }
    { const auto x = tone ({ { "sound", open }, { "morph", 50.0f } }); double worst = 0.0; for (const int k : { 3, 9, 27, 45 }) worst = std::max (worst, std::abs (dB (line (x, from, n, 110.0 * k) / line (x, from, n, 110.0)) + 20.0 * 0.475 * std::log10 (k) - dB (1.0 / (1.0 + std::pow (k / 128.0, 4.0))))); check ("morph 50: half way in dB, furthest partial", worst < 0.1, worst); }

    // 64 partials, or the 64 above them.
    { const auto x = tone ({ { "sound", open } }), y = tone ({ { "sound", open }, { "balance", 100.0f }, { "group", 1.0f } }); const double a = line (x, from, n, 110.0); check ("partial 64 is there, dB", dB (line (x, from, n, 64 * 110.0) / a) > -30.0, dB (line (x, from, n, 64 * 110.0) / a)); check ("partial 65 is not, dB", dB (line (x, from, n, 65 * 110.0) / a) < -100.0, dB (line (x, from, n, 65 * 110.0) / a)); check ("second group: 65 is there and 63 is not, dB apart", dB (line (y, from, n, 65 * 110.0) / line (y, from, n, 63 * 110.0)) > 90.0, dB (line (y, from, n, 65 * 110.0) / line (y, from, n, 63 * 110.0))); }

    // The dials.
    for (const float v : { -100.0f, 100.0f }) { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "even-odd", v } }); const double even = line (x, from, n, 440.0), odd = line (x, from, n, 550.0); check (v > 0 ? "all odd: partial 5 over 4, dB" : "all even: partial 4 over 5, dB", (v > 0 ? dB (odd / even) : dB (even / odd)) > 60.0, v > 0 ? dB (odd / even) : dB (even / odd)); }
    { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "tilt", -6.0f } }); const double d = dB (line (x, from, n, 1760.0) / line (x, from, n, 880.0)); check ("tilt of -6 on a saw: dB from partial 8 to 16 (-12.04)", std::abs (d + 12.04) < 0.15, d); }
    { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "comb", 100.0f }, { "comb-space", 4.0f } }); const double d = dB (line (x, from, n, 330.0) / line (x, from, n, 550.0) * 3.0 / 5.0); check ("comb of 4: partial 3 is gone, 5 stays, dB", d < -60.0, d); }
    { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "bright", 8.0f } }); const double d = dB (line (x, from, n, 880.0) / line (x, from, n, 110.0) * 8.0); check ("brightness 8: partial 8 is halved, dB", std::abs (d + 6.02) < 0.1, d); }
    { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "stretch", 10.0f } }); const double r = 8.0 * std::sqrt ((1.0 + 0.004 * 64.0) / 1.004); check ("stretch: partial 8 lies where a stiff string has it, dB against where it was", dB (line (x, from, n, 110.0 * r) / line (x, from, n, 880.0)) > 60.0, r); }
    { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "slope", 5.0f } }); const auto fall = [&] (int k) { return dB (line (x, sec * 3 / 5, 8192, 110.0 * k) / line (x, sec / 5, 8192, 110.0 * k)) / 0.4; }; check ("highs die first: partial 9 falls 26 dB a second (theory)", std::abs (fall (9) + 26.06) < 0.7, fall (9)); check ("and the first one not at all", std::abs (fall (1)) < 0.05, fall (1)); }

    // The formant filter keeps its place in hertz; with key follow it goes along; the shift is in semitones.
    { const auto peak = [&] (const Set& s, int note) { auto x = tone (with ({ { "sound", saw }, { "morph", 100.0f }, { "ff-shape", 7.0f }, { "ff-depth", 100.0f }, { "ff-env", 0.0f }, { "ff-lfo", 0.0f } }, s), note); double at = 0.0, e = 0.0; for (int k = 1; k <= 64; ++k) { const double a = line (x, from, n, hertz (note) * k) * k; e += a * a; at += a * a * std::log2 (hertz (note) * k); } return std::exp2 (at / e); };
      const double a = peak ({}, 33), b = peak ({}, 40), c = peak ({ { "ff-bias", 12.0f } }, 33); check ("formant peak, key A1, Hz (1300)", std::abs (12.0 * std::log2 (a / 1300.0)) < 1.0, a); check ("the same on key E2", std::abs (12.0 * std::log2 (b / a)) < 0.5, b); check ("twelve semitones up", std::abs (12.0 * std::log2 (c / a) - 12.0) < 0.7, c);
      const double d = peak ({ { "ff-key", 100.0f } }, 36), e = peak ({ { "ff-key", 100.0f } }, 43); check ("following the key: semitones for seven", std::abs (12.0 * std::log2 (e / d) - 7.0) < 0.5, 12.0 * std::log2 (e / d)); }
    { auto fx = make (with (plain, { { "sound", open }, { "ff-shape", 7.0f }, { "ff-depth", 100.0f }, { "ff-env", 0.0f }, { "ff-lfo", 12.0f }, { "ff-speed", 2.0f } })); float lo = 99.0f, hi = -99.0f; play (*fx, { { 0, on (45) } }, 256); for (int i = 0; i < 200; ++i) { play (*fx, {}, 256); lo = std::min (lo, fx->readout (2)); hi = std::max (hi, fx->readout (2)); } check ("its LFO moves it by 12 semitones to each side", std::abs (hi - 12.0f) < 0.2f && std::abs (lo + 12.0f) < 0.2f, hi - lo); }

    // Courses: with the brass the upper partials come later; the swarm goes up and down for good; bells end by themselves.
    { const auto x = tone ({ { "sound", (float) soundOf ("Late brass") } }); const auto half = [&] (int k) { const double end = line (x, sec / 2, 4096, 110.0 * k); for (int at = 0; at < sec / 2; at += 96) if (line (x, at, 2048, 110.0 * k) > 0.5 * end) return (at + 1024) * 1000.0 / kRate; return 999.0; }; const double a = half (2), b = half (16); check ("late brass: partial 16 is half there later than partial 2, ms", b - a > 40.0 && b - a < 120.0, b - a); }
    { const auto x = tone ({ { "sound", (float) soundOf ("Breathing swarm") } }, 45, 5 * sec); double lo = 1.0, hi = 0.0; for (int at = 3 * sec; at < 5 * sec - 4096; at += 1024) { const double a = line (x, at, 4096, 550.0); lo = std::min (lo, a); hi = std::max (hi, a); } check ("breathing swarm: partial 5 after three seconds still moves, dB", dB (hi / lo) > 12.0, dB (hi / lo)); }
    { auto fx = make ({ { "sound", (float) soundOf ("Glass bells") }, { "part-time", 50.0f } }); play (*fx, { { 0, on (69) } }, 12 * sec); const auto x = play (*fx, {}, sec / 10); double p = 0.0; for (const float v : x) p = std::max (p, (double) std::abs (v)); check ("a bell with its key held ends by itself: silence after 12 s", p == 0.0, p); }

    // Nothing folds: a full list on high keys. Loudest line below 20 kHz that is no partial.
    { double worst = -300.0; for (const int note : { 72, 84, 96, 105 }) { const auto x = tone ({ { "sound", saw }, { "morph", 100.0f }, { "tilt", 6.0f } }, note); const size_t m = 32768; std::vector<std::complex<double>> y (m); for (size_t i = 0; i < m; ++i) { const double p = 2.0 * kPi * (double) i / (double) m; y[i] = (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p)) * x[(size_t) sec / 4 + i]; } transform (y); double top = 0.0, other = 0.0; const double bin = kRate / (double) m, hz = hertz (note); for (size_t k = 8; (double) k * bin < 20000.0; ++k) { const double f = (double) k * bin, d = std::abs (f - hz * std::round (f / hz)) / bin, a = std::abs (y[k]); (d < 6.0 ? top : other) = std::max (d < 6.0 ? top : other, a); } worst = std::max (worst, dB (other / top)); } check ("folding up to A7 with +6 dB per octave, dB", worst < -90.0, worst); }

    // Clicks: sines, so that every corner shows.
    { const Set sine = with (plain, { { "sound", saw }, { "attack", 5.0f }, { "release", 60.0f } }); auto fx = make (sine); std::vector<At> w; int k = 0; for (const int note : { 45, 47, 48, 50, 52, 53, 55, 57, 45, 47, 48, 50 }) w.push_back ({ 6000 * ++k, on (note) }); const auto x = play (*fx, w, 6000 * 14); const double steady = bend2 (x, 6000 * 9 - 3000, 6000 * 9 - 10), steal = bend2 (x, 6000 * 9, 6000 * 13); check ("keys nine to twelve take a voice without a click, bend against the steady chord", steal < 3.0 * steady, steal / steady);
      auto fy = make (sine); auto y = play (*fy, { { 0, on (57) } }, sec / 2); const double calm = bend2 (y, sec / 4, sec / 2); double most = 0.0; for (const auto& s : std::vector<Set> { { { "tilt", -12.0f } }, { { "tilt", 0.0f } }, { { "ff-depth", 100.0f } }, { { "ff-shape", 5.0f } }, { { "ff-bias", 20.0f } }, { { "harm-low", -20.0f } }, { { "harm-low", 0.0f } }, { { "width", 100.0f } } }) { set (*fy, s); y = play (*fy, {}, sec / 4); most = std::max (most, bend2 (y, 0, sec / 8)); } check ("turning dials while a key is down, bend against the steady sine", most < 4.0 * calm, most / calm); }

    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
