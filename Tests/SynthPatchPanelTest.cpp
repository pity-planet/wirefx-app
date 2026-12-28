// What makes the patch panel itself: the two filter circuits, its contours, the highest key, cords in place of wiring, and
// an outside sound that plays it.
#include "../Source/dsp/effects/synth/PatchPanel.cpp"
#include <complex>
#include <cstdio>
#include <string>

using namespace mr;
namespace
{
int checks = 0, bad = 0; constexpr double kRate = 48000.0; using Dials = std::vector<std::pair<const char*, float>>;
void check (const char* what, bool ok, double value = 0.0) { ++checks; if (! ok) ++bad; std::printf ("%s  %-88s %.4g\n", ok ? "ok  " : "FAIL", what, value); }
struct Rig
{
    Registry all; const EffectDef* d; std::unique_ptr<Effect> fx;
    Rig (Dials v = {}) { synth::addPatchPanel (all); d = all.all()[0].get(); fx = d->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); for (auto& [id, x] : v) set (id, x); fx->reset(); }
    void set (const std::string& id, float x) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, x); return; } check (("no dial called " + id).c_str(), false); }
    std::vector<float> go (std::vector<std::pair<int, bool>> keys, int n, const std::vector<float>& in = {}) { std::vector<float> l ((size_t) n); std::copy (in.begin(), in.begin() + std::min ((size_t) n, in.size()), l.begin()); auto r = l; for (int at = 0; at < n; at += 480) { std::vector<NoteEvent> e; if (at == 0) for (auto& [k, down] : keys) { NoteEvent x; x.kind = down ? NoteEvent::Kind::on : NoteEvent::Kind::off; x.note = (unsigned char) k; x.value = 1.0f; e.push_back (x); } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = std::min (480, n - at); b.notes = e.data(); b.numNotes = (int) e.size(); fx->process (b); } for (size_t i = 0; i < in.size() && i < l.size(); ++i) l[i] -= in[i]; return l; }
};
double rms (const std::vector<float>& x, int a, int b) { double s = 0.0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (b - a)); }
double hz (const std::vector<float>& x, int from) { double first = -1.0, last = 0.0; int n = 0; for (size_t i = (size_t) from + 1; i < x.size(); ++i) if (x[i - 1] < 0.0f && x[i] >= 0.0f) { last = (double) i - x[i] / (x[i] - x[i - 1] + 1e-20); if (first < 0.0) first = last; else ++n; } return n > 0 ? n * kRate / (last - first) : 0.0; } // rising crossings of zero
double cents (double a, double b) { return 1200.0 * std::log2 (std::max (a, 1e-9) / b); }
double db (double x) { return 20.0 * std::log10 (x + 1e-12); }
double line (const std::vector<float>& x, int from, int n, double f) { std::complex<double> s = 0.0; for (int i = 0; i < n; ++i) s += (double) x[(size_t) (from + i)] * (1.0 - std::cos (2.0 * synth::kPi * i / n)) * std::polar (1.0, -2.0 * synth::kPi * f * i / kRate); return 2.0 * std::abs (s) / n; }
Dials with (Dials a, Dials b) { a.insert (a.end(), b.begin(), b.end()); return a; }
const Dials flute { { "vco1_wave", 0.0f }, { "vco2_level", 0.0f }, { "lp_cutoff", 15000.0f }, { "lp_peak", 0.0f }, { "hp_peak", 0.0f }, { "eg2_sustain", 100.0f }, { "eg2_release", 5.0f } };
constexpr double kHigh = 384000.0;
double gain (bool late, bool high, double peak, double f, double in = 0.001, int harmonic = 1, double cut = 1000.0) { synth::TwoPole t; std::complex<double> s = 0.0; const int n = 384000; const double g = std::tan (synth::kPi * cut / kHigh); for (int i = 0; i < 2 * n; ++i) { const double p = 2.0 * synth::kPi * f * i / kHigh, y = t.step (in * std::sin (p), peak, g, high, late); if (i >= n) s += y * std::polar (1.0, -harmonic * p); } return db (std::abs (s) * 2.0 / n / in); }
double whistle (bool late, double peak, double& at) { synth::TwoPole t; const double g = std::tan (synth::kPi * 1000.0 / kHigh); t.step (0.1, peak, g, false, late); double top = 0.0, before = 0.0; int n = 0; for (int i = 0; i < 768000; ++i) { const double y = t.step (0.0, peak, g, false, late); if (i >= 384000) { top = std::max (top, std::abs (y)); n += before < 0.0 && y >= 0.0; } before = y; } at = n; return top; }
}

int main()
{
    for (const bool late : { false, true })
    {
        const std::string who = late ? "late filter: " : "early filter: "; const auto say = [&] (const char* what, bool ok, double v) { check ((who + what).c_str(), ok, v); };
        const double low = gain (late, false, 0.0, 8000.0) - gain (late, false, 0.0, 16000.0), high = gain (late, true, 0.0, 125.0) - gain (late, true, 0.0, 62.5), at = gain (late, false, 0.0, 1000.0), want = late ? -6.02 : -7.36; say ("the low-pass falls by 12 dB in an octave", std::abs (low - 12.0) < 0.6, low); say ("the high-pass only by 6 dB", std::abs (high - 6.0) < 0.4, high); say ("level at the cutoff without peak as the published equation has it, dB", std::abs (at - want) < 0.4, at);
        double f = 0.0; const double soft = whistle (late, 0.80, f), loud = whistle (late, 1.0, f); say ("whistles at the end of the peak dial, amplitude", loud > 0.1 && loud < 3.0, loud); say ("at its cutoff of 1000 Hz", std::abs (cents (f, 1000.0)) < 30.0, f); say ("and not at 8 of 10", soft < 1.0e-3, soft);
    }
    { const double early = gain (false, false, 0.5, 500.0, 1.0, 3, 7000.0) - gain (false, false, 0.5, 500.0, 1.0, 1, 7000.0), late = gain (true, false, 0.5, 500.0, 1.0, 3, 7000.0) - gain (true, false, 0.5, 500.0, 1.0, 1, 7000.0); check ("a low tone far under the cutoff comes out bent by the early one, third harmonic dB", early > -26.0, early); check ("and nearly clean by the late one", late < -40.0, late); }
    { Rig r (flute); const double a = hz (r.go ({ { 60, true } }, 48000), 8000), b = hz (r.go ({ { 55, true } }, 48000), 8000), c = hz (r.go ({ { 67, true } }, 48000), 8000), e = hz (r.go ({ { 67, false } }, 48000), 8000); check ("a lower key under a held one changes nothing, cents", std::abs (cents (b, a)) < 8.0, cents (b, a)); check ("a higher one takes over", std::abs (cents (c, synth::hertz (67))) < 8.0, cents (c, synth::hertz (67))); check ("and gives back when it is let go", std::abs (cents (e, a)) < 8.0, cents (e, a)); }
    { Rig r (with (flute, { { "eg2_sustain", 0.0f }, { "eg2_decay", 100.0f } })); r.go ({ { 60, true } }, 48000); const double again = db (rms (r.go ({ { 67, true } }, 4800), 0, 4800)); check ("a second key over the first does not start the contours again, dBFS", again < -60.0, again); }
    { Rig r (with (flute, { { "eg2_hold", 500.0f } })); const auto x = r.go ({ { 60, true }, { 60, false } }, 48000); check ("hold keeps a short key for its time, dBFS", db (rms (x, 14400, 21600)) > -40.0, db (rms (x, 14400, 21600))); check ("and then lets go", db (rms (x, 38400, 48000)) < -90.0, db (rms (x, 38400, 48000))); }
    { synth::FirstContour c; c.set (100.0, 50.0, 100.0, kRate); int start = 0, top = 0; for (int i = 0; i < 24000; ++i) { c.next (true); if (start == 0 && c.value > 0.0) start = i; if (top == 0 && c.value >= 1.0) top = i; } check ("contour 1 waits for its delay, ms", std::abs (start / 48.0 - 100.0) < 1.0, start / 48.0); check ("then rises in its attack time, ms", std::abs ((top - start) / 48.0 - 50.0) < 15.0, (top - start) / 48.0); }
    { // cords: the wheel at rest in place of contour 2 shuts the filter; pulled out, the wiring is back
      const Dials dark { { "lp_cutoff", 200.0f }, { "lp_eg", 60.0f }, { "eg2_sustain", 100.0f } }; Rig r (dark), s (with (dark, { { "cord1_from", 10.0f }, { "cord1_to", 3.0f } })); const auto bright = [] (const std::vector<float>& x) { double t = 0.0; for (int h = 6; h < 24; ++h) t += line (x, 12000, 24000, 110.0 * h); return db (t); };
      r.go ({ { 45, true } }, 48000); const double wired = bright (r.go ({}, 48000)), corded = bright (s.go ({ { 45, true } }, 48000)); s.set ("cord1_from", 0.0f); const double pulled = bright (s.go ({}, 48000)); check ("a cord takes the place of contour 2 at the low-pass, dB of upper harmonics", wired - corded > 15.0, wired - corded); check ("and without it the wiring is back, dB off", std::abs (pulled - wired) < 1.0, pulled - wired); }
    { // the ring takes the rectangles of both: sums and differences, and neither of the two
      Rig r ({ { "vco1_level", 0.0f }, { "vco2_level", 60.0f }, { "vco2_wave", 3.0f }, { "vco1_width", 0.0f }, { "vco2_pitch", 7.02f }, { "lp_cutoff", 15000.0f }, { "lp_peak", 0.0f }, { "eg2_sustain", 100.0f }, { "filter", 1.0f } }); const auto x = r.go ({ { 69, true } }, 96000); const double f2 = 440.0 * std::exp2 (7.02 / 12.0), difference = db (line (x, 12000, 9600, f2 - 440.0)), carrier = db (line (x, 12000, 9600, 440.0)); check ("the ring gives the difference tone and not the first oscillator, dB between", difference - carrier > 25.0, difference - carrier); }
    { // a plucked low string from outside
      std::vector<float> bass (96000); for (int i = 0; i < 96000; ++i) { const double t = i / kRate; for (int h = 1; h < 10; ++h) bass[(size_t) i] += (float) (0.12 / h * std::exp (-t * (0.8 + h)) * std::sin (2.0 * synth::kPi * synth::hertz (33) * h * t)); }
      const Dials patch { { "cord1_from", 16.0f }, { "cord1_to", 3.0f }, { "lp_cutoff", 120.0f }, { "lp_eg", 80.0f }, { "eg2_sustain", 100.0f }, { "in_level", 24.0f } }; Rig r (patch), s (patch); const auto third = [] (const std::vector<float>& x) { return db (line (x, 4800, 9600, 330.0)); }; const double open = third (r.go ({ { 45, true } }, 48000, bass)), shut = third (s.go ({ { 45, true } }, 48000)); check ("the loudness of an outside bass opens the low-pass, dB more of the third harmonic", open - shut > 9.0, open - shut);
      Rig t (with (flute, { { "cord1_from", 17.0f }, { "cord1_to", 4.0f }, { "cord2_from", 18.0f }, { "cord2_to", 12.0f } })); const auto x = t.go ({}, 96000, bass); check ("and it plays the oscillators without a key: pitch, cents off", std::abs (cents (hz (std::vector<float> (x.begin(), x.begin() + 40000), 12000), synth::hertz (33))) < 20.0, cents (hz (std::vector<float> (x.begin(), x.begin() + 40000), 12000), synth::hertz (33))); check ("loud, dBFS", db (rms (x, 12000, 40000)) > -40.0, db (rms (x, 12000, 40000))); }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad == 0 ? 0 : 1;
}
