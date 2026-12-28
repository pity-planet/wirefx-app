// Attack and Air: are the seven structures what was published, is the saw made from the square, do attack and
// sustain come apart and go together again? With --table: loudness of every sound, to level them.
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/effects/synth/AttackAndAir.cpp"

#include <complex>
#include <cstdio>
#include <cstring>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0;
void check (const std::string& what, bool ok, double value) { ++checks; if (! ok) ++bad; std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), value); }
struct At { double at; NoteEvent e; };
NoteEvent event (NoteEvent::Kind k, int note, float v) { NoteEvent e; e.kind = k; e.note = (unsigned char) note; e.value = v; return e; }
NoteEvent on (int note, float v = 0.8f) { return event (NoteEvent::Kind::on, note, v); }
struct Player
{
    Registry registry; std::unique_ptr<Effect> fx; const EffectInfo* info = nullptr;
    Player() { synth::addAttackAndAir (registry); info = &registry.all().front()->info; fx = registry.all().front()->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info->params.size(); ++i) fx->setParameter ((int) i, info->params[i].def); }
    Player& set (const std::string& id, double v) { for (size_t i = 0; i < info->params.size(); ++i) if (info->params[i].id == id) { fx->setParameter ((int) i, (float) v); return *this; } check ("no dial called " + id, false, 0); return *this; }
    // One tone alone and nothing behind it.
    Player& bare() { return set ("key-mode", 1).set ("chorus", 1).set ("reverb", 1).set ("colour", 0).set ("lfo-depth", 0).set ("pitch-env", 0); }
    std::vector<float> play (const std::vector<At>& what, double seconds, std::vector<float>* right = nullptr)
    {
        fx->reset(); const int total = (int) (seconds * kRate); std::vector<float> l ((size_t) total), r ((size_t) total); size_t next = 0; std::vector<NoteEvent> n;
        for (int at = 0; at < total; at += 256) { const int m = std::min (256, total - at); n.clear(); while (next < what.size() && what[next].at * kRate < at + m) { n.push_back (what[next].e); n.back().offset = std::max (0, (int) (what[next].at * kRate) - at); ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = m; b.notes = n.data(); b.numNotes = (int) n.size(); fx->process (b); }
        if (right != nullptr) *right = r; return l;
    }
};
double db (double v) { return 20.0 * std::log10 (v + 1e-12); }
double rms (const std::vector<float>& x, double a, double b) { double s = 0.0; const size_t i0 = (size_t) (a * kRate), i1 = std::min (x.size(), (size_t) (b * kRate)); for (size_t i = i0; i < i1; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, i1 - i0)); }
double window (double t) { const double a = 6.283185307179586 * t; return 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a); }
// Level of one line, from `at` seconds on.
double line (const std::vector<float>& x, double hz, double at = 0.4, size_t n = 24000) { std::complex<double> s; const size_t from = (size_t) (at * kRate); for (size_t i = 0; i < n; ++i) s += (double) x[from + i] * window ((double) i / (double) n) * std::polar (1.0, -6.283185307179586 * hz * (double) i / kRate); return std::abs (s) * 2.0 / (0.35875 * (double) n); }
// Everything below 18 kHz that is no multiple of hz: the loudest line, and all of it together, against the whole.
std::pair<double, double> foreign (const std::vector<float>& x, double hz)
{
    const size_t n = 9600, from = (size_t) (0.5 * kRate); double worst = 0.0, all = 0.0, whole = 0.0; std::vector<double> w (n); for (size_t i = 0; i < n; ++i) { w[i] = x[from + i] * window ((double) i / (double) n); whole += (double) x[from + i] * x[from + i]; } whole = std::sqrt (whole / (double) n);
    for (double f = 60.0; f < 18000.0; f += 5.0) { if (std::abs (f - hz * std::round (f / hz)) < 32.0) continue; std::complex<double> s, r = 1.0; const auto turn = std::polar (1.0, -6.283185307179586 * f / kRate); for (size_t i = 0; i < n; ++i) { s += w[i] * r; r *= turn; } const double a = std::abs (s) * 2.0 / (0.35875 * (double) n); worst = std::max (worst, a); all += 0.5 * a * a / 2.004; }
    return { db (worst / 1.4142 / whole), db (std::sqrt (all) / whole) };
}
double most (const std::vector<float>& a, const std::vector<float>& b, const std::vector<float>* c = nullptr) { double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::abs ((double) a[i] - b[i] - (c != nullptr ? (*c)[i] : 0.0f))); return d; }
double top (const std::vector<float>& x) { double p = 1e-12; for (const float v : x) p = std::max (p, (double) std::abs (v)); return p; }
double clicks (const std::vector<float>& x) { dsp::Biquad a, b; a.highpass (kRate, 7000, 0.54); b.highpass (kRate, 7000, 1.31); double p = 0.0; for (const float v : x) p = std::max (p, std::abs (b.process (a.process (v)))); return p; }
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "--table") == 0)
    {
        for (int s = 0; s < 16; ++s) { Player p; p.set ("sound", s); std::vector<float> r, r2; const auto l = p.play ({ { 0, on (57) } }, 4.0, &r), c = p.play ({ { 0, on (48) }, { 0, on (55) }, { 0, on (60) }, { 0, on (64) } }, 4.0, &r2); const auto both = [] (const auto& a, const auto& b) { return db (std::sqrt (0.5 * (rms (a, 0.1, 3) * rms (a, 0.1, 3) + rms (b, 0.1, 3) * rms (b, 0.1, 3)))); };
            double alike = 0.0, a = 1e-12, b = 1e-12; for (size_t i = 0; i < c.size(); ++i) { alike += (double) c[i] * r2[i]; a += (double) c[i] * c[i]; b += (double) r2[i] * r2[i]; } p.set ("tone-balance", -50); const double up = both (p.play ({ { 0, on (57) } }, 3.2, &r), r); p.set ("tone-balance", 50); const double lo = both (p.play ({ { 0, on (57) } }, 3.2, &r), r);
            std::printf ("%-18s one key %6.1f  chord %6.1f dBFS  peak %.2f  alike %.2f  upper %6.1f lower %6.1f\n", p.info->params[0].choices[(size_t) s].c_str(), both (l, r), both (c, r2), top (c), alike / std::sqrt (a * b), up, lo); }
        return 0;
    }
    // The list of structures. A synthesised partial hears the filter, an attack wave does not; a ring makes sum and difference.
    { const char* first = "SSPPSPP"; const char* second = "SSSSPPP"; const bool ring[] { false, true, false, true, true, false, true };
      for (int s = 1; s <= 7; ++s)
      {
          const auto with = [&] (double balance, double cutoff, double coarse) { Player p; p.bare().set ("sound", 14).set ("upper-structure", s).set ("upper-attack", 1 + synth::aGlass).set ("partial-balance", balance).set ("cutoff", cutoff).set ("partial2-coarse", coarse).set ("velocity", 0); return p.play ({ { 0, on (57) } }, 1.0); };
          const double one = most (with (-50, 0, 0), with (-50, -30, 0)); check ("structure " + std::to_string (s) + ": partial 1 is " + (first[s - 1] == 'S' ? "synthesised" : "an attack wave") + ": the filter changes it by", (one > 1e-3) == (first[s - 1] == 'S'), one);
          const double diff = db (line (with (50, 20, 7), 220.0 * (std::exp2 (7.0 / 12.0) - 1.0), 0.03, 14400) / (rms (with (50, 20, 7), 0.03, 0.33) + 1e-9)); check ("structure " + std::to_string (s) + ": partial 2 " + (ring[s - 1] ? "as a ring: " : "as itself: ") + "difference tone, dB", ring[s - 1] ? diff > -20.0 : diff < -35.0, diff);
          if (! ring[s - 1]) { const double two = most (with (50, 0, 0), with (50, -30, 0)); check ("structure " + std::to_string (s) + ": partial 2 is " + (second[s - 1] == 'S' ? "synthesised" : "an attack wave") + ": the filter changes it by", (two > 1e-3) == (second[s - 1] == 'S'), two); }
      } }
    // The owner's demonstration: each partial alone, and together again.
    { Player p; p.bare().set ("sound", 2); const auto both = p.play ({ { 0, on (57) } }, 2.0); p.set ("partial-balance", -50); const auto attack = p.play ({ { 0, on (57) } }, 2.0); p.set ("partial-balance", 50); const auto rest = p.play ({ { 0, on (57) } }, 2.0); check ("attack alone plus sustain alone is both together, largest difference", most (both, attack, &rest) < 1e-5, most (both, attack, &rest)); check ("the attack is over after its 0.6 s, dB against its beginning", db (rms (attack, 0.8, 1.9) / rms (attack, 0, 0.2)) < -100.0, db (rms (attack, 0.8, 1.9) / rms (attack, 0, 0.2))); check ("the sustain is not", db (rms (rest, 0.7, 1.9) / rms (rest, 0, 0.2)) > -30.0, db (rms (rest, 0.7, 1.9) / rms (rest, 0, 0.2))); }
    // Square times cosine: harmonic m of the saw comes out as 4m / (4mm - 1), not 1 / m.
    { const auto saw = [] (double width) { Player p; p.bare().set ("sound", 14).set ("wave", 2).set ("cutoff", 48).set ("resonance", -30).set ("partial-balance", -50).set ("eq-low", -1).set ("pulse-width", width); return p.play ({ { 0, on (45) } }, 1.2); }; const double f = 110.0 * std::exp2 (0.06 / 12.0); const auto x = saw (0); double worst = 0.0; for (int m = 2; m <= 12; ++m) worst = std::max (worst, std::abs (db (line (x, m * f) / line (x, f)) - db ((4.0 * m / (4.0 * m * m - 1.0)) / (4.0 / 3.0)))); check ("saw from the square: harmonics 2 to 12 against 4m / (4mm - 1), dB", worst < 0.4, worst);
      check ("no octave below while the pulse is even, dB", db (line (x, 0.5 * f) / line (x, f)) < -60.0, db (line (x, 0.5 * f) / line (x, f))); const auto y = saw (50); check ("an uneven pulse lets the octave below in, dB", db (line (y, 0.5 * f) / line (y, f)) > -15.0, db (line (y, 0.5 * f) / line (y, f))); }
    // Folding and grain on C6.
    for (int w = 1; w <= 2; ++w) { Player p; p.bare().set ("sound", 14).set ("wave", w).set ("cutoff", 48).set ("partial-balance", -50); const double f = 1046.502 * std::exp2 (0.06 / 12.0); const auto [worst, all] = foreign (p.play ({ { 0, on (84) } }, 1.0), f); check (std::string ("folding on C6, ") + (w == 1 ? "square" : "saw") + ", dB", worst < -60.0, worst); }
    { Player p; p.bare().set ("sound", 3).set ("upper-structure", 2).set ("wave", 2).set ("cutoff", 48).set ("partial2-coarse", 5).set ("partial-balance", 50).set ("decay", 60); const auto [worst, all] = foreign (p.play ({ { 0, on (84) } }, 1.0), 1046.502); check ("folding on C6, ring of a saw and a saw an octave higher, dB", worst < -60.0, worst); }
    { double before = -200.0; for (int c = 0; c < 3; ++c) { Player p; p.bare().set ("sound", 14).set ("partial-balance", -50).set ("colour", c); const double f = 440.0 * std::exp2 (0.06 / 12.0); const auto [worst, all] = foreign (p.play ({ { 0, on (69) } }, 1.0), f); const bool ok = c == 0 ? all < -70.0 : c == 1 ? all > -72.0 && all < -50.0 : all > before + 10.0; check (std::string ("grain, all of it below 18 kHz, ") + p.info->params[34].choices[(size_t) c] + ", dB", ok, all); before = all; } }
    { Player p; p.bare().set ("sound", 14).set ("partial-balance", -50); const double loud = rms (p.play ({ { 0, on (57) } }, 0.5), 0.2, 0.5); (void) loud; std::vector<At> chord; for (int i = 0; i < 16; ++i) chord.push_back ({ 0.001 * i, on (40 + 3 * i) }); const auto x = p.play (chord, 1.2); double least = 1e9; for (int i = 0; i < 16; ++i) least = std::min (least, line (x, synth::hertz (40 + 3 * i) * std::exp2 (0.06 / 12.0)) ); check ("one tone: sixteen keys sound together, the weakest at dBFS", db (least) > -60.0, db (least)); p.set ("key-mode", 0).set ("tone-balance", -50); const auto y = p.play (chord, 1.2); check ("two tones: eight, the first key is gone, dBFS", db (line (y, synth::hertz (40) * std::exp2 (0.06 / 12.0))) < -75.0, db (line (y, synth::hertz (40) * std::exp2 (0.06 / 12.0)))); }
    // Attack waves: none is another one, all are alive.
    { double alike = 0.0; std::string who; std::vector<std::vector<float>> all; for (int a = 0; a < synth::numAttacks; ++a) { Player p; p.bare().set ("sound", 2).set ("upper-attack", 1 + a).set ("partial-balance", -50); all.push_back (p.play ({ { 0, on (60) } }, 0.4)); if (top (all.back()) < 0.02) check (std::string ("no sound: ") + synth::kAttackNames[a], false, top (all.back())); }
      for (size_t a = 0; a < all.size(); ++a) for (size_t b = 0; b < a; ++b) { double most_ = 0.0; double pa = 1e-12, pb = 1e-12; for (size_t i = 0; i < 9600; ++i) { pa += (double) all[a][i] * all[a][i]; pb += (double) all[b][i] * all[b][i]; } for (int lag = 0; lag < 184; lag += 2) { double s = 0.0; for (size_t i = 200; i < 9600; ++i) s += (double) all[a][i] * all[b][i - (size_t) lag]; most_ = std::max (most_, std::abs (s) / std::sqrt (pa * pb)); } if (most_ > alike) { alike = most_; who = std::string (synth::kAttackNames[a]) + " and " + synth::kAttackNames[b]; } } check ("28 attack waves, the two most alike are " + who + ", 1 = the same", alike < 0.97, alike); }
    { Player p; p.bare().set ("sound", 14).set ("wave", 1).set ("cutoff", -48).set ("tvf-env", -20).set ("resonance", -30).set ("key-mode", 0); std::vector<At> w; for (int i = 0; i < 24; ++i) w.push_back ({ 0.05 * i, on (36 + 2 * i) }); const auto x = p.play (w, 2.0); check ("24 keys on eight voices, dark: above 7 kHz, dB below the peak", db (clicks (x) / top (x)) < -50.0, db (clicks (x) / top (x))); }
    { Player p; p.bare().set ("sound", 14).set ("portamento", 400); const auto x = p.play ({ { 0, on (45) }, { 0.5, on (57) } }, 1.6); (void) x; const auto y = p.play ({ { 0, on (45) }, { 0.3, event (NoteEvent::Kind::off, 45, 0) }, { 0.9, on (57) } }, 2.4); const double start = line (y, 220.0, 0.9, 2400), end = line (y, 220.0, 1.8, 2400); check ("portamento: the new note is not there at once, dB against later", db (start / end) < -6.0, db (start / end)); }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
