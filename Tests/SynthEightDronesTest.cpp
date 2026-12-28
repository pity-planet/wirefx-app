// What makes the Eight Drones themselves: who bends whom, hands that press and let go slowly, hold, two lines whose
// clock moves, and a loop through everything that stays within bounds. "--print" shows every number.
#include "../Source/dsp/effects/synth/EightDrones.cpp"
#include "bench/Signals.h"

#include <cstdio>
#include <cstring>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0; bool all = false;
void check (const std::string& what, bool ok, double value) { ++checks; if (! ok) ++bad; if (! ok || all) std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), value); }
NoteEvent on (int note, double hard = 1.0) { NoteEvent e; e.note = (unsigned char) note; e.value = (float) hard; return e; }
NoteEvent off (int note) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; return e; }
NoteEvent other (NoteEvent::Kind k, float v = 0.0f) { NoteEvent e; e.kind = k; e.value = v; return e; }
struct At { double at; NoteEvent e; }; using Set = std::vector<std::pair<std::string, double>>; using Wave = std::vector<double>;
Registry& registry() { static Registry r; static const bool once = [] { synth::addEightDrones (r); return true; }(); (void) once; return r; }
struct Player
{
    const EffectDef* d = registry().find ("synth.eight-drones"); std::unique_ptr<Effect> fx = d->create();
    explicit Player (const Set& s) { fx->prepare (kRate, 512); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); set (s); fx->reset(); }
    void set (const Set& s) { for (const auto& [id, v] : s) { bool found = false; for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, (float) v); found = true; } if (! found) check ("no such dial: " + id, false, 0); } }
    Wave play (const std::vector<At>& what, double seconds)
    {
        const int total = (int) (seconds * kRate); std::vector<float> l ((size_t) total), r ((size_t) total); size_t next = 0; std::vector<NoteEvent> now;
        for (int at = 0; at < total; at += 64) { const int n = std::min (64, total - at); now.clear(); while (next < what.size() && what[next].at * kRate < at + n) { now.push_back (what[next].e); now.back().offset = std::max (0, (int) (what[next].at * kRate) - at); ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); fx->process (b); }
        return Wave (l.begin(), l.end());
    }
    int open() const { int n = 0; for (int i = 0; i < 8; ++i) n += fx->readout (i) > 0.05f; return n; }
};
struct Picture
{
    static constexpr int N = 65536; std::vector<double> p; Picture (const Wave& x, double from)
    { std::vector<bench::Complex> d (N); const size_t a = (size_t) (from * kRate); for (size_t i = 0; i < N; ++i) { const double w = 6.283185307179586 * (double) i / N; d[i] = (0.35875 - 0.48829 * std::cos (w) + 0.14128 * std::cos (2 * w) - 0.01168 * std::cos (3 * w)) * (a + i < x.size() ? x[a + i] : 0.0); } bench::Fft::of (N).forward (d); for (size_t i = 0; i <= N / 2; ++i) p.push_back (std::norm (d[i])); }
    double near (double hz, int wide = 8) const { const int c = (int) std::lround (hz * N / kRate); double s = 0.0; for (int i = std::max (0, c - wide); i <= std::min (N / 2, c + wide); ++i) s += p[(size_t) i]; return s; }
    double sum (double lo, double hi) const { double s = 0.0; for (int i = (int) (lo * N / kRate); i <= (int) (hi * N / kRate) && i <= N / 2; ++i) s += p[(size_t) i]; return s; }
    double peak (double lo, double hi) const { int b = (int) (lo * N / kRate); for (int i = b; i <= (int) (hi * N / kRate); ++i) if (p[(size_t) i] > p[(size_t) b]) b = i; return b * kRate / N; }
};
double db (double p) { return 10.0 * std::log10 (p + 1e-30); }
double rms (const Wave& x, double a, double b) { double s = 0.0; const size_t i0 = (size_t) (a * kRate), i1 = std::min (x.size(), (size_t) (b * kRate)); for (size_t i = i0; i < i1; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, i1 - i0)); }
double top (const Wave& x) { double m = 0.0; for (const double v : x) m = std::isfinite (v) ? std::max (m, std::abs (v)) : 1e9; return m; }
double rough (const Wave& x, double a, double b) { double m = 0.0; for (size_t i = (size_t) (a * kRate) + 2; i < (size_t) (b * kRate) && i < x.size(); ++i) m = std::max (m, std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return m; }
const Set organ { { "keys", 1 }, { "source12", 1 }, { "source34", 1 }, { "source56", 1 }, { "source78", 1 }, { "delaymix", 0 }, { "drivemix", 0 }, { "sharp12", 0 }, { "sharp34", 0 }, { "sharp56", 0 }, { "sharp78", 0 } };
Set with (Set a, const Set& b) { a.insert (a.end(), b.begin(), b.end()); return a; }
constexpr int kSensor[8] { 48, 50, 52, 53, 55, 57, 59, 60 };
} // namespace

int main (int argc, char** argv)
{
    all = argc > 1 && std::strcmp (argv[1], "--print") == 0; using K = NoteEvent::Kind; const char* pairs[4] { "12", "34", "56", "78" };
    // Who bends whom. One voice of each pair, tuned apart; a pair that is bent shows sums and differences.
    for (int one = 0; one < 2; ++one)
    {
        const double note[4] { 50.0, 57.37, 63.2, 70.61 }, low[4] { 36, 48, 48, 60 }; const int from2[4] { 1, 0, 3, 2 }, from1[4] { 3, 0, 1, 2 }; bool right = true;
        for (int t = 0; t < 4; ++t) for (int s = 0; s < 4; ++s) if (s != t)
        {
            Set x = with (organ, { { "structure", one }, { std::string ("source") + pairs[t], 0 }, { std::string ("mod") + pairs[t], 1.5 } }); for (int q = 0; q < 4; ++q) x.push_back ({ "tune" + std::to_string (2 * q + 1), note[q] - low[q] });
            const Picture p (Player (x).play ({ { 0, on (kSensor[2 * t]) }, { 0, on (kSensor[2 * s]) } }, 1.8), 0.4); const double low2 = synth::hertz (note[t]), a = p.peak (low2 - 3, low2 + 25), b = synth::hertz (note[s]), side = db ((p.near (a + b) + p.near (std::abs (a - b))) / p.near (a)); const bool wanted = (one ? from1 : from2)[t] == s;
            if (all) std::printf ("      %s, %s on %s: %6.1f dB%s\n", one ? "one loop " : "two loops", pairs[s], pairs[t], side, wanted ? "   <" : ""); right = right && (wanted ? side > -25.0 : side < -90.0);
        }
        check (one ? "one loop: 12 bends 34 bends 56 bends 78 bends 12, and nobody else (manual)" : "two loops: 12 with 34 and 56 with 78, and nobody else (manual)", right, one);
    }
    { double moved[2]; int k = 0; for (const int v : { 0, 6 }) { const Set s = with (organ, { { "source12", 2 }, { "source78", 2 }, { "mod12", 3 }, { "mod78", 3 }, { "freqa", 0.03 }, { "freqb", 0.03 } }); Player still (with (s, { { "mod12", 0 }, { "mod78", 0 } })), bent (s); const double a = Picture (still.play ({ { 0, on (kSensor[v]) } }, 1.8), 0.4).peak (40, 2000), b = Picture (bent.play ({ { 0, on (kSensor[v]) } }, 1.8), 0.4).peak (40, 2000); moved[k++] = b - a; } check ("the same Mod moves a low and a high voice by the same hertz: low", moved[0] > 100.0, moved[0]); check ("so the low one is bent much further (manual), hertz apart", std::abs (moved[0] - moved[1]) < 4.0, moved[1] - moved[0]); }
    // Hands
    { const auto rise = [] (double hard) { const auto x = Player (organ).play ({ { 0, on (kSensor[4], hard) } }, 6.0); const double full = rms (x, 5.0, 6.0); for (double t = 0.0; t < 5.0; t += 0.01) if (rms (x, t, t + 0.02) > 0.63 * full) return std::pair (t, full); return std::pair (9.0, full); }; const auto a = rise (1.0), b = rise (0.3); check ("a firm touch opens in, s", a.first < 0.06, a.first); check ("a light one in, s", b.first > 0.25 && b.first < 1.2, b.first); check ("and only part of the way, dB", 20 * std::log10 (b.second / a.second) < -8.0, 20 * std::log10 (b.second / a.second)); }
    { const auto x = Player (organ).play ({ { 0, on (55) }, { 1, off (55) } }, 26.0), y = Player (with (organ, { { "fast", 3 } })).play ({ { 0, on (55) }, { 1, off (55) } }, 3.0); const double full = rms (x, 0.8, 1.0); double t = 1.0; while (t < 25.5 && rms (x, t, t + 0.05) > 0.001 * full) t += 0.05; check ("let go: 60 dB down after about 20 s (review), s", t - 1.0 > 17.0 && t - 1.0 < 24.0, t - 1.0); t = 1.0; while (t < 2.9 && rms (y, t, t + 0.05) > 0.001 * full) t += 0.05; check ("with Fast, s", t - 1.0 < 1.2, t - 1.0); }
    { Player p (with (organ, { { "hold1", 5 }, { "hold2", 5 }, { "fast", 2 } })); p.play ({ { 0, on (48) }, { 0.2, off (48) } }, 1.0); check ("Hold at 5: the slow four stay", p.open() == 4, p.open()); p.set ({ { "hold2", 8 } }); p.play ({}, 1.0); check ("the fast four join from about 7 on (review)", p.open() == 8, p.open()); const auto x = p.play ({ { 60.0, other (K::allOff) } }, 64.0); check ("a drone stands for a minute, dB", std::abs (20 * std::log10 (rms (x, 55, 60) / rms (x, 5, 10))) < 1.5, 20 * std::log10 (rms (x, 55, 60) / rms (x, 5, 10))); check ("until all notes are off", rms (x, 63, 64) == 0.0, rms (x, 63, 64)); }
    // Four ways to use the keys
    { Player p (with (organ, { { "keys", 0 } })); const double f = Picture (p.play ({ { 0, on (46) } }, 1.8), 0.4).peak (60, 1000); check ("nearest voice: B flat 2 finds the voice on A2, Hz", std::abs (f - 110.0) < 1.0, f); p.play ({ { 0, on (55) }, { 0, on (59) }, { 0, on (62) } }, 0.5); check ("a chord of four keys opens four voices", p.open() == 4, p.open()); }
    { const double f = Picture (Player (with (organ, { { "keys", 2 } })).play ({ { 0, on (61) } }, 1.8), 0.4).peak (60, 1000); check ("tune to keys: C sharp 4 is C sharp 4, cents off", std::abs (1200 * std::log2 (f / synth::hertz (61))) < 8.0, 1200 * std::log2 (f / synth::hertz (61))); }
    { Player p (with (organ, { { "keys", 3 } })); const double f = Picture (p.play ({ { 0, on (62) } }, 1.8), 0.4).peak (60, 90); check ("transpose all: D4 moves all eight up two, the lowest to E2, Hz", std::abs (f - 82.4) < 1.0 && p.open() == 8, f); }
    // The two square waves
    { synth::HyperLfo o; o.reset(); int levels[3] {}; double both = 0.0; for (int i = 0; i < 1000000; ++i) { o.next (0.001, 0.00137, false); ++levels[(int) std::lround (2.0 * o.sum)]; both += o.both; } check ("Or: three levels, the middle one half of the time", std::abs (levels[1] / 1.0e6 - 0.5) < 0.02 && levels[0] > 200000 && levels[2] > 200000, levels[1] / 1.0e6); check ("And: up a quarter of the time", std::abs (both / 1.0e6 - 0.25) < 0.02, both / 1.0e6); }
    // The lines
    { synth::ClockedLine d; d.prepare (72000.0); int at = 0; double best = 0.0; for (int i = 0; i < 12000; ++i) { const double y = d.process (i == 100 ? 1.0 : 0.0, 9600.0); if (y > best) { best = y; at = i - 100; } } check ("a line of 200 ms, samples", at == 9600 && best > 0.9, at); }
    { synth::ClockedLine d; d.prepare (72000.0); Wave y; for (int i = 0; i < 9600; ++i) d.process (std::sin (6.283185307179586 * 500.0 * i / kRate), 9600.0); for (int i = 0; i < 4800; ++i) y.push_back (d.process (0.0, 4800.0)); int z = 0; for (size_t i = 1; i < y.size(); ++i) z += y[i - 1] < 0.0 && y[i] >= 0.0; check ("the clock at double speed: what is on its way comes out an octave up, Hz", std::abs (z / 0.1 - 1000.0) < 25.0, z / 0.1); }
    { double left[2], most = 0.0; int k = 0; for (const double f : { 4.8, 6.5 }) { Player p (with (organ, { { "fast", 3 }, { "delaymix", 5 }, { "feedback", f }, { "delaymod", 0 } })); const auto x = p.play ({ { 0, on (55) }, { 0.5, off (55) }, { 40.0, other (K::allOff) } }, 45.0); left[k++] = 20 * std::log10 (rms (x, 35, 40) / rms (x, 0.6, 1.6) + 1e-9); most = std::max (most, top (x)); if (f > 6) check ("silent after all notes off", rms (x, 44, 45) == 0.0, rms (x, 44, 45)); } check ("feedback below the middle dies away, dB after 35 s", left[0] < -40.0, left[0]); check ("just above it sings on (manual), dB after 35 s", left[1] > -12.0, left[1]); check ("and stays within bounds", most < 1.6, most); }
    // Everything against everything
    { double most = 0.0; bool alive = true, over = true; for (int k = 0; k < 6; ++k) { Set s { { "hold1", 10 }, { "hold2", 10 }, { "feedback", 10 }, { "delaymod", 10 }, { "delaysource", k % 3 }, { "delaymix", 5 + k }, { "drive", 10 }, { "drivemix", 2 * k }, { "totalfb", k > 2 }, { "vibrato", 1 }, { "structure", k % 2 }, { "lfomode", k % 4 } }; for (const auto* q : pairs) { s.push_back ({ std::string ("mod") + q, 10 }); s.push_back ({ std::string ("sharp") + q, 10 }); s.push_back ({ std::string ("source") + q, k > 2 ? 2 : 0 }); } Player p (s); const auto x = p.play ({ { 0, on (40) }, { 0, on (50) }, { 0, on (60) }, { 0, on (70) }, { 12.0, other (K::allOff) } }, 16.0); most = std::max (most, top (x)); alive = alive && rms (x, 10, 12) > 0.001; over = over && rms (x, 15, 16) == 0.0; } check ("every dial at its end, total feedback: never above 1.6", most < 1.6, most); check ("it does not choke itself", alive, 0); check ("and is silent 3 s after all notes off", over, 0); }
    { const auto x = Player ({ { "source34", 2 }, { "source56", 2 }, { "mod34", 5 }, { "mod56", 5 }, { "totalfb", 0 } }).play ({ { 0, on (53) }, { 0, on (57) } }, 2.0), y = Player ({ { "source34", 2 }, { "source56", 2 }, { "mod34", 5 }, { "mod56", 5 }, { "totalfb", 1 } }).play ({ { 0, on (53) }, { 0, on (57) } }, 2.0); double d = 0.0, e = 0.0; for (size_t i = 48000; i < x.size(); ++i) { d += (x[i] - y[i]) * (x[i] - y[i]); e += x[i] * x[i]; } check ("total feedback changes the sound, dB of difference", db (d / e) > -6.0, db (d / e)); }
    // Clean where it should be, and nothing that clicks
    { double worst = -200.0; for (const double push : { 1.0, 6.0, 40.0 }) { synth::Generator g; dsp::HalfBand<12> d1 { 0.02 }; dsp::HalfBand<5> d2 { 0.13 }; Wave x; const double f = synth::hertz (84); for (int i = 0; i < 96000; ++i) { double b[4]; for (double& v : b) v = g.next (f / 192000.0, push); const double u = d2.down (b[0], b[1]), v = d2.down (b[2], b[3]); x.push_back (d1.down (u, v)); } const Picture p (x, 0.4); double in = 0.0; for (double h = f; h < 20000.0; h += f) in += p.near (h); const double s = db ((p.sum (20, 20000) - in) / in); if (all) std::printf ("      triangle driven %2.0f times at C6: between the harmonics %.1f dB\n", push, s); worst = std::max (worst, s); } check ("folded down at C6, triangle to square, dB", worst < -60.0, worst); }
    { double worst = 0.0; for (const auto& s : Set { { "sharp34", 6 }, { "mod34", 6 }, { "structure", 0 }, { "hold1", 6 }, { "pitch1", -5 }, { "delaymix", 8 }, { "drivemix", 6 }, { "drive", 8 }, { "source34", 1 }, { "totalfb", 1 }, { "fast", 3 }, { "vibrato", 1 }, { "feedback", 5 } }) { Player p ({}); p.play ({ { 0, on (50) }, { 0, on (53) }, { 0, on (57) } }, 1.0); p.set ({ s }); const auto x = p.play ({}, 1.5); const double q = rough (x, 0.0, 0.04) / rough (x, 0.5, 1.5); if (all) std::printf ("      %-10s turned at once: %.2f times the curvature it has afterwards\n", s.first.c_str(), q); worst = std::max (worst, q); } check ("no click when a dial jumps", worst < 2.0, worst); }
    { Player p (with (organ, { { "keys", 2 } })); const auto x = p.play ({ { 0, on (60) }, { 0.5, off (60) }, { 0.6, on (60) }, { 1.0, other (K::allOff) } }, 2.0); const double q = rough (x, 0.48, 1.9) / rough (x, 0.3, 0.45); check ("no click when a key is let go, touched again or all are stopped", q < 1.5, q); }
    std::printf ("Eight Drones: %d checks, %d failed\n", checks, bad); return bad > 0;
}
