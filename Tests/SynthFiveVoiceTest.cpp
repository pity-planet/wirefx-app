// What makes the five-voice instrument itself: how it gives out its voices, its two sets of filter and envelope, hard
// sync and poly-mod. Numbers from published facts where there are any; the rest are properties, not likeness.
#include "../Source/dsp/effects/synth/FiveVoice.cpp"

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
    Player() { addFiveVoice (all); info = &all.all()[0]->info; fx = all.all()[0]->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info->params.size(); ++i) fx->setParameter ((int) i, info->params[i].def); fx->reset(); }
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
    // Voices: the same key gets the same voice, a new one the voice given out longest ago, and the sixth key takes the one held longest.
    {
        Player p; auto& five = p.as<FiveVoice>(); const auto held = [&] (int note) { for (int k = 0; k < kVoices; ++k) if (five.all()[(size_t) k].key && five.all()[(size_t) k].note == note) return k; return -1; };
        p.play (0.05, { on (48), on (52), on (55), on (59), on (62) }); int sum = 0; for (const int n : { 48, 52, 55, 59, 62 }) sum += 1 << std::max (0, held (n)); check ("five keys, five voices", sum == 31, sum);
        const int oldest = held (48); p.play (0.05, { on (65) }); check ("the sixth key takes the voice held longest", held (65) == oldest && held (48) < 0, held (65));
        p.play (0.02, { off (48) }); check ("letting go of the key whose voice was taken ends nothing else", held (65) == oldest && held (52) >= 0, held (65));
        const int was = held (59); p.play (0.05, { off (59) }); p.play (0.05, { on (59) }); check ("a key played again gets its voice back", held (59) == was, held (59));
        p.play (0.02, { off (52), off (55), off (59), off (62), off (65) }); const auto rest = p.play (3.0).l; int left = 0; for (const auto& v : five.all()) left += v.sounding ? 1 : 0; check ("all keys let go: voices still sounding after 3 s", left == 0 && rms (rest, 120000, 144000) == 0.0, left);
        p.set ("voices", 1); p.ready(); p.play (0.05, { on (40), on (43), on (47), on (50), on (54), on (57), on (61), on (64) }); int all = 0; for (const auto& v : five.all()) all += v.key ? 1 : 0; check ("eight voices when asked for", all == 8, all);
    }
    // Unison: every voice, the lowest key, and no new attack while a key is held.
    {
        Player p; p.set ("voices", 2).set ("filter-sustain", 2.0f).ready(); auto& five = p.as<FiveVoice>(); p.play (1.5, { on (52) }); const float before = five.all()[0].filter.value(); p.play (0.02, { on (45) }); int low = 0; for (int k = 0; k < 5; ++k) low += five.all()[(size_t) k].note == 45 ? 1 : 0;
        check ("unison: five voices on the lowest key", low == 5, low); check ("and bound keys start no new attack", five.all()[0].filter.value() <= before + 0.001f, five.all()[0].filter.value()); p.play (0.02, { on (60) }); check ("a higher key changes nothing", five.all()[0].note == 45, five.all()[0].note);
    }
    // Envelopes: the late one charges towards 6.5 V and turns at 5 V, then falls exponentially; the early one is almost straight.
    for (const bool late : { false, true })
    {
        const auto r = Contour::rates (late, kRate, 0.1, 0.4, 0.0, 0.4); Contour c; c.open(); int n = 0; float half = 0.0f, fall = 0.0f; while (c.attacks() && n < 48000) { c.next (r); if (++n == 2400) half = c.value(); } const int peak = n; while (c.value() > 0.01f && n < 480000) { c.next (r); if (++n == peak + 9600) fall = c.value(); }
        check (late ? "late: attack of 100 ms, ms" : "early: attack of 100 ms, ms", std::abs (peak / 48.0 - 100.0) < 1.0, peak / 48.0); check (late ? "late: half way up in time, level (0.675 from 6.5 V / 5 V)" : "early: half way up in time, level (0.5 is a straight line)", std::abs (half - (late ? 0.675f : 0.55f)) < 0.01f, half);
        check (late ? "late: half way down in time, level" : "early: half way down in time, level", late ? fall < 0.12f : fall > 0.33f, fall); check ("       decay of 400 ms to one hundredth, ms", std::abs ((n - peak) / 48.0 - 400.0) < 12.0, (n - peak) / 48.0);
    }
    // Filters, alone, at 96 kHz with the cutoff at 1 kHz.
    double bent[2][2] {};
    for (const bool late : { false, true })
    {
        const auto& kind = Cells::kinds (late); const float g = std::tan ((float) dsp::kPi / 96.0f); const auto through = [&] (double hz, float k, float size, int partial) { Cells c; double s = 0.0, q = 0.0; const double w = 2.0 * dsp::kPi * hz / 96000.0; for (int i = 0; i < 192000; ++i) { const double y = c.next (size * (float) std::sin (w * i), g, k, kind, 4); if (i >= 96000) { s += y * std::sin (w * partial * i); q += y * std::cos (w * partial * i); } } return std::hypot (s, q) / 48000.0 / size; };
        check (late ? "late: 24 dB for the octave above 4 kHz, dB" : "early: 24 dB for the octave above 4 kHz, dB", std::abs (dB (through (4000, 0, 0.01f, 1) / through (8000, 0, 0.01f, 1)) - 24.0) < 1.0, dB (through (4000, 0, 0.01f, 1) / through (8000, 0, 0.01f, 1)));
        check ("       lows with the resonance at 8, dB (thinner, as without compensation)", std::abs (dB (through (50, 0.8f * 1.07f * kind.most, 0.01f, 1)) + 13.4) < 1.0, dB (through (50, 0.8f * 1.07f * kind.most, 0.01f, 1)));
        for (const float r : { 8.0f, 10.0f }) { Cells c; const float q = r * 0.1f, k = kind.most * q * (1.35f - 0.35f * q); std::vector<float> y (192000); for (size_t i = 0; i < y.size(); ++i) y[i] = c.next (i == 0 ? 0.1f : 0.0f, g, k, kind); const double left = rms (y, 150000, 192000); check (r < 9.0f ? "       does not sing at 8" : "       sings by itself at 10", r < 9.0f ? left < 1.0e-3 : left > 0.05, left); if (r > 9.0f) { int up = 0; for (size_t i = 96000; i < 192000; ++i) up += y[i] >= 0.0f && y[i - 1] < 0.0f ? 1 : 0; check ("       and near its cutoff, Hz", std::abs (up - 1000) < 90, up); } }
        const float wide = std::tan ((float) dsp::kPi * 6000.0f / 96000.0f); Cells c; double h[4] {}; for (int n = 1; n < 4; ++n) { c.clear(); double s = 0.0, q = 0.0; const double w = 2.0 * dsp::kPi * 1000.0 / 96000.0; for (int i = 0; i < 96000; ++i) { const double y = c.next (0.6f * (float) std::sin (w * i), wide, 0.0f, kind, 4); if (i >= 48000) { s += y * std::sin (w * n * i); q += y * std::cos (w * n * i); } } h[n] = std::hypot (s, q); } bent[late][0] = dB (h[2] / h[1]); bent[late][1] = dB (h[3] / h[1]);
    }
    check ("late: the second harmonic leads the third, dB", bent[1][0] > bent[1][1] + 6.0, bent[1][0] - bent[1][1]); check ("early bends more: third harmonic above the late one's, dB", bent[0][1] > bent[1][1] + 10.0, bent[0][1] - bent[1][1]);
    // Oscillators: what is folded back, the pitch under sync, poly-mod.
    const auto bare = [] (Player& p) -> Player& { return p.set ("mix-b", 0).set ("spread", 0).set ("fine-b", 0).set ("cutoff", 16000).set ("env-amount", 0).set ("resonance", 0).set ("filter-keys", 0).set ("amp-sustain", 10); }; const double c6 = hertz (84), a3 = hertz (57);
    for (int revision = 0; revision < 2; ++revision) for (int what = 0; what < 4; ++what)
    {
        Player p; bare (p).set ("revision", (float) revision).set ("shape-a", what == 1 ? 1.0f : 0.0f).set ("width-a", 30); if (what >= 2) p.set ("sync", 1).set ("freq-a", 7); if (what == 3) p.set ("shape-b", 1).set ("poly-osc-b", 5).set ("poly-freq-a", 1); p.ready();
        static const char* names[4] { "C6 saw: folded back, dB", "C6 pulse: folded back, dB", "C6 hard sync a fifth up: folded back, dB", "C6 sync and poly-mod by B: folded back, dB" }; const double f = beside (spectrum (p.play (1.3, { on (84) }).l, 24000), c6); check (names[what], f < -60.0, f);
    }
    { Player p; bare (p).set ("sync", 1).set ("freq-a", 7).ready(); const auto m = spectrum (p.play (1.3, { on (57) }).l, 24000); check ("synced, oscillator A keeps the pitch of B, dB beside its partials", beside (m, a3) < -60.0, beside (m, a3)); }
    { Player p; bare (p).set ("poly-freq-a", 1).set ("poly-env", 6).set ("filter-attack", 0.001f).set ("filter-decay", 0.4f).set ("filter-sustain", 0).ready(); const auto h = p.play (2.0, { on (57) }).l; int early = 0, later = 0; for (size_t i = 480; i < 2880; ++i) early += h[i] >= 0.0f && h[i - 1] < 0.0f ? 1 : 0; for (size_t i = 72000; i < 74400; ++i) later += h[i] >= 0.0f && h[i - 1] < 0.0f ? 1 : 0; check ("the filter envelope bends oscillator A: cycles in 50 ms at the start", early > 2 * later, early); check ("       and later", later >= 10 && later <= 12, later); }
    { Player p; bare (p).set ("shape-b", 1).set ("freq-b", 3).set ("poly-osc-b", 4).set ("poly-freq-a", 1).ready(); const auto m = spectrum (p.play (1.3, { on (57) }).l, 24000); const double side = beside (m, a3); check ("B moves A at audio rate: partials beside the harmonics, dB", side > -20.0, side); }
    { Player p; bare (p).set ("shape-b", 1).set ("freq-b", 24).set ("poly-osc-b", 7).set ("poly-filter", 1).set ("cutoff", 1500).ready(); const auto a = p.play (1.3, { on (45) }).l; Player q; bare (q).set ("cutoff", 1500).ready(); const auto b = q.play (1.3, { on (45) }).l; double d = 0.0; for (size_t i = 24000; i < 48000; ++i) d += ((double) a[i] - b[i]) * ((double) a[i] - b[i]); check ("B moves the filter at audio rate: difference against without, dB", 10.0 * std::log10 (d / 24000.0) - dB (rms (b, 24000, 48000)) > -20.0, 10.0 * std::log10 (d / 24000.0) - dB (rms (b, 24000, 48000))); }
    // Voices differ, by a fixed amount: unison beats, and without spread it stands still.
    for (const float s : { 0.0f, 100.0f }) { Player p; bare (p).set ("voices", 2).set ("spread", s).set ("cutoff", 400).ready(); const auto h = p.play (4.0, { on (57) }).l; double lo = 1.0e9, hi = 0.0; for (size_t i = 24000; i + 2400 <= h.size(); i += 2400) { const double r = rms (h, i, i + 2400); lo = std::min (lo, r); hi = std::max (hi, r); } const double beat = dB (hi / lo); check (s == 0.0f ? "unison without spread stands still, dB" : "unison with full spread beats, dB", s == 0.0f ? beat < 0.3 : beat > 3.0, beat); }
    // No clicks: a stolen voice and knobs thrown from end to end, against what the sound does by itself.
    {
        Player p; p.set ("cutoff", 300).set ("env-amount", 0).set ("resonance", 0).set ("filter-keys", 0).ready(); std::vector<NoteEvent> e; for (const int n : { 40, 43, 47, 50, 52 }) e.push_back (on (n)); e.push_back (on (55, 48000)); const auto h = p.play (2.0, e).l; check ("a stolen voice: sharpest corner, dBFS", dB (kink (h, 47990, 49000)) < -60.0, dB (kink (h, 47990, 49000)));
        Player q; q.set ("cutoff", 300).set ("env-amount", 0).set ("resonance", 0).ready(); auto a = q.play (1.0, { on (45) }).l; q.set ("mix-a", 0).set ("mix-b", 0); const auto b = q.play (0.5).l; a.insert (a.end(), b.begin(), b.end()); const double k = kink (a, 47990, 52000) / kink (a, 24000, 47000); check ("both oscillators shut at once: sharpest corner against before", k < 3.0, k);
        Player s; s.set ("cutoff", 300).set ("env-amount", 0).ready(); auto c = s.play (1.0, { on (45) }).l; s.set ("revision", 0).set ("shape-a", 1).set ("shape-b", 1).set ("cutoff", 900); const auto d = s.play (0.5).l; c.insert (c.end(), d.begin(), d.end()); check ("revision, shapes and cutoff switched at once: sharpest corner, dBFS", dB (kink (c, 47990, 52000)) < -60.0, dB (kink (c, 47990, 52000)));
    }
    { Player p; p.set ("voices", 1).set ("poly-osc-b", 3).set ("poly-freq-a", 1).set ("poly-filter", 1).set ("wheel-to", 6).set ("lfo-amount", 3).set ("revision", 0).ready(); std::vector<NoteEvent> e; for (const int n : { 45, 52, 57, 60, 64, 67, 71, 76 }) e.push_back (on (n)); const auto t = std::chrono::steady_clock::now(); p.play (4.0, e); const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 4.0 * 100.0; check ("eight voices with everything moving, % of a core", load < 25.0, load); }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
