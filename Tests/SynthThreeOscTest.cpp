// What makes the three-oscillator voice itself: its ladder, its contours, which key plays, what follows the keyboard.
#include "../Source/dsp/effects/synth/ThreeOsc.cpp"
#include <cstdio>
#include <complex>
#include <string>

using namespace mr;
namespace
{
int checks = 0, bad = 0; constexpr double kRate = 48000.0;
void check (const char* what, bool ok, double value = 0.0) { ++checks; if (! ok) ++bad; std::printf ("%s  %-88s %.4g\n", ok ? "ok  " : "FAIL", what, value); }
struct Rig
{
    Registry all; const EffectDef* d; std::unique_ptr<Effect> fx;
    Rig (std::vector<std::pair<const char*, float>> v = {}) { synth::addThreeOsc (all); d = all.all()[0].get(); fx = d->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); set ("drift", 0.0f); for (auto& [id, x] : v) set (id, x); fx->reset(); }
    void set (const std::string& id, float x) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, x); return; } check (("no dial called " + id).c_str(), false); }
    std::vector<float> go (std::vector<std::pair<int, bool>> keys, int n) { std::vector<float> l ((size_t) n), r ((size_t) n); for (int at = 0; at < n; at += 480) { std::vector<NoteEvent> e; if (at == 0) for (auto& [k, down] : keys) { NoteEvent x; x.kind = down ? NoteEvent::Kind::on : NoteEvent::Kind::off; x.note = (unsigned char) k; x.value = 1.0f; e.push_back (x); } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = std::min (480, n - at); b.notes = e.data(); b.numNotes = (int) e.size(); fx->process (b); } return l; }
};
double rms (const std::vector<float>& x, int a, int b) { double s = 0.0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (b - a)); }
double hz (const std::vector<float>& x, int from) { double first = -1.0, last = 0.0; int n = 0; for (size_t i = (size_t) from + 1; i < x.size(); ++i) if (x[i - 1] < 0.0f && x[i] >= 0.0f) { last = (double) i - x[i] / (x[i] - x[i - 1] + 1e-20); if (first < 0.0) first = last; else ++n; } return n > 0 ? n * kRate / (last - first) : 0.0; } // rising crossings of zero
double cents (double a, double b) { return 1200.0 * std::log2 (std::max (a, 1e-9) / b); }
// The strongest line below 19.5 kHz that belongs to no harmonic of f, against the strongest of all.
double folded (const std::vector<float>& x, int from, double f)
{
    constexpr int n = 32768; std::vector<std::complex<double>> a ((size_t) n), b ((size_t) n); for (int i = 0; i < n; ++i) { const double u = 2.0 * synth::kPi * i / n; a[(size_t) i] = x[(size_t) (from + i)] * (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); }
    for (int half = n / 2, wide = 1; half >= 1; half /= 2, wide *= 2) { for (int j = 0; j < half; ++j) { const auto w = std::polar (1.0, -synth::kPi * j / half); for (int k = 0; k < wide; ++k) { const auto p = a[(size_t) (k + wide * j)], q = a[(size_t) (k + wide * (j + half))]; b[(size_t) (k + 2 * wide * j)] = p + q; b[(size_t) (k + 2 * wide * j + wide)] = (p - q) * w; } } std::swap (a, b); }
    double top = 0.0, worst = 0.0; for (int i = 8; i * kRate / n < 19500.0; ++i) { const double at = i * kRate / n, m = std::abs (a[(size_t) i]); top = std::max (top, m); if (std::abs (at - std::round (at / f) * f) > 12.0) worst = std::max (worst, m); } return 20.0 * std::log10 (worst / top + 1e-12);
}
double db (double x) { return 20.0 * std::log10 (x + 1e-12); }
const std::vector<std::pair<const char*, float>> oneTriangle { { "osc1_wave", 0.0f }, { "osc2_level", 0.0f }, { "osc3_level", 0.0f }, { "cutoff", 20000.0f }, { "a_sustain", 100.0f } }, whistle { { "osc1_level", 0.0f }, { "osc2_level", 0.0f }, { "osc3_level", 0.0f }, { "noise_level", 5.0f }, { "contour", 0.0f }, { "track1", 0.0f }, { "cutoff", 1000.0f }, { "emphasis", 100.0f }, { "a_sustain", 100.0f }, { "f_sustain", 100.0f }, { "f_attack", 1.0f } };
std::vector<std::pair<const char*, float>> with (std::vector<std::pair<const char*, float>> a, std::vector<std::pair<const char*, float>> b) { a.insert (a.end(), b.begin(), b.end()); return a; }
}

int main()
{
    { double worst = 0.0; for (int k = 1; k < 6; ++k) { Rig r (with (oneTriangle, { { "osc1_range", (float) k } })); worst = std::max (worst, std::abs (cents (hz (r.go ({ { 57, true } }, 48000), 12000), 220.0 * std::exp2 (k == 1 ? -2 : k - 3)))); } check ("the ranges 32' to 2' are octaves around 8', worst in cents", worst < 1.0, worst); }
    {   // the ladder alone, small: four equal poles, and 1 / (1 + k) of the lows left
        const double high = 192000.0, g = std::tan (synth::kPi * 1000.0 / high); const auto gain = [&] (double k, double f) { synth::Ladder l; l.couple (std::tan (synth::kPi * 10.0 / high)); std::complex<double> s = 0.0; const int skip = 192000, n = 192000; for (int i = 0; i < skip + n; ++i) { const double p = 2.0 * synth::kPi * f * i / high, y = l.step (0.0005 * std::sin (p), k, g); if (i >= skip) s += y * std::polar (1.0, -p); } return db (std::abs (s) * 2.0 / n / 0.0005); };
        const double slope = gain (0.0, 8000.0) - gain (0.0, 16000.0), at = gain (0.0, 1000.0), lows = gain (0.0, 100.0) - gain (3.0, 100.0); check ("the ladder falls by 24 dB in an octave far above its cutoff", std::abs (slope - 24.0) < 1.0, slope); check ("and is 12 dB down at the cutoff without emphasis", std::abs (at + 12.04) < 0.2, at); check ("emphasis takes the lows away: 12 dB less at three quarters of the way to the whistle", std::abs (lows - 12.04) < 0.8, lows); }
    { Rig a (whistle), b (with (whistle, { { "emphasis", 85.0f } })), c (with (whistle, { { "emphasis", 100.0f }, { "cutoff", 60.0f } })); const auto x = a.go ({ { 60, true } }, 144000); check ("at full emphasis it whistles at the cutoff, cents", std::abs (cents (hz (x, 96000), 1000.0)) < 50.0, cents (hz (x, 96000), 1000.0)); const double less = db (rms (b.go ({ { 60, true } }, 144000), 96000, 144000) / rms (x, 96000, 144000)); check ("not yet at 8.5 of 10, dB below that", less < -25.0, less); const double low = db (rms (c.go ({ { 60, true } }, 144000), 96000, 144000)); check ("and not with the cutoff at 60 Hz, dBFS", low < -60.0, low); }
    { const auto at = [&] (float t1, float t2, int key) { Rig r (with (whistle, { { "track1", t1 }, { "track2", t2 } })); return hz (r.go ({ { key, true } }, 144000), 96000); }; const double third = cents (at (1, 0, 65), at (1, 0, 53)), two = cents (at (0, 1, 65), at (0, 1, 53)), full = cents (at (1, 1, 65), at (1, 1, 53)); check ("keyboard control 1 follows by a third, cents an octave", std::abs (third - 400.0) < 15.0, third); check ("keyboard control 2 by two thirds", std::abs (two - 800.0) < 15.0, two); check ("both fully", std::abs (full - 1200.0) < 15.0, full);
      Rig r (with (whistle, { { "contour", 4.0f }, { "cutoff", 200.0f } })), s (with (whistle, { { "cutoff", 200.0f } })); const double open = cents (hz (r.go ({ { 60, true } }, 144000), 96000), hz (s.go ({ { 60, true } }, 144000), 96000)); check ("the contour opens the filter by 4 octaves, cents", std::abs (open - 4800.0) < 60.0, open); }
    { Rig r (oneTriangle); const double a = hz (r.go ({ { 60, true } }, 24000), 4000), b = hz (r.go ({ { 64, true } }, 24000), 4000), c = hz (r.go ({ { 57, true } }, 24000), 4000), e = hz (r.go ({ { 57, false } }, 24000), 4000); check ("a higher key under a held one changes nothing", std::abs (cents (b, a)) < 1.0, cents (b, a)); check ("a lower one takes over", std::abs (cents (c, 220.0)) < 1.0, cents (c, 220.0)); check ("and gives back when it is let go", std::abs (cents (e, a)) < 1.0, cents (e, a)); }
    for (const float many : { 0.0f, 1.0f }) { Rig r (with (oneTriangle, { { "a_sustain", 0.0f }, { "a_decay", 100.0f }, { "trigger", many } })); r.go ({ { 60, true } }, 48000); const double again = db (rms (r.go ({ { 55, true } }, 4800), 0, 4800)); check (many > 0.5f ? "multiple trigger: a second key under the first starts the contours, dBFS" : "single trigger: a second key under the first does not, dBFS", many > 0.5f ? again > -40.0 : again < -80.0, again); }
    { synth::Contour c; c.times (1000.0, 600.0, false, kRate); c.strike(); int n = 0; double top = 0.0, v = 0.0; for (; n < 96000; ++n) { v = c.next (0.0); if (v < top) break; top = v; } check ("the attack takes the time on the dial, ms of 1000", std::abs (n / 48.0 - 1000.0) < 15.0, n / 48.0); for (int i = 0; i < 4800; ++i) c.next (0.0); c.letGo(); c.strike(); double higher = 0.0; for (int i = 0; i < 96000; ++i) higher = std::max (higher, c.next (0.0)); check ("struck again while it sounds it goes a little higher", higher > top * 1.02 && higher < top * 1.15, higher / top); }
    { const auto tail = [&] (float on) { Rig r (with (oneTriangle, { { "decay_on", on }, { "a_decay", 2000.0f } })); r.go ({ { 60, true } }, 24000); return db (rms (r.go ({ { 60, false } }, 24000), 12000, 24000)); }; const double shut = tail (0.0f), open = tail (1.0f); check ("the decay switch lets the note ring, dBFS", open > -40.0 && shut < -90.0, open - shut); }
    { const auto loud = [&] (float v) { Rig r (with (oneTriangle, { { "osc1_wave", 2.0f }, { "osc1_level", v }, { "osc2_level", v }, { "osc3_level", v }, { "osc2_freq", 0.1f }, { "osc3_freq", -0.13f }, { "osc3_range", 3.0f }, { "osc3_wave", 2.0f } })); return db (rms (r.go ({ { 45, true } }, 240000), 48000, 240000)); }; const double grown = loud (100.0f) - loud (25.0f); check ("the mixer and the ladder give in: four times the dials, 18 dB, are less, dB", grown < 15.5 && grown > 3.0, grown); }
    { double worst = -200.0; for (const float wave : { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f }) { Rig r (with (oneTriangle, { { "osc1_wave", wave } })); worst = std::max (worst, folded (r.go ({ { 84, true } }, 60000), 12000, synth::hertz (84))); } check ("nothing folds back above -60 dB from C6, dB", worst < -60.0, worst); }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad == 0 ? 0 : 1;
}
