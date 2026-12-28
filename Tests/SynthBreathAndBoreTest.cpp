// What makes Breath and Bore itself: a stopped tube has odd partials and overblows a twelfth, a cone has all of them and
// overblows an octave, lips and jets jump between partials, a string plucked at a quarter lacks its fourth; every sound
// speaks at every key from E1 to C6 in the right register, and one key passes to the next without a new attack.
#include "../Source/dsp/core/Effect.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace mr::synth { void addBreathAndBore (mr::Registry&); }
using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kPi = 3.14159265358979323846; Registry registry; int checks = 0, bad = 0;
void check (const std::string& what, bool ok, double value) { ++checks; if (! ok) { ++bad; std::printf ("FAIL  %s  %.4g\n", what.c_str(), value); } }
double hertz (double n) { return 440.0 * std::exp2 ((n - 69.0) / 12.0); }
using Set = std::map<std::string, float>; using Kind = NoteEvent::Kind;
struct At { int at; Kind kind; int note; float value; };
const EffectInfo& info() { return registry.all()[0]->info; }
int index (const std::string& id) { for (size_t i = 0; i < info().params.size(); ++i) if (info().params[i].id == id) return (int) i; std::printf ("no parameter %s\n", id.c_str()); ++bad; return 0; }
struct Turn { int at; std::string id; float value; };
std::vector<float> play (const Set& set, const std::vector<At>& what, int total, const std::vector<Turn>& turns = {})
{
    auto fx = registry.all()[0]->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info().params.size(); ++i) fx->setParameter ((int) i, info().params[i].def); fx->setParameter (index ("vibrato"), 0.0f); for (const auto& [id, v] : set) fx->setParameter (index (id), v); fx->reset();
    std::vector<float> l ((size_t) total, 0.0f), r = l; size_t next = 0, turn = 0; std::vector<NoteEvent> now;
    for (int at = 0; at < total; at += 64)
    {
        const int n = std::min (64, total - at); now.clear(); while (turn < turns.size() && turns[turn].at < at + n) { fx->setParameter (index (turns[turn].id), turns[turn].value); ++turn; }
        while (next < what.size() && what[next].at < at + n) { NoteEvent e; e.kind = what[next].kind; e.note = (unsigned char) what[next].note; e.value = what[next].value; e.offset = what[next].at - at; now.push_back (e); ++next; }
        Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); fx->process (b);
    }
    return l;
}
std::vector<At> key (int note, float hard = 0.8f) { return { { 0, Kind::on, note, hard } }; }
double level (const std::vector<float>& x, int from, int n) { double s = 0.0; for (int i = from; i < from + n; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return 10.0 * std::log10 (s / n + 1e-18); }
double alike (const std::vector<float>& x, int from, int n, int lag) { double s = 0, a = 0, b = 0; for (int i = 0; i < n; ++i) { const double u = x[(size_t) (from + i)], v = x[(size_t) (from + i + lag)]; s += u * v; a += u * u; b += v * v; } return s / std::sqrt (a * b + 1e-20); }
double pitch (const std::vector<float>& x, int from, int n, double want, double* how = nullptr)
{
    const int lo = std::max (4, (int) (kRate / want / 1.06)), hi = (int) std::ceil (kRate / want * 1.06); std::vector<double> c; for (int lag = lo; lag <= hi; ++lag) c.push_back (alike (x, from, n, lag));
    const int i = (int) (std::max_element (c.begin(), c.end()) - c.begin()); double at = lo + i; if (how != nullptr) *how = c[(size_t) i]; if (i > 0 && i + 1 < (int) c.size()) { const double p = c[(size_t) i - 1], q = c[(size_t) i], r = c[(size_t) i + 1], d = p - 2 * q + r; if (std::abs (d) > 1e-12) at += 0.5 * (p - r) / d; } return kRate / at;
}
struct Lines      // power at the partials of a note, in dB, and the strongest line that is none of them
{
    std::vector<double> p; double other = -200.0, centre = 0.0;
    Lines (const std::vector<float>& x, int from, double f0)
    {
        const size_t N = 16384; std::vector<std::complex<double>> a (N); for (size_t i = 0; i < N; ++i) { const double t = 2.0 * kPi * (double) i / N; a[i] = x[(size_t) from + i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)); }
        for (size_t i = 1, j = 0; i < N; ++i) { size_t b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
        for (size_t len = 2; len <= N; len <<= 1) { const auto w = std::polar (1.0, -2.0 * kPi / (double) len); for (size_t i = 0; i < N; i += len) { std::complex<double> q = 1.0; for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * q; a[i + k] = u + v; a[i + k + len / 2] = u - v; q *= w; } } }
        double top = 1e-30, sum = 0, weighted = 0; for (size_t k = 8; k < N / 2; ++k) { const double e = std::norm (a[k]); top = std::max (top, e); sum += std::sqrt (e); weighted += std::sqrt (e) * (double) k * kRate / N; } centre = weighted / (sum + 1e-30);
        for (int h = 1; h <= 12 && h * f0 < 20000.0; ++h) { const int c = (int) std::round (h * f0 * N / kRate); double e = 1e-30; for (int k = c - 4; k <= c + 4; ++k) e = std::max (e, std::norm (a[(size_t) k])); p.push_back (10.0 * std::log10 (e / top)); }
        for (size_t k = 12; k < N / 2; ++k) { const double at = (double) k * kRate / N / f0; if (std::abs (at - std::round (at)) * f0 > 25.0) other = std::max (other, 10.0 * std::log10 (std::norm (a[k]) / top + 1e-30)); }
    }
};
// Which partial of the key is heard: the shortest repetition.
int partial (const std::vector<float>& x, int from, double f0) { int best = 0; for (int k = 1; k <= 6; ++k) { double top = -1.0; const double lag = kRate / f0 / k; for (int l = (int) (lag * 0.975); l <= (int) std::ceil (lag * 1.025); ++l) top = std::max (top, alike (x, from, 6000, l)); if (top > 0.97) best = k; } return best; }
} // namespace

int main (int argc, char** argv)
{
    synth::addBreathAndBore (registry); const auto& sounds = info().params[0].choices;
    if (argc > 1 && std::string (argv[1]) == "--tune") { for (size_t s = 0; s < sounds.size(); ++s) { std::printf ("%-18s", sounds[s].c_str()); for (int n = 28; n <= 88; n += 6) std::printf (" %6.1f", 1200.0 * std::log2 (pitch (play ({ { "sound", (float) s }, { "ear", 0.0f }, { "noise", -100.0f } }, key (n), 60000), 40000, 9000, hertz (n)) / hertz (n))); std::printf ("\n"); } return 0; }
    const auto sound = [&] (const char* name) { for (size_t i = 0; i < sounds.size(); ++i) if (sounds[i] == name) return (float) i; std::printf ("no sound %s\n", name); ++bad; return 0.0f; };
    check ("at least twelve sounds of its own", sounds.size() >= 12, (double) sounds.size());

    double worst = 0.0, slowest = 0.0; int spoken = 0, silent = 0;                  // every sound at every fourth key, soft and loud
    for (size_t s = 0; s < sounds.size(); ++s) for (int n = 28; n <= 84; n += 4) for (const float hard : { 0.2f, 0.9f })
    {
        const auto x = play ({ { "sound", (float) s }, { "noise", -100.0f } }, key (n, hard), 60000); double how = 0.0; const double got = pitch (x, 40000, 9000, hertz (n), &how), cents = 1200.0 * std::log2 (got / hertz (n)); const std::string who = sounds[s] + " key " + std::to_string (n) + (hard < 0.5f ? " soft" : " loud");
        const bool finger = sounds[s] == "Plucked Gut" || sounds[s] == "Struck Pipe"; const double loud = level (x, finger ? 1000 : 40000, 6000); ++spoken; if (loud < -50.0) ++silent; check (who + ": sounds, dB", loud > -50.0, loud); check (who + ": repeats with the period", how > 0.9, how); check (who + ": in tune within 12 cents", std::abs (cents) < 12.0, cents); worst = std::max (worst, std::abs (cents));
        const Lines l (x, 40000, got); double all = 0, odd = 0, third = 0; for (size_t k = 0; k < l.p.size(); ++k) { const double e = std::pow (10.0, l.p[k] / 10.0); all += e; if (k % 2 == 0) odd += e; if ((k + 1) % 3 != 0) third += e; } check (who + ": in its own register", odd > 2.0e-4 * all && third > 2.0e-4 * all, 10.0 * std::log10 (std::min (odd, third) / all));
        const double full = level (x, 40000, 6000); for (int i = 0; i < 48000; i += 96) if (level (x, i, (int) (2.0 * kRate / hertz (n))) > full - 6.0) { slowest = std::max (slowest, i / 48.0); break; }
    }
    std::printf ("      %d notes, %d silent, worst %.1f cents, slowest to speak %.0f ms\n", spoken, silent, worst, slowest);

    const float tube = sound ("Clear Cylinder"), wide = sound ("Wide Cone"), brass = sound ("Bright Lips"), flute = sound ("Silver Edge"), fiddle = sound ("Bowed Gut"), pluck = sound ("Plucked Gut");
    {   // Stopped cylinder against cone
        const auto a = play ({ { "sound", tube }, { "noise", -100.0f } }, key (52), 60000), b = play ({ { "sound", wide }, { "noise", -100.0f } }, key (52), 60000); const Lines p (a, 40000, hertz (52)), q (b, 40000, hertz (52));
        check ("a stopped tube: second partial below the first and third, dB", std::max (p.p[1], p.p[3]) < std::min (p.p[0], p.p[2]) - 12.0, std::max (p.p[1], p.p[3]) - std::min (p.p[0], p.p[2])); check ("a cone: second partial there, dB", q.p[1] > -15.0, q.p[1]);
        std::printf ("      partials 1-6 of the tube %.0f %.0f %.0f %.0f %.0f %.0f, of the cone %.0f %.0f %.0f %.0f %.0f %.0f dB\n", p.p[0], p.p[1], p.p[2], p.p[3], p.p[4], p.p[5], q.p[0], q.p[1], q.p[2], q.p[3], q.p[4], q.p[5]);
    }
    for (const int n : { 57, 64, 69 })                                              // overblown
    {
        const double f = hertz (n); const auto at = [&] (float s, float o) { return partial (play ({ { "sound", s }, { "overblow", o }, { "noise", -100.0f } }, key (n), 60000), 40000, f); }; const std::string k = " key " + std::to_string (n);
        check ("a stopped tube overblows the twelfth," + k, at (tube, 40) == 3, at (tube, 40)); check ("a cone the octave," + k, at (wide, 40) == 2, at (wide, 40)); check ("a jet the octave," + k, at (flute, 50) == 2, at (flute, 50)); check ("a jet then the twelfth," + k, at (flute, 100) == 3, at (flute, 100)); check ("lips the octave," + k, at (brass, 50) == 2, at (brass, 50)); check ("lips then the twelfth," + k, at (brass, 100) == 3, at (brass, 100)); check ("a touched string the octave," + k, at (fiddle, 50) == 2, at (fiddle, 50));
    }
    {   // Plucked at a quarter of its length the fourth partial has a node there: place 0.18 times 2 to the 0.474
        const auto x = play ({ { "sound", pluck }, { "place", 47.4f }, { "embouchure", 60.0f }, { "body", 1.0f } }, key (45), 40000); const Lines l (x, 3000, hertz (45)); check ("a string plucked at a quarter lacks its fourth, dB", l.p[3] < std::min (l.p[2], l.p[4]) - 15.0, l.p[3] - std::min (l.p[2], l.p[4]));
    }
    for (size_t s = 0; s < sounds.size(); ++s)                                      // from key to key in a legato, and in the bow too
    {
        if (sounds[s] == "Plucked Gut" || sounds[s] == "Struck Pipe") continue;
        for (const int to : { 59, 62, 55 }) { const auto x = play ({ { "sound", (float) s }, { "noise", -100.0f } }, { { 0, Kind::on, 57, 0.8f }, { 36000, Kind::on, to, 0.8f } }, 72000); const double before = level (x, 28000, 6000); double low = 0.0; for (int i = 35500; i < 46000; i += 120) low = std::min (low, level (x, i, 700) - before); double how = 0.0; const double cents = 1200.0 * std::log2 (pitch (x, 56000, 8000, hertz (to), &how) / hertz (to)); check (sounds[s] + ": legato 57 to " + std::to_string (to) + " keeps sounding, dB", low > -12.0, low); check (sounds[s] + ": and arrives, cents", how > 0.9 && std::abs (cents) < 15.0, cents); }
    }
    {   // Breath: none, no sound; more, louder. A reed starts only above a third of the pressure that shuts it, so a mere trace of breath is silent
        const auto blown = [&] (float how) { return level (play ({ { "sound", tube }, { "breathfrom", 2.0f }, { "noise", -100.0f } }, { { 0, Kind::breath, 0, how }, { 1, Kind::on, 57, 0.9f } }, 48000), 30000, 9000); };
        check ("no breath, no sound, dB", blown (0.0f) < -120.0, blown (0.0f)); check ("a trace of breath does not start the reed, dB", blown (0.04f) < -60.0, blown (0.04f)); const double a = blown (0.2f), b = blown (0.5f), c = blown (1.0f); check ("more breath is louder, dB", a > -50.0 && b > a + 2.0 && c > b + 2.0, c - a);
    }
    {   // Lip: loose is lower, and the ear puts it right
        const auto cents = [&] (float lip, float ear) { return 1200.0 * std::log2 (pitch (play ({ { "sound", tube }, { "embouchure", lip }, { "ear", ear }, { "noise", -100.0f } }, key (69), 60000), 44000, 9000, 440.0) / 440.0); }; const double loose = cents (-80, 0), held = cents (-80, 100); check ("a loose lip is flat, cents", loose < -5.0, loose); check ("the ear puts it right, cents", std::abs (held) < 3.0, held);
        std::printf ("      a loose lip: %.1f cents, with the ear %.1f\n", loose, held);
    }
    {   // Growl: side lines at its rate; losses: darker; scream: no longer a note
        const Lines g (play ({ { "sound", wide }, { "growl", 70.0f }, { "growlrate", 40.0f }, { "noise", -100.0f } }, key (57), 60000), 40000, 220.0), plain (play ({ { "sound", wide }, { "noise", -100.0f } }, key (57), 60000), 40000, 220.0), dark (play ({ { "sound", wide }, { "absorption", 90.0f }, { "noise", -100.0f } }, key (57), 60000), 40000, 220.0), wild (play ({ { "sound", wide }, { "scream", 90.0f }, { "noise", -100.0f } }, key (57), 60000), 40000, 220.0);
        check ("growl puts lines between the partials, dB", g.other > plain.other + 20.0, g.other - plain.other); check ("absorption takes the top away", dark.centre < 0.85 * plain.centre, dark.centre / plain.centre); check ("a scream leaves the note, dB", wild.other > plain.other + 25.0, wild.other - plain.other);
    }
    double fold = -200.0; for (size_t s = 0; s < sounds.size(); ++s)                // folding at C6
    {
        const auto x = play ({ { "sound", (float) s }, { "noise", -100.0f } }, key (84), 60000); if (sounds[s] == "Struck Pipe") continue; const Lines l (x, 40000, pitch (x, 40000, 9000, hertz (84))); fold = std::max (fold, l.other); check (sounds[s] + " at C6: strongest line that is no partial, dB", l.other < -55.0, l.other); if (l.other > -65.0) std::printf ("      %-17s at C6: strongest line that is no partial %.0f dB\n", sounds[s].c_str(), l.other);
    }
    {   // Turning anything while a note sounds: no step larger than the wave itself makes (a scream and the level may)
        const auto steep = [] (const std::vector<float>& x, int a, int b) { double m = 0.0; for (int i = a; i < b; ++i) m = std::max (m, (double) std::abs (x[(size_t) i] - x[(size_t) i - 1])); return m; };
        for (const auto& p : info().params) { if (p.id == "scream" || p.id == "level") continue; const auto x = play ({ { "sound", flute }, { "noise", -100.0f } }, key (57), 60000, { { 30000, p.id, p.max }, { 40000, p.id, p.min } }); const double calm = steep (x, 24000, 30000), after = std::max (steep (x, 50000, 60000), calm), at = std::max (steep (x, 30000, 30600), steep (x, 40000, 40600)); check ("turning " + p.id + ": largest step against the wave's own", at < 6.0 * after + 0.02, at / after); }
    }
    {   // Two keys, two columns; and any thing on any column stays in bounds
        const auto x = play ({ { "sound", tube }, { "voices", 1.0f }, { "noise", -100.0f } }, { { 0, Kind::on, 57, 0.8f }, { 100, Kind::on, 64, 0.8f } }, 60000); const Lines a (x, 40000, hertz (57)), b (x, 40000, hertz (64)); check ("two keys sound together, dB", a.p[0] > -12.0 && b.p[0] > -12.0, std::min (a.p[0], b.p[0]));
        for (int e = 1; e <= 6; ++e) for (int c = 1; c <= 3; ++c) for (const float v : { -100.0f, 100.0f }) { const auto y = play ({ { "exciter", (float) e }, { "column", (float) c }, { "pressure", v }, { "embouchure", -v }, { "damping", -v }, { "place", v }, { "throat", 100.0f } }, { { 0, Kind::on, 40, 1.0f }, { 12000, Kind::on, 76, 1.0f } }, 30000); double top = 0.0; bool fine = true; for (const float s : y) { fine = fine && std::isfinite (s); top = std::max (top, (double) std::abs (s)); } check ("driven by " + std::to_string (e) + " on column " + std::to_string (c) + " stays in bounds", fine && top < 1.5, top); }
    }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
