// What makes the acid line itself: the published response of its filter, slides of constant time, accents that add up,
// gates of three and a half sixths of a step, patterns that keep to the song. With --table: numbers for the notes.
#include "../Source/dsp/effects/synth/AcidLine.cpp"

#include <complex>
#include <cstdio>
#include <string>

using namespace mr; using namespace mr::synth;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0; bool table = false;
void check (const char* what, bool ok, double value) { ++checks; if (! ok) ++bad; if (! ok || table) std::printf ("%s  %-88s %.4g\n", ok ? "ok  " : "FAIL", what, value); }
NoteEvent key (int note, float hard, int at) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; e.offset = at; return e; }
NoteEvent off (int note, int at) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; e.offset = at; return e; }
double dB (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-12); }

// The instrument, played: settings by name, keys at samples, and what it showed every 32 samples.
struct Take
{
    AcidLine fx; std::vector<float> y; std::vector<double> note, filter, charge, step; Transport t;
    explicit Take (std::vector<std::pair<int, double>> set = {}, double rate = kRate)
    {
        const auto all = AcidLine::params(); fx.prepare (rate, 512); for (size_t i = 0; i < all.size(); ++i) fx.setParameter ((int) i, all[i].def);
        for (const auto& [i, v] : set) fx.setParameter (i, (float) v); fx.reset(); t.bpm = 120.0;
    }
    void run (int n, std::vector<NoteEvent> events = {})
    {
        size_t e = 0;
        for (int at = 0; at < n; at += 32)
        {
            const int m = std::min (32, n - at); std::vector<NoteEvent> now; while (e < events.size() && events[e].offset < at + m) { now.push_back (events[e++]); now.back().offset -= at; }
            const size_t from = y.size(); y.resize (from + (size_t) m); std::vector<float> r ((size_t) m); Block b; b.left = y.data() + from; b.right = r.data(); b.numSamples = m; b.transport = t; b.notes = now.data(); b.numNotes = (int) now.size(); fx.process (b);
            if (t.playing) t.ppq += m * t.bpm / 60.0 / kRate;
            note.push_back (fx.readout (0)); filter.push_back (fx.readout (1)); charge.push_back (fx.readout (2)); step.push_back (fx.readout (3));
        }
    }
    double rms (double from, double to) const { double s = 0.0; int n = 0; for (int i = (int) (from * kRate); i < (int) (to * kRate) && i < (int) y.size(); ++i, ++n) s += (double) y[(size_t) i] * y[(size_t) i]; return std::sqrt (s / std::max (1, n)); }
    double top (double from, double to) const { double p = 0.0; for (int i = (int) (from * kRate); i < (int) (to * kRate) && i < (int) y.size(); ++i) p = std::max (p, (double) std::abs (y[(size_t) i])); return p; }
    static double most (const std::vector<double>& v, double from, double to) { double p = 0.0; for (int i = (int) (from * kRate / 32); i < (int) (to * kRate / 32) && i < (int) v.size(); ++i) p = std::max (p, v[(size_t) i]); return p; }
};
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const auto w = std::polar (1.0, -2.0 * dsp::kPi / (double) len); for (size_t i = 0; i < n; i += len) { std::complex<double> c = 1.0; for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * c; a[i + k] = u + v; a[i + k + len / 2] = u - v; c *= w; } } }
}
std::vector<double> spectrum (const std::vector<float>& x, size_t from, size_t n)
{
    std::vector<std::complex<double>> a (n); for (size_t i = 0; i < n; ++i) { const double p = 2.0 * dsp::kPi * (double) i / (double) n; a[i] = x[from + i] * (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p)); }
    fft (a); std::vector<double> m (n / 2); for (size_t i = 0; i < n / 2; ++i) m[i] = std::abs (a[i]); return m;
}
// The strongest line that is no harmonic, below 20 kHz, against the strongest of all.
double folding (std::vector<std::pair<int, double>> set, int note)
{
    set.push_back ({ AcidLine::envreach, 0.0 }); Take t (set); constexpr size_t n = 32768; t.run ((int) n + 24000, { key (note, 0.8f, 0) }); const auto m = spectrum (t.y, 24000, n); const double f = hertz (note) * (double) n / kRate; double all = 0.0, odd = 0.0;
    for (size_t i = 12; i < (size_t) (20000.0 * (double) n / kRate); ++i) { all = std::max (all, m[i]); const double h = (double) i / f; if (std::abs (h - std::round (h)) * f > 7.0) odd = std::max (odd, m[i]); } return dB (odd / all);
}
} // namespace

int main (int argc, char** argv)
{
    using P = AcidLine; table = argc > 1 && std::string (argv[1]) == "--table";
    {   // Stinchcombe's transfer function with its six capacitor poles, at small signals, against the solved ladder
        double worst = 0.0, slope = 0.0; const double high = 192000.0, rings = 1000.0, wc = std::pow (2.0, 0.25) * 2.0 * dsp::kPi * rings / std::sqrt (2.0);
        for (const double part : { 0.0, 0.5, 0.85 }) for (const double f : { 20.0, 60.0, 200.0, 700.0, 1000.0, 1500.0, 4000.0, 8000.0 })
        {
            const std::complex<double> s (0.0, 2.0 * dsp::kPi * f), u = s / wc; const auto poles = (s + 97.5) * (s + 38.5) * (s + 4.45) * (s + 578.1) * (s + 20.0) * (s + 7.41);
            const double want = std::abs (1.06 * s * s * s * (s + 109.9) * (s + 34.0) * (s + 7.41) / ((u * u * u * u + std::pow (2.0, 2.75) * u * u * u + 10.0 * std::sqrt (2.0) * u * u + std::pow (2.0, 3.25) * u + 1.0) * poles + 18.7 * part * s * s * s * s * (s + 46.5) * (s + 4.40)));
            DiodeLadder l; l.prepare (high); std::array<Coupling, 5> c; c[0].set (97.5, 0.0, high); c[1].set (38.5, 34.0, high); c[2].set (4.45, 0.0, high); c[3].set (578.1, 109.9, high); c[4].set (20.0, 0.0, high);
            const double g = DiodeLadder::stepFor (rings, high); double re = 0.0, im = 0.0; const int settle = (int) (1.6 * high), n = (int) (std::round (0.5 * f) / f * high);
            for (int i = 0; i < settle + n; ++i) { const double p = 2.0 * dsp::kPi * f * i / high; double x = 1.0e-3 * std::sin (p); for (int k = 0; k < 3; ++k) x = c[(size_t) k].run (x); x = l.process (x, 18.7 * part, g); for (int k = 3; k < 5; ++k) x = c[(size_t) k].run (x); if (i >= settle) { re += x * std::sin (p); im += x * std::cos (p); } }
            const double got = 1.06 * std::hypot (re, im) * 2.0 / n / 1.0e-3; if (table) std::printf ("      resonance %.2f  %6.0f Hz  published %7.2f dB, here %7.2f dB\n", part, f, dB (want), dB (got)); worst = std::max (worst, std::abs (dB (got / want))); if (part == 0.0 && f == 4000.0) slope = dB (got); if (part == 0.0 && f == 8000.0) slope -= dB (got);
        }
        check ("filter against the published transfer function, largest difference in dB (0.3)", worst < 0.3, worst); check ("fall from 4 to 8 kHz with the ring at 1 kHz, dB (four poles: 18 to 24)", slope > 18.0 && slope < 24.0, slope);
    }
    {   // The check copies are set by: half cutoff, full resonance, least envelope: about 500 Hz
        Take t ({ { P::cutoff, 500.0 }, { P::resonance, 100.0 }, { P::envmod, 0.0 }, { P::overdrive, -30.0 } }); t.run (4800, { key (24, 0.8f, 0) }); const double f = Take::most (t.filter, 0.0, 0.1); check ("ring at half cutoff, full resonance, least envelope: 400 to 600 Hz", f > 400.0 && f < 600.0, f);
        DiodeLadder l; l.prepare (192000.0); std::vector<float> y; for (int i = 0; i < 4 * 65536; ++i) { const double v = l.process (i < 40 ? 0.01 : 0.0, 16.4, DiodeLadder::stepFor (500.0, 192000.0)); if (i % 4 == 0) y.push_back ((float) v); } const auto m = spectrum (y, 200, 32768); size_t at = 100; for (size_t i = 100; i < m.size(); ++i) if (m[i] > m[at]) at = i;
        const double heard = (double) at * kRate / 32768.0; check ("and it is heard where it says, Hz off 500 (25)", std::abs (heard - 500.0) < 25.0, heard - 500.0); double a = 0.0, b = 0.0; for (int i = 2400; i < 4800; ++i) a = std::max (a, (double) std::abs (y[(size_t) i])); for (int i = 26400; i < 28800; ++i) b = std::max (b, (double) std::abs (y[(size_t) i])); check ("full resonance rings out and does not sing by itself, dB in half a second", dB (b / a) < -3.0, dB (b / a));
        DiodeLadder h; h.prepare (192000.0); double late = 0.0; for (int i = 0; i < 384000; ++i) { const double v = h.process (i < 40 ? 0.01 : 0.0, 2.0 * 16.4, DiodeLadder::stepFor (1000.0, 192000.0)); if (i > 380000) late = std::max (late, std::abs (v)); } check ("with twice the resonance it sings, level", late > 0.02 && late < 1.0, late);
    }
    {   // Slides: the same time for any distance, and no new start of the envelopes
        const auto timeOf = [] (int from, int to) { Take t; t.run (24000, { key (from, 0.8f, 0), key (to, 0.8f, 9600) }); const double edge = to - 0.065 * (to - from); for (size_t i = 300; i < t.note.size(); ++i) if ((t.note[i] - edge) * (to - from) >= 0.0) return ((double) i * 32.0 - 9600.0) / kRate * 1000.0; return -1.0; };
        const double a = timeOf (36, 38), b = timeOf (36, 60), c = timeOf (55, 43); check ("slide over two semitones, ms (60)", std::abs (a - 60.0) < 3.0, a); check ("slide over two octaves, ms (60)", std::abs (b - 60.0) < 3.0, b); check ("slide down an octave, ms (60)", std::abs (c - 60.0) < 3.0, c);
        Take t, u; t.run (48000, { key (36, 0.8f, 0), key (43, 0.8f, 24000) }); u.run (48000, { key (36, 0.8f, 0), off (36, 23000), key (43, 0.8f, 24000) }); const double before = Take::most (t.filter, 0.49, 0.499); check ("overlapping keys do not start the envelope again, ratio", Take::most (t.filter, 0.51, 0.6) / before < 1.05, Take::most (t.filter, 0.51, 0.6) / before); check ("separate keys do", Take::most (u.filter, 0.51, 0.6) / before > 1.5, Take::most (u.filter, 0.51, 0.6) / before);
        Take w; w.run (48000, { key (36, 0.8f, 0), key (48, 0.8f, 9600), off (48, 24000) }); check ("the key let go last gives back the one before it", std::abs (w.note.back() - 36.0) < 0.01, w.note.back());
    }
    {   // Accents in a row, a sixteenth apart at 125 bpm
        const auto row = [] (double resonance, double* tops, double sweep = 0.0) { Take t ({ { P::resonance, resonance }, { P::accent, 100.0 }, { P::sweep, sweep } }); std::vector<NoteEvent> e; for (int k = 0; k < 4; ++k) { e.push_back (key (36, 1.0f, 5760 * k)); e.push_back (off (36, 5760 * k + 3360)); } t.run (5760 * 6, e); for (int k = 0; k < 4; ++k) tops[k] = Take::most (t.charge, 0.12 * k, 0.12 * k + 0.119); return Take::most (t.filter, 0.36, 0.479) / Take::most (t.filter, 0.0, 0.119); };
        double up[4], down[4], x[4]; const double full = row (100.0, up), none = row (0.0, down), slow = row (100.0, x, 2.0), quick = row (100.0, x, 1.0); if (table) std::printf ("      charge after each accent, resonance up: %.3f %.3f %.3f %.3f\n", up[0], up[1], up[2], up[3]);
        check ("with resonance up the capacitor charges further with each accent, fourth to first", up[1] > up[0] && up[2] > up[1] && up[3] / up[0] > 1.2, up[3] / up[0]); check ("and the filter opens further, octaves", std::log2 (full) > 0.1, std::log2 (full)); check ("with resonance down it does much less, octaves", std::log2 (none) < 0.5 * std::log2 (full), std::log2 (none)); check ("slow sweep: more", slow > full, std::log2 (slow)); check ("quick sweep: later accents are lower", quick < 1.0, std::log2 (quick));
        const auto peakAt = [] (double resonance) { Take t ({ { P::resonance, resonance }, { P::accent, 100.0 }, { P::envreach, 0.0 } }); t.run (9600, { key (36, 1.0f, 0) }); size_t at = 0; for (size_t i = 0; i < t.filter.size(); ++i) if (t.filter[i] > t.filter[at]) at = i; return (double) at * 32.0 / kRate * 1000.0; };
        const double soon = peakAt (0.0), late = peakAt (100.0); check ("top of the accent with resonance down, ms", soon < 15.0, soon); check ("and up: it comes late", late > 30.0 && late < 120.0, late);
        const auto after = [] (double decay, float hard) { Take t ({ { P::decay, decay }, { P::accent, 0.0 } }); t.run (14400, { key (36, hard, 0) }); return t.filter.back(); }; check ("the decay knob does nothing on accents, ratio", std::abs (after (200.0, 1.0f) / after (2000.0, 1.0f) - 1.0) < 1.0e-6, after (200.0, 1.0f) / after (2000.0, 1.0f)); check ("and much on plain notes", after (2000.0, 0.8f) / after (200.0, 0.8f) > 2.0, after (2000.0, 0.8f) / after (200.0, 0.8f));
        Take a, b; a.run (24000, { key (36, 0.8f, 0) }); b.run (24000, { key (36, 1.0f, 0) }); check ("an accent is louder, dB in the first tenth of a second", b.rms (0.0, 0.1) > 1.2 * a.rms (0.0, 0.1), dB (b.rms (0.0, 0.1) / a.rms (0.0, 0.1)));
    }
    {   // The end of a plain note: 8 ms on, 8 ms down
        Take t; t.run (24000, { key (36, 0.8f, 0), off (36, 12000) }); check ("still there 6 ms after the key, dB", dB (t.top (0.235, 0.256) / t.top (0.21, 0.25)) > -3.0, dB (t.top (0.235, 0.256) / t.top (0.21, 0.25))); check ("gone 20 ms after the key, dB", dB (t.top (0.27, 0.3) / t.top (0.21, 0.25)) < -60.0, dB (t.top (0.27, 0.3) / t.top (0.21, 0.25)));
    }
    {   // Patterns with the song: onsets on the grid, gate length, swing, a clean stop
        const auto onsets = [] (std::vector<std::pair<int, double>> set, double bpm, int n) { set.push_back ({ P::play, 1.0 }); Take t (set); t.t.bpm = bpm; t.t.playing = true; t.run (n); std::vector<double> at; for (size_t i = 1; i < t.step.size(); ++i) if (t.step[i] != t.step[i - 1]) at.push_back ((double) i * 32.0 / kRate); return at; };
        const auto straight = onsets ({}, 120.0, 96000), swung = onsets ({ { P::swing, 66.0 } }, 120.0, 96000); double worst = 0.0; for (size_t k = 1; k < straight.size(); ++k) worst = std::max (worst, std::abs (straight[k] - straight[k - 1] - 0.125)); check ("sixteenths at 120 bpm: 15 changes of step in two seconds", straight.size() == 15, (double) straight.size()); check ("steps 125 ms apart, largest error in ms", 1000.0 * worst < 1.0, 1000.0 * worst); check ("swing 66 %: the second step late, ms", std::abs (swung[0] - 0.165) < 0.0015, 1000.0 * swung[0]);
        Take t ({ { P::play, 1.0 }, { P::pattern, 3.0 }, { P::accent, 0.0 } }); t.t.playing = true; t.run (24000); check ("a gate of 58 % of a step: sound at 60 ms", t.rms (0.055, 0.070) > 0.01, dB (t.rms (0.055, 0.070))); check ("and none at 100 ms", t.top (0.1, 0.12) < 1.0e-4, dB (t.top (0.1, 0.12)));
        Take s ({ { P::play, 1.0 } }); s.t.playing = true; s.run (97000); s.t.playing = false; s.run (48000); check ("the song stops: silent after a quarter of a second, dBFS", s.top (97000 / kRate + 0.75, 3.0) < 1.0e-3, dB (s.top (97000 / kRate + 0.75, 3.0))); double jump = 0.0; for (size_t i = 96900; i + 1 < 98500; ++i) jump = std::max (jump, (double) std::abs (s.y[i + 1] - s.y[i])); double usual = 0.0; for (size_t i = 1; i + 1 < 96000; ++i) usual = std::max (usual, (double) std::abs (s.y[i + 1] - s.y[i])); check ("and without a jump, against the largest in the music", jump <= usual, jump / usual);
        Take k ({ { P::play, 2.0 }, { P::rate, 5.0 } }); k.run (48000, { key (45, 0.8f, 4800), off (45, 36000) }); check ("by keys: nothing before the key", k.top (0.0, 0.1) == 0.0, k.top (0.0, 0.1)); check ("the first step is the key itself", std::abs (k.note[160] - 45.0) < 1.0e-3, k.note[160]); check ("steps go on", Take::most (k.step, 0.1, 0.75) > 6.0, Take::most (k.step, 0.1, 0.75)); k.run (48000); check ("and end with the key", k.top (1.5, 2.0) < 1.0e-4, dB (k.top (1.5, 2.0)));
        int broken = 0; for (size_t p = 0; p < kPatterns.size(); ++p) { broken += std::string (kPatterns[p].marks).size() != 16; for (size_t q = 0; q < p; ++q) { bool same = std::string (kPatterns[p].marks) == kPatterns[q].marks; for (int i = 0; i < 16; ++i) same = same && kPatterns[p].note[i] == kPatterns[q].note[i]; broken += same; } } check ("sixteen patterns of sixteen steps, no two alike, broken", broken == 0 && kPatterns.size() >= 12, broken);
    }
    for (const double square : { 0.0, 1.0 })
    {
        const char* w = square > 0.0 ? "square" : "saw"; char text[120]; double worst = -200.0;
        for (const int note : { 48, 72, 77, 84 }) for (const double open : { 400.0, 2500.0 }) for (const double r : { 0.0, 70.0, 100.0 }) { const double f = folding ({ { P::wave, square }, { P::cutoff, open }, { P::resonance, r }, { P::shift, open > 2000.0 ? 12.0 : 0.0 } }, note); if (table) std::printf ("      %-6s note %d  cutoff %4.0f  resonance %3.0f  strongest foreign line %.1f dB\n", w, note, open, r, f); worst = std::max (worst, f); }
        std::snprintf (text, sizeof text, "%s up to C6, open and closed: strongest foreign line, dB (-60)", w); check (text, worst < -60.0, worst); const double hot = folding ({ { P::wave, square }, { P::overdrive, 24.0 }, { P::cutoff, 2500.0 } }, 84); std::snprintf (text, sizeof text, "%s at C6 with 24 dB of overdrive, dB (-50)", w); check (text, hot < -50.0, hot);
    }
    {
        Take t ({ { P::overdrive, 36.5 }, { P::resonance, 100.0 }, { P::hires, 200.0 }, { P::cutoff, 2500.0 }, { P::envmod, 100.0 }, { P::shift, 12.0 } }); std::vector<NoteEvent> e; for (int k = 0; k < 20; ++k) e.push_back (key (24 + 4 * k, 1.0f, 2400 * k)); t.run (48000, e); check ("the solver finds its answer at the worst settings, most turns (under 20)", t.fx.turns < 20, t.fx.turns); Take u; u.run (48000, { key (36, 1.0f, 0) }); check ("and at the usual ones (under 6)", u.fx.turns < 6, u.fx.turns);
    }
    if (table)
    {
        std::puts ("\nLoudness of one key (C2, one second), dBFS rms / peak");
        for (const double r : { 0.0, 50.0, 70.0, 100.0 }) for (const double w : { 0.0, 1.0 }) { Take t ({ { P::resonance, r }, { P::wave, w } }); t.run (48000, { key (36, 0.8f, 0) }); std::printf ("      resonance %3.0f  %-6s  %.1f / %.1f\n", r, w > 0 ? "square" : "saw", dB (t.rms (0.05, 1.0)), dB (t.top (0.0, 1.0))); }
        for (const double d : { -12.0, 0.0, 12.0, 24.0, 36.5 }) { Take t ({ { P::overdrive, d } }); t.run (48000, { key (36, 0.8f, 0) }); std::printf ("      overdrive %5.1f  %.1f / %.1f\n", d, dB (t.rms (0.05, 1.0)), dB (t.top (0.0, 1.0))); }
        for (const double a : { 0.0, 60.0, 100.0 }) { Take t ({ { P::accent, a } }); t.run (12000, { key (36, 1.0f, 0) }); std::printf ("      accent %3.0f  first tenth %.1f / %.1f\n", a, dB (t.rms (0.0, 0.1)), dB (t.top (0.0, 0.1))); }
    }
    std::printf ("acid line: %d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
