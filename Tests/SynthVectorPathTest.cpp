// Vector Path: is the point where it should be, do the lists keep their time, and does either go on without the other?
// With --table: loudness of every sound, to level them.
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/effects/synth/VectorPath.cpp"

#include <cstdio>
#include <cstring>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0; int checks = 0, bad = 0;
void check (const char* what, bool ok, double value) { ++checks; if (! ok) ++bad; std::printf ("%s  %-74s %.4g\n", ok ? "ok  " : "FAIL", what, value); }
struct At { double at; NoteEvent e; };
NoteEvent event (NoteEvent::Kind k, int note, float v) { NoteEvent e; e.kind = k; e.note = (unsigned char) note; e.value = v; return e; }
NoteEvent on (int note, float v = 0.8f) { return event (NoteEvent::Kind::on, note, v); }

struct Player
{
    Registry registry; std::unique_ptr<Effect> fx; const EffectInfo* info = nullptr; double bpm = 120.0, now = 0.0; std::vector<double> x, y, step;   // one reading every 32 samples
    Player() { synth::addVectorPath (registry); const auto* d = registry.all().front().get(); info = &d->info; fx = d->create(); fx->prepare (kRate, 512); for (size_t i = 0; i < info->params.size(); ++i) fx->setParameter ((int) i, info->params[i].def); }
    Player& set (const std::string& id, double v) { for (size_t i = 0; i < info->params.size(); ++i) if (info->params[i].id == id) { fx->setParameter ((int) i, (float) v); return *this; } check (("no dial called " + id).c_str(), false, 0); return *this; }
    Player& source (const std::string& id, const std::string& name) { for (const auto& p : info->params) if (p.id == id) for (size_t c = 0; c < p.choices.size(); ++c) if (p.choices[c] == name) return set (id, (double) c); check (("no source called " + name).c_str(), false, 0); return *this; }
    Player& all (const std::string& name) { for (const char* o : { "osc-a", "osc-b", "osc-c", "osc-d" }) source (o, name); return *this; }
    Player& go() { fx->reset(); return *this; }
    std::vector<float> play (std::vector<At> what, double seconds, std::vector<float>* right = nullptr)
    {
        const int total = (int) (seconds * kRate); std::vector<float> l ((size_t) total), r ((size_t) total); size_t next = 0; std::vector<NoteEvent> n; x.clear(); y.clear(); step.clear();
        for (int at = 0; at < total; at += 32) { const int m = std::min (32, total - at); n.clear(); while (next < what.size() && what[next].at * kRate < at + m) { n.push_back (what[next].e); n.back().offset = std::max (0, (int) (what[next].at * kRate) - at); ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = m; b.transport.bpm = bpm; b.notes = n.data(); b.numNotes = (int) n.size(); fx->process (b); x.push_back (fx->readout (0)); y.push_back (fx->readout (1)); step.push_back (fx->readout (2)); }
        if (right != nullptr) *right = r; return l;
    }
};
double rms (const std::vector<float>& x, double a, double b) { double s = 0.0; const size_t i0 = (size_t) (a * kRate), i1 = std::min (x.size(), (size_t) (b * kRate)); for (size_t i = i0; i < i1; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, i1 - i0)); }
double db (double v) { return 20.0 * std::log10 (v + 1e-12); }
double most (const std::vector<double>& v, double from = 0.0) { double m = 0.0; for (size_t i = (size_t) (from * kRate / 32); i < v.size(); ++i) m = std::max (m, std::abs (v[i] - v[(size_t) (from * kRate / 32)])); return m; }
double changesAt (const std::vector<double>& v, int nth) { for (size_t i = 1; i < v.size(); ++i) if (v[i] != v[i - 1] && --nth == 0) return (double) i * 32.0 / kRate; return -1.0; }
double difference (const std::vector<float>& a, const std::vector<float>& b) { double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }

double window (double t) { const double a = 6.283185307179586 * t; return 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a); }
// The loudest line below 18 kHz that is no harmonic of the note, against the whole.
double foreign (const std::vector<float>& x, double hz)
{
    const size_t n = 32768, from = (size_t) (0.3 * kRate); std::vector<std::complex<double>> a (n); double sum = 0.0;
    for (size_t i = 0; i < n; ++i) { const double t = window ((double) i / (double) n); a[i] = x[from + i] * t; sum += (double) x[from + i] * x[from + i]; }
    synth::transform (a); double worst = 0.0; const double bin = kRate / (double) n;
    for (size_t k = 8; k < (size_t) (18000.0 / bin); ++k) { const double f = (double) k * bin, off = std::abs (f - hz * std::round (f / hz)); if (off > 9.0 * bin) worst = std::max (worst, std::abs (a[k])); }
    return db (worst * 2.0 / (0.35875 * (double) n) / std::sqrt (2.0 * sum / (double) n));
}
// What is heard of a click: everything above 7 kHz.
double clicks (const std::vector<float>& x, double from) { dsp::Biquad a, b; a.highpass (kRate, 7000, 0.54); b.highpass (kRate, 7000, 1.31); double p = 0.0; for (size_t i = 0; i < x.size(); ++i) { const double v = b.process (a.process (x[i])); if (i > (size_t) (from * kRate)) p = std::max (p, std::abs (v)); } return p; }
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "--table") == 0)
    {
        for (int s = 0; s < 16; ++s) { Player p; p.set ("sound", s).go(); std::vector<float> r; const auto l = p.play ({ { 0, on (57) } }, 4.0, &r); Player q; q.set ("sound", s).go(); std::vector<float> r2; const auto c = q.play ({ { 0, on (48) }, { 0, on (55) }, { 0, on (60) }, { 0, on (64) } }, 4.0, &r2); double top = 0.0; for (const float v : c) top = std::max (top, (double) std::abs (v)); double corr = 0.0, a = 1e-12, b = 1e-12; for (size_t i = 0; i < c.size(); ++i) { corr += (double) c[i] * r2[i]; a += (double) c[i] * c[i]; b += (double) r2[i] * r2[i]; }
            std::printf ("%-18s one key %6.1f  chord %6.1f dBFS  peak %.2f  L-R %4.1f dB  alike %.2f\n", p.info->params[0].choices[(size_t) s].c_str(), db (std::sqrt (0.5 * (rms (l, 0.1, 3) * rms (l, 0.1, 3) + rms (r, 0.1, 3) * rms (r, 0.1, 3)))), db (std::sqrt (0.5 * (rms (c, 0.1, 3) * rms (c, 0.1, 3) + rms (r2, 0.1, 3) * rms (r2, 0.1, 3)))), top, db (rms (c, 0, 4)) - db (rms (r2, 0, 4)), corr / std::sqrt (a * b)); }
        return 0;
    }
    { const char* osc[] { "osc-a", "osc-b", "osc-c", "osc-d" }; const double cx[] { -100, 0, 100, 0 }, cy[] { 0, 100, 0, -100 };
      for (int c = 0; c < 4; ++c) { std::vector<float> first; for (int k = 0; k < 2; ++k) { Player p; p.all ("Saw").set ("path", 1).set ("x", cx[c]).set ("y", cy[c]).set ("space", -100); for (int o = 0; o < 4; ++o) if (o != c) p.source (osc[o], k == 0 ? "Buzz" : "Square"); p.go(); const auto x = p.play ({ { 0, on (57) } }, 0.5); if (k == 0) first = x; else check ((std::string ("in its corner only source ") + "ABCD"[c] + " is heard: what the others play changes by").c_str(), difference (first, x) < 1e-6 && rms (x, 0.1, 0.5) > 0.01, difference (first, x)); } } }
    { Player p; p.all ("Sine").set ("path", 1).set ("space", -100).set ("width", 0).go(); const auto mid = p.play ({ { 0, on (57) } }, 1.0); Player q; q.all ("Sine").set ("path", 1).set ("x", -100).set ("space", -100).set ("width", 0).go(); const auto edge = q.play ({ { 0, on (57) } }, 1.0); check ("four quarters make a whole: middle against corner, dB, with detuning", std::abs (db (rms (mid, 0.02, 0.1)) - db (rms (edge, 0.02, 0.1))) < 0.6, db (rms (mid, 0.02, 0.1)) - db (rms (edge, 0.02, 0.1))); }
    // The owner's demonstration: either stands still while the other goes on.
    { Player p; p.set ("path", 1).set ("x", -60).set ("y", 20).source ("osc-a", "List: Vowel walk").go(); p.play ({ { 0, on (57) } }, 3.0); check ("point still, list goes on: the point moves by", most (p.x) + most (p.y) < 1e-6, most (p.x) + most (p.y)); check ("and the steps by at least three", most (p.step) >= 3.0, most (p.step)); }
    { Player p; p.set ("path", 3).all ("Saw").go(); p.play ({ { 0, on (57) } }, 3.0); check ("plain waves, path goes on: steps", most (p.step) == 0.0, most (p.step)); check ("and the point crosses the square, of 2", most (p.x) > 1.9, most (p.x)); }
    // Times: 24 units are a quarter note.
    { Player p; p.set ("path", 1).set ("step-sync", 2).source ("osc-a", "List: Sixteen gates").go(); p.bpm = 150.0; p.play ({ { 0, on (57) } }, 2.0); const double t = changesAt (p.step, 8) - changesAt (p.step, 4); check ("four steps of six units at 150 a minute take 0.4 s", std::abs (t - 0.4) < 0.0015, t); }
    { Player p; p.set ("path", 1).set ("step-sync", 1).source ("osc-a", "List: Sixteen gates").go(); p.bpm = 150.0; p.play ({ { 0, on (57) } }, 2.0); const double t = changesAt (p.step, 8) - changesAt (p.step, 4); check ("left alone its clock runs at 105 a minute: 0.5714 s", std::abs (t - 0.5714) < 0.0015, t); }
    { Player p; p.set ("path", 1).set ("step-sync", 1).set ("step-time", 50).source ("osc-a", "List: Sixteen gates").go(); p.play ({ { 0, on (57) } }, 2.0); const double t = changesAt (p.step, 8) - changesAt (p.step, 4); check ("half the duration: 0.2857 s", std::abs (t - 0.2857) < 0.0015, t); }
    { Player p; p.set ("path", 2).set ("space", -100).set ("p0x", -100).set ("p0y", 0).set ("p1x", 100).set ("p1y", 0).set ("p1t", 1).set ("p2x", 0).set ("p2y", 100).set ("p2t", 0.5).set ("p3x", 0).set ("p3y", -100).set ("p3t", 0.25).set ("loop", 4).go(); p.play ({ { 0, on (57) } }, 3.0); const auto at = [&] (const std::vector<double>& v, double t) { return v[(size_t) (t * kRate / 32)]; };
      check ("my points: half way to point 1 after half its second", std::abs (at (p.x, 0.5)) < 0.01, at (p.x, 0.5)); check ("point 2 after 1.5 s", at (p.y, 1.5) > 0.97, at (p.y, 1.5)); check ("point 3 after 1.75 s", at (p.y, 1.75) < -0.96, at (p.y, 1.75)); check ("loop of 2 and 3: back at 2 after 2.0 s", at (p.y, 2.0) > 0.96, at (p.y, 2.0)); check ("A-C stays away from the loop", std::abs (at (p.x, 2.4)) < 0.01, at (p.x, 2.4)); }
    { Player p; p.set ("path", 2).set ("p1t", 1).set ("path-sync", 2).go(); p.bpm = 240.0; p.play ({ { 0, on (57) } }, 1.0); check ("on the tempo: a second at 120 is half of one at 240, A-C at 0.25 s", std::abs (p.x[(size_t) (0.25 * kRate / 32)] + 0.5) < 0.02, p.x[(size_t) (0.25 * kRate / 32)]); }
    { Player p; p.set ("path", 1).set ("x", -100).set ("wheel", 0).go(); p.play ({ { 0, on (57) }, { 0.3, event (NoteEvent::Kind::modulation, 0, 1.0f) }, { 0.6, event (NoteEvent::Kind::pressure, 0, 1.0f) } }, 1.0); check ("the wheel takes the point to C", p.x[(size_t) (0.55 * kRate / 32)] > 0.99, p.x[(size_t) (0.55 * kRate / 32)]); check ("pressure takes it to B", p.y.back() > 0.99, p.y.back()); }
    { Player p; p.set ("path", 1).set ("step-start", 100).source ("osc-a", "List: Sixteen gates").go(); p.play ({ { 0, on (57, 1.0f) } }, 0.05); const double hard = p.step.back(); p.go(); p.play ({ { 0, on (57, 0.01f) } }, 0.05); check ("a hard touch starts at the last step, a soft one at the first", hard == 16.0 && p.step.back() == 1.0, hard); }
    // Folding, on C6.
    { double worst = -200.0; std::string who; for (int w = 0; w < synth::wStrings; ++w) { Player p; p.set ("sound", 4).all (synth::kWaveNames[w]).set ("path", 1).set ("x", -100).set ("space", -100).set ("wheel", 0).go(); const double f = foreign (p.play ({ { 0, on (84) } }, 1.2), 1046.502); if (f > worst) { worst = f; who = synth::kWaveNames[w]; } } check (("folding on C6, the worst single wave is " + who + ", dB").c_str(), worst < -60.0, worst); }
    // Clicks: sines only, so nothing belongs above 7 kHz.
    { Player p; p.set ("sound", 9).all ("Sine").set ("path", 1).set ("space", -100).go(); std::vector<At> w; for (int i = 0; i < 24; ++i) w.push_back ({ 0.05 * i, on (45 + 2 * i) }); const auto x = p.play (w, 2.0); double top = 0.0; for (const float v : x) top = std::max (top, (double) std::abs (v)); check ("24 keys on eight voices: above 7 kHz, dB below the peak", db (clicks (x, 0.0) / top) < -50.0, db (clicks (x, 0.0) / top)); }
    { Player p; p.set ("sound", 4).all ("List: Vowel walk").set ("path", 1).set ("x", -100).set ("space", -100).set ("step-time", 20).set ("cutoff", -40).set ("step-fade", 0).go(); const auto x = p.play ({ { 0, on (57) } }, 2.0); double top = 0.0; for (const float v : x) top = std::max (top, (double) std::abs (v)); check ("steps without a crossfade still do not click, dB below the peak", db (clicks (x, 0.1) / top) < -50.0, db (clicks (x, 0.1) / top)); }
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
