// The Faux Tape Echo: what the maker prints about it, in numbers, and what a memory of single bits has to do.
#include "DelayTestTools.h"

using namespace delaytest;

namespace
{
constexpr double kRate = 48000.0;
struct Reel
{
    mr::Registry registry; const mr::EffectDef* def = nullptr; std::unique_ptr<mr::Effect> fx;
    Reel() { mr::registerDelay (registry); def = registry.find ("delay.saltreel"); if (def == nullptr) { std::puts ("FAIL  no delay.saltreel"); std::exit (1); } fx = def->create(); fx->prepare (kRate, 512); set ("rate", 0).set ("depth", 0).set ("repeats", 0).set ("tone", 10); }
    Reel& set (const std::string& id, double v) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); return *this; } std::printf ("FAIL  no control %s\n", id.c_str()); std::exit (1); }
    Signal run (const Signal& x, bool fresh = true, double bpm = 120.0) { if (fresh) fx->reset(); auto l = x, r = x; for (size_t i = 0; i < l.size(); i += 256) { mr::Block b; b.left = &l[i]; b.right = &r[i]; b.numSamples = (int) std::min<size_t> (256, l.size() - i); b.transport.bpm = bpm; fx->process (b); } return l; }
    // The echo alone.
    Signal echo (const Signal& x) { auto y = run (x); for (size_t i = 0; i < y.size(); ++i) y[i] -= x[i]; return y; }
};
double loud (const Signal& s, size_t from, size_t to) { double e = 0.0; for (size_t i = from; i < to; ++i) e += (double) s[i] * s[i]; return 10.0 * std::log10 (e / (double) (to - from) + 1.0e-20); }
// When the echo of a short tone begins, in ms.
double arrives (Reel& u) { const auto y = u.echo (burst (72000, kRate, 600.0, 0.1, 0, 960, 240)); double best = 0.0; int at = 0; for (int i = 0; i + 960 < (int) y.size(); i += 24) { double e = 0.0; for (int k = 0; k < 960; ++k) e += (double) y[(size_t) (i + k)] * y[(size_t) (i + k)]; if (e > best) { best = e; at = i; } } return at / 48.0; }
// Everything in the echo of a tone that is not the tone, in dB.
double grain (Reel& u, double hz) { const Signal x = sine (120000, kRate, hz, 0.1); const auto y = u.echo (x); Complex c; for (size_t i = 72000; i < 120000; ++i) c += (double) y[i] * std::polar (1.0, -2.0 * kPi * hz * (double) i / kRate); const double own = 2.0 * std::norm (c / 48000.0), all = std::pow (10.0, 0.1 * loud (y, 72000, 120000)); return 10.0 * std::log10 (std::max (all - own, 1.0e-20) / all); }
} // namespace

int main()
{
    Reel u; u.set ("mix", 0); const Signal x = noise (48000, 0.2, 5); const auto dry = u.run (x); double worst = 0.0; for (size_t i = 0; i < x.size(); ++i) worst = std::max (worst, (double) std::abs (dry[i] - x[i])); between ("the dry sound meets nothing on its way", worst, 0.0, 1.0e-6);
    u.set ("mix", 5); for (double ms : { 80.0, 350.0, 800.0 }) { u.set ("delay", ms); near ("the echo comes after " + std::to_string ((int) ms) + " ms", arrives (u), ms, 3.0); }
    u.set ("delay", 600); for (const auto& [step, part] : std::vector<std::pair<int, double>> { { 0, 1.0 }, { 1, 0.5 }, { 2, 0.75 }, { 3, 1.0 / 3.0 } }) { u.set ("divide", step); near ("  subdivision " + std::to_string (step) + ", ms", arrives (u), 600.0 * part, 3.0); } u.set ("divide", 0);
    // Page 2: the longer, the more soft distortion, and more of it with Tone up.
    u.set ("delay", 200); const double brief = grain (u, 2000.0); u.set ("delay", 800); const double lengthy = grain (u, 2000.0); between ("a long echo is grainier than a short one, dB", lengthy - brief, 8.0, 40.0); u.set ("tone", 0); { const double dull = grain (u, 400.0); u.set ("tone", 10); between ("  Tone at the left hides some of it, dB with 400 Hz", dull - grain (u, 400.0), -30.0, -1.0); } u.set ("delay", 200); between ("  a chip of this kind at 200 ms, dB", grain (u, 1000.0), -65.0, -40.0);
    u.set ("delay", 350); { const auto y = u.echo (sine (96000, kRate, 5000.0, 0.05)); const auto z = u.echo (sine (96000, kRate, 500.0, 0.05)); between ("  no digital top: 5 kHz against 500 Hz, dB", loud (y, 60000, 96000) - loud (z, 60000, 96000), -30.0, -4.0); }
    const auto tail = [&] (double repeats, double tone) { u.set ("repeats", repeats).set ("tone", tone).set ("delay", 250); const auto y = u.run (burst (480000, kRate, 440.0, 0.2, 0, 9600, 480)); return loud (y, 432000, 480000) - loud (y, 48000, 96000); }; between ("Repeats at 4 die away, dB in 8 s", tail (4.0, 6.0), -200.0, -40.0); between ("  at 9.5 they stay, dB", tail (9.5, 6.0), -3.0, 12.0);
    { u.set ("repeats", 10).set ("mix", 10).set ("tone", 10); const auto y = u.run (noise (480000, 0.9, 3)); double p = 0.0; for (float v : y) p = std::max (p, (double) std::abs (v)); between ("  and never grow beyond the chip, peak", p, 0.5, 3.5); }
    // The modulation: out at both left stops, stronger while playing, never the same twice.
    u.set ("repeats", 0).set ("mix", 5).set ("tone", 8).set ("delay", 350); { const Signal t = sine (96000, kRate, 440.0, 0.1); const auto a = u.run (t); u.set ("depth", 6).set ("rate", 5); const auto b = u.run (t); double e = 0.0; for (size_t i = 48000; i < 96000; ++i) e = std::max (e, (double) std::abs (a[i] - b[i])); between ("Rate and Depth move the pitch", e, 0.01, 1.0); }
    const auto wobble = [&] (double amp) { const auto y = u.echo (sine (288000, kRate, 440.0, amp)); double lowest = 1.0e9, highest = 0.0, last = 0.0; for (int at = 96000; at + 4800 < 288000; at += 2400) { Complex c; for (int i = 0; i < 4800; ++i) c += (double) y[(size_t) (at + i)] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / 4800.0)) * std::polar (1.0, -2.0 * kPi * 440.0 * (at + i) / kRate); const double p = std::arg (c); if (at > 96000) { double d = p - last; d -= 2.0 * kPi * std::round (d / (2.0 * kPi)); const double hz = 440.0 + d / (2.0 * kPi * 0.05); lowest = std::min (lowest, hz); highest = std::max (highest, hz); } last = p; } return cents (highest, lowest); };
    const double soft = wobble (0.004), hard = wobble (0.12); between ("  cents between the lowest and the highest, played hard", hard, 5.0, 120.0); between ("  more than when played softly, times", hard / soft, 1.2, 10.0);
    { Reel a, b; const auto y = a.run (noise (48000, 0.3, 9)), z = b.run (noise (48000, 0.3, 9)); between ("the same again after reset()", loud (y, 0, 48000) - loud (z, 0, 48000), 0.0, 0.0); a.run (Signal (4800)); const auto s = a.run (Signal (48000)); between ("  silence stays silent, dBFS", loud (s, 0, 48000), -250.0, -90.0); }
    // Thrown about at three rates, with something that is no number in between; and two sides that are not alike.
    bool fine = true; double most = 0.0; for (double fs : { 44100.0, 48000.0, 96000.0 }) { Reel r; r.fx->prepare (fs, 512); const auto& p = r.def->info.params; for (int round = 0; round < 24; ++round) { for (size_t k = 0; k < p.size(); ++k) r.fx->setParameter ((int) k, (round * 7919 + (int) k * 104729) % 3 == 0 ? p[k].min : (round + (int) k) % 2 == 0 ? p[k].max : p[k].def); auto x1 = noise (4800, 1.0, (uint32_t) (round + 1)); if (round == 7) x1[100] = std::nanf (""); for (float v : r.run (x1, false)) { fine = fine && std::isfinite (v); most = std::max (most, (double) std::abs (v)); } } } yes ("finite at every end of every knob, at 44.1, 48 and 96 kHz", fine); between ("  peak there", most, 0.5, 40.0);
    { Reel r; r.set ("repeats", 3); r.fx->reset(); auto l = burst (48000, kRate, 500.0, 0.2, 0, 4800, 240), q = Signal (48000); for (size_t i = 0; i < l.size(); i += 256) { mr::Block b; b.left = &l[i]; b.right = &q[i]; b.numSamples = (int) std::min<size_t> (256, l.size() - i); r.fx->process (b); } double p = 0.0; for (float v : q) p = std::max (p, (double) std::abs (v)); between ("the right side does not hear the left one", p, 0.0, 1.0e-3); }
    return finish();
}
