// What makes the six-voice instrument itself: oscillators counted from a crystal, one envelope for two jobs, a filter
// that keeps its lows, and the chorus. Numbers from published facts where there are any; the rest are properties.
#include "../Source/dsp/effects/synth/DcoSix.cpp"

#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <string>

using namespace mr;
using namespace mr::synth;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0;
void check (const char* what, bool ok, double value) { ++checks; if (! ok) ++bad; std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what, value); }
double dB (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-12); }
struct Heard { std::vector<float> l, r; };
double rms (const std::vector<float>& x, size_t from, size_t to) { double s = 0.0; for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) (to - from)); }
struct Player                                                                    // one instrument, its controls by name
{
    Registry all; const EffectInfo* info; std::unique_ptr<Effect> fx;
    Player() { addDcoSix (all); info = &all.all()[0]->info; fx = all.all()[0]->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info->params.size(); ++i) fx->setParameter ((int) i, info->params[i].def); fx->reset(); }
    Player& set (const std::string& id, float v) { for (size_t i = 0; i < info->params.size(); ++i) if (info->params[i].id == id) { fx->setParameter ((int) i, v); return *this; } check (("no control called " + id).c_str(), false, 0.0); return *this; }
    Player& ready() { fx->reset(); return *this; }
    Heard play (double seconds, const std::vector<NoteEvent>& e = {}) { Heard h; const size_t n = (size_t) (seconds * kRate); h.l.assign (n, 0.0f); h.r = h.l; Block b; b.left = h.l.data(); b.right = h.r.data(); b.numSamples = (int) n; b.notes = e.data(); b.numNotes = (int) e.size(); fx->process (b); return h; }
    template <typename T> T& as() { return static_cast<T&> (*fx); }
};
NoteEvent on (int note, int at = 0, float hard = 0.8f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; e.offset = at; return e; }
NoteEvent off (int note, int at = 0) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; e.offset = at; return e; }
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const auto w = std::polar (1.0, -2.0 * dsp::kPi / (double) len); for (size_t i = 0; i < n; i += len) { std::complex<double> u = 1.0; for (size_t j = 0; j < len / 2; ++j) { const auto p = a[i + j], q = a[i + j + len / 2] * u; a[i + j] = p + q; a[i + j + len / 2] = p - q; u *= w; } } }
}
constexpr size_t kLong = 32768;
std::vector<double> spectrum (const std::vector<float>& x, size_t from)          // amplitudes, Blackman-Harris window
{
    std::vector<std::complex<double>> a (kLong); for (size_t i = 0; i < kLong; ++i) { const double p = 2.0 * dsp::kPi * (double) i / (double) kLong; a[i] = (double) x[from + i] * (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p)); }
    fft (a); std::vector<double> m (kLong / 2); for (size_t i = 0; i < m.size(); ++i) m[i] = std::abs (a[i]) * 2.0 / (0.35875 * (double) kLong); return m;
}
double near (const std::vector<double>& m, double hz) { const size_t c = (size_t) (hz * (double) kLong / kRate + 0.5); double t = 0.0; for (size_t i = c > 3 ? c - 3 : 0; i <= c + 3 && i < m.size(); ++i) t = std::max (t, m[i]); return t; }
double beside (const std::vector<double>& m, double f0)                          // the loudest that is no multiple of f0, up to 20 kHz, against the loudest that is
{
    const double bin = kRate / (double) kLong; double top = 0.0, odd = 0.0; for (size_t i = 8; (double) i * bin < 20000.0; ++i) { const double f = (double) i * bin; if (std::abs (f - std::round (f / f0) * f0) < 7.0 * bin) top = std::max (top, m[i]); else odd = std::max (odd, m[i]); } return dB (odd) - dB (top);
}
double kink (const std::vector<float>& x, size_t from, size_t to) { double t = 0.0; for (size_t i = from; i < to; ++i) t = std::max (t, (double) std::abs (x[i] - 3.0f * x[i - 1] + 3.0f * x[i - 2] - x[i - 3])); return t; }
double pitch (const std::vector<double>& m, double about)                        // the partial near there, to a fraction of a bin
{
    size_t c = (size_t) (about * (double) kLong / kRate + 0.5), t = c; for (size_t i = c - 6; i <= c + 6; ++i) if (m[i] > m[t]) t = i; const double a = std::log (m[t - 1]), b = std::log (m[t]), d = std::log (m[t + 1]); return ((double) t + 0.5 * (a - d) / (a - 2 * b + d)) * kRate / (double) kLong;
}
} // namespace

int main()
{
    // The oscillator: the pitch is that of a whole number of clocks, everything hangs on it, and a new number waits for the end of the cycle.
    const auto bare = [] (Player& p) -> Player& { return p.set ("chorus", 0).set ("pulse", 0).set ("sub", 0).set ("frequency", 20000).set ("envelope", 0).set ("resonance", 0).set ("follow", 0).set ("sustain", 10); };
    { double worst = 0.0; for (int n = 24; n <= 108; ++n) worst = std::max (worst, std::abs (1200.0 * std::log2 (2.0e6 / Generator::count (hertz (n)) / hertz (n)))); check ("C1 to C8: furthest from the scale by rounding, cents", worst < 1.1, worst); }
    for (const int note : { 45, 69, 88 }) { Player p; bare (p).ready(); const double counted = 2.0e6 / Generator::count (hertz (note)), got = pitch (spectrum (p.play (1.3, { on (note) }).l, 24000), counted); check ("measured pitch against the counted one, cents", std::abs (1200.0 * std::log2 (got / counted)) < 0.1, 1200.0 * std::log2 (got / counted)); }
    {
        Generator g; g.clear (0.0, false); g.number (2.0e6 / 96.0, 1.0, 96000.0); g.hurry(); for (int i = 0; i < 300; ++i) g.next (1, 0, 0, 0.5f); const double before = g.step(); g.number (1.0e6 / 96.0, 1.0, 96000.0); g.next (1, 0, 0, 0.5f); const double held = g.step(); for (int i = 0; i < 1000; ++i) g.next (1, 0, 0, 0.5f);
        check ("a new number waits for the end of the cycle", held == before && std::abs (g.step() / before - 2.0) < 1.0e-9, g.step() / before);
    }
    for (int what = 0; what < 3; ++what)
    {
        Player p; bare (p).set ("saw", what == 0 ? 1.0f : 0.0f).set ("pulse", what == 1 ? 1.0f : 0.0f).set ("pwm-by", 1).set ("pwm", 5).set ("sub", what == 2 ? 10.0f : 0.0f).ready(); const double f0 = 2.0e6 / Generator::count (hertz (84)) / (what == 2 ? 2.0 : 1.0), f = beside (spectrum (p.play (1.3, { on (84) }).l, 24000), f0);
        static const char* names[3] { "C6 ramp: folded back, dB", "C6 pulse: folded back, dB", "C6 sub, an octave down: folded back, dB" }; check (names[what], f < -60.0, f);
    }
    { Player p; bare (p).set ("saw", 0).set ("pulse", 1).set ("pwm-by", 1).set ("pwm", 0).ready(); const auto m = spectrum (p.play (1.3, { on (57) }).l, 24000); const double f = hertz (57), even = dB (near (m, 2 * f) / near (m, f)); check ("PWM at 0 is a square: second partial against the first, dB", even < -45.0, even); }
    { Player p, q; bare (p).set ("range", 0).ready(); bare (q).set ("range", 2).ready(); const double low = pitch (spectrum (p.play (1.3, { on (69) }).l, 24000), 220.0), high = pitch (spectrum (q.play (1.3, { on (69) }).l, 24000), 880.0); check ("16' and 4' are two octaves apart, cents off", std::abs (1200.0 * std::log2 (high / low) - 2400.0) < 0.1, 1200.0 * std::log2 (high / low) - 2400.0); }
    // The filter alone, 96 kHz, cutoff at 1 kHz.
    {
        const float g = std::tan ((float) dsp::kPi / 96.0f); const auto through = [&] (double hz, float knob) { Filter f; double s = 0.0, q = 0.0; const float r = knob * 0.1f, k = Filter::kMost * r * (1.3f - 0.3f * r); const double w = 2.0 * dsp::kPi * hz / 96000.0; for (int i = 0; i < 192000; ++i) { const double y = f.next (0.01f * (float) std::sin (w * i), g, k); if (i >= 96000) { s += y * std::sin (w * i); q += y * std::cos (w * i); } } return dB (std::hypot (s, q) / 480.0); };
        check ("24 dB for the octave above 4 kHz, dB", std::abs (through (4000, 0) - through (8000, 0) - 24.0) < 1.0, through (4000, 0) - through (8000, 0)); check ("lows with the resonance at 8, dB (without the second input -13)", through (50, 8) > -4.5, through (50, 8));
        for (const float knob : { 8.0f, 10.0f }) { Filter f; const float r = knob * 0.1f, k = Filter::kMost * r * (1.3f - 0.3f * r); std::vector<float> y (192000); for (size_t i = 0; i < y.size(); ++i) y[i] = f.next (i == 0 ? 0.1f : 0.0f, g, k); const double left = rms (y, 150000, 192000); check (knob < 9.0f ? "does not sing at 8" : "sings by itself at 10", knob < 9.0f ? left < 1.0e-3 : left > 0.1, left); }
    }
    // High-pass: what each position does to 55 Hz, against Flat.
    { double at[4]; for (int h = 0; h < 4; ++h) { Player p; bare (p).set ("high-pass", (float) h).ready(); at[h] = dB (near (spectrum (p.play (1.3, { on (33) }).l, 24000), 55.0)); } check ("HPF bass boost at 55 Hz, dB", at[0] - at[1] > 4.0 && at[0] - at[1] < 9.0, at[0] - at[1]); check ("HPF 240 Hz at 55 Hz, dB", std::abs (at[2] - at[1] + 13.0) < 1.0, at[2] - at[1]); check ("HPF 720 Hz at 55 Hz, dB", std::abs (at[3] - at[1] + 22.4) < 1.0, at[3] - at[1]); }
    // One envelope: straight up, exponentially down, in Roland's times; the gate leaves it to the filter alone.
    {
        Player p; bare (p).set ("attack", 0.2f).set ("decay", 0.5f).set ("sustain", 0).ready(); auto& six = p.as<DcoSix>(); p.play (0.1, { on (57) }); const float half = six.all()[0].env; p.play (0.1); const float top = six.all()[0].env; p.play (0.5); const float end = six.all()[0].env; check ("attack of 200 ms: half way after 100", std::abs (half - 0.5f) < 0.01f, half); check ("       and at the top after 200", top > 0.98f, top); check ("decay of 500 ms: to one hundredth after 500", std::abs (end - 0.01f) < 0.002f, end);
        Player q; bare (q).set ("amplifier", 1).set ("decay", 0.2f).set ("sustain", 0).ready(); const auto h = q.play (2.0, { on (57), off (57, 72000) }); check ("by gate the note stays while the envelope is long gone, dB", std::abs (dB (rms (h.l, 60000, 70000) / rms (h.l, 2000, 6000))) < 0.5, dB (rms (h.l, 60000, 70000) / rms (h.l, 2000, 6000))); check ("       and ends with the key, dBFS", dB (rms (h.l, 74000, 90000)) < -100.0, dB (rms (h.l, 74000, 90000)));
    }
    { Player p; bare (p).set ("release", 0.5f).ready(); std::vector<NoteEvent> e; for (const int n : { 48, 52, 55, 60 }) e.push_back (on (n)); for (const int n : { 48, 52, 55, 60 }) e.push_back (off (n, 48000)); const auto h = p.play (4.0, e).l; const double gone = dB (rms (h, 70800, 73200) / rms (h, 40000, 47000)); check ("a chord let go: after its release of 500 ms, dB", std::abs (gone + 40.0) < 2.5, gone); check ("       and silent after 3 s", rms (h, 180000, 192000) == 0.0, rms (h, 180000, 192000)); }
    // The LFO waits: nothing before half its delay, all of it after.
    { Player p; bare (p).set ("dco-lfo", 5).set ("lfo-rate", 6).set ("lfo-delay", 2).ready(); auto& six = p.as<DcoSix>(); double early = 0.0, late = 0.0; p.play (0.02, { on (57) }); const double still = six.all()[0].tone.step(); for (int i = 0; i < 40; ++i) { p.play (0.02); early = std::max (early, std::abs (std::log2 (six.all()[0].tone.step() / still))); } p.play (1.3); for (int i = 0; i < 40; ++i) { p.play (0.02); late = std::max (late, std::abs (std::log2 (six.all()[0].tone.step() / still))); } check ("LFO delay of 2 s: swing within the first 0.8 s, cents", early * 1200.0 < 0.5, early * 1200.0); check ("       and after it, cents", late * 1200.0 > 60.0, late * 1200.0); }
    // Chorus: an impulse sent through again and again shows where each line stands.
    for (int mode = 1; mode < 4; ++mode)
    {
        Ensemble c; c.prepare (192000.0); c.set (mode, false); dsp::Noise dust; std::vector<double> left, right; const int gap = 1920; double l, r;           // one look every 10 ms
        for (int k = 0; k < 420; ++k) { int at[2] {}; double top[2] {}; for (int i = 0; i < gap; ++i) { c.process (i == 0 ? 1.0 : 0.0, dust, l, r); if (i > 60) { if (std::abs (l) > top[0]) { top[0] = std::abs (l); at[0] = i; } if (std::abs (r) > top[1]) { top[1] = std::abs (r); at[1] = i; } } } left.push_back (at[0] / 192.0); right.push_back (at[1] / 192.0); }
        double lo = 99.0, hi = 0.0, sumLo = 99.0, sumHi = 0.0; for (size_t i = 20; i < left.size(); ++i) { lo = std::min (lo, left[i]); hi = std::max (hi, left[i]); sumLo = std::min (sumLo, left[i] + right[i]); sumHi = std::max (sumHi, left[i] + right[i]); }
        std::vector<double> ups; const double middle = 0.5 * (lo + hi); for (size_t i = 21; i < left.size(); ++i) if (left[i - 1] < middle && left[i] >= middle) ups.push_back ((double) i - (left[i] - middle) / (left[i] - left[i - 1])); const double hz = ups.size() > 1 ? 100.0 * (double) (ups.size() - 1) / (ups.back() - ups.front()) : 0.0;
        static const char* rate[4] { "", "chorus I: rate, Hz (published about 0.5)", "chorus II: rate, Hz (published about 0.83)", "chorus I and II: rate, Hz (published 8 to 10)" }; const double want[4] { 0, 0.5, 0.83, 9.0 }; check (rate[mode], std::abs (hz / want[mode] - 1.0) < 0.04, hz);
        if (mode < 3) { check ("       shortest delay, ms (1.62 and the filters' 0.05)", std::abs (lo - 1.68) < 0.06, lo); check ("       longest delay, ms (5.44 and the filters' 0.05)", std::abs (hi - 5.50) < 0.06, hi); } check ("       the sides move against each other: change of the sum, ms", sumHi - sumLo < 0.06, sumHi - sumLo);
    }
    { Player p; p.ready(); const auto h = p.play (4.0, { on (48), on (55), on (60), on (64) }); double both = 0.0; std::vector<float> m = h.l; for (size_t i = 0; i < m.size(); ++i) { both += (double) h.l[i] * h.r[i]; m[i] = 0.5f * (m[i] + h.r[i]); } const double alike = both / ((double) m.size() * rms (h.l, 0, m.size()) * rms (h.r, 0, m.size())), loss = dB (rms (m, 4800, m.size()) / rms (h.l, 4800, m.size())); check ("chorus I: likeness of the sides (1 is mono)", alike > 0.2 && alike < 0.9, alike); check ("       a chord summed to mono loses, dB", loss > -3.0, loss); }
    { Player p; p.set ("chorus-noise", 1).ready(); const auto h = p.play (1.0); const double n = dB (rms (h.l, 4800, 48000)); check ("chorus noise when asked for, dBFS", n > -80.0 && n < -60.0, n); }
    // Keys: six voices in turn, the first free one, all on one key.
    {
        Player p; auto& six = p.as<DcoSix>(); const auto held = [&] (int note) { for (int k = 0; k < kVoices; ++k) if (six.all()[(size_t) k].key && six.all()[(size_t) k].note == note) return k; return -1; };
        p.play (0.05, { on (48), on (52), on (55), on (59), on (62), on (65) }); const int oldest = held (48); p.play (0.05, { on (69) }); check ("the seventh key takes the voice held longest", held (69) == oldest && held (48) < 0, held (69));
        for (int mode = 0; mode < 2; ++mode) { p.set ("assign", (float) mode).ready(); int seen = 0; for (int i = 0; i < 6; ++i) { p.play (0.02, { on (60 + i) }); seen |= 1 << std::max (0, held (60 + i)); p.play (0.02, { off (60 + i) }); } check (mode == 0 ? "Poly 1: a line goes round all voices" : "Poly 2: a line stays on one voice", seen == (mode == 0 ? 63 : 1), seen); }
        p.set ("assign", 2).ready(); p.play (0.05, { on (45) }); int all = 0; for (const auto& v : six.all()) all += v.note == 45 && v.key ? 1 : 0; check ("Unison: six voices on one key", all == 6, all);
    }
    // No clicks.
    {
        const auto dull = [&] (Player& p) -> Player& { return bare (p).set ("frequency", 300).ready(); }; Player p; dull (p); std::vector<NoteEvent> e; for (const int n : { 40, 43, 47, 50, 52, 55 }) e.push_back (on (n)); e.push_back (on (57, 48000)); const auto h = p.play (2.0, e).l; check ("a stolen voice: sharpest corner, dBFS", dB (kink (h, 47990, 49000)) < -60.0, dB (kink (h, 47990, 49000)));
        Player q; q.set ("frequency", 300).set ("envelope", 0).ready(); auto a = q.play (1.0, { on (45) }).l; q.set ("chorus", 0).set ("saw", 0).set ("high-pass", 3); const auto b = q.play (0.5).l; a.insert (a.end(), b.begin(), b.end()); const double k = dB (kink (a, 47990, 52000)); check ("chorus, ramp and high-pass switched at once: sharpest corner, dBFS", k < -60.0, k);
    }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
