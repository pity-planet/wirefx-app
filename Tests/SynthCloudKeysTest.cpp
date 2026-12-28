// What makes the cloud keys themselves: where grains start, how many there are, what they are made of, and whether a
// standing spectrum stands. Everything is measured against what the settings say.
#include "../Source/dsp/effects/synth/Instrument.h"
namespace mr::synth { void addCloudKeys (mr::Registry&); }
#ifdef MR_SYNTH_ALONE
#include "../Source/dsp/effects/synth/CloudKeys.cpp"
#endif
#include "bench/AllocationHooks.h"

#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kTau = 6.283185307179586; int bad = 0;
void check (const char* what, bool ok, double value) { std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what, value); if (! ok) ++bad; }
double db (double x) { return 20.0 * std::log10 (x + 1.0e-12); }
void wav (const std::string& path, const std::vector<std::vector<float>>& c, int rate)
{
    std::ofstream f (path, std::ios::binary); const auto u32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); }; const auto u16 = [&] (int v) { const auto s = (uint16_t) v; f.write ((const char*) &s, 2); };
    const auto n = (uint32_t) c[0].size(), w = (uint32_t) c.size(); f.write ("RIFF", 4); u32 (36 + n * w * 4); f.write ("WAVEfmt ", 8); u32 (16); u16 (3); u16 ((int) w); u32 ((uint32_t) rate); u32 ((uint32_t) rate * w * 4); u16 ((int) w * 4); u16 (32); f.write ("data", 4); u32 (n * w * 4);
    for (uint32_t i = 0; i < n; ++i) for (const auto& x : c) f.write ((const char*) &x[i], 4);
}
struct At { int at; NoteEvent e; };
NoteEvent on (int note, float hard = 1.0f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; return e; }
NoteEvent other (NoteEvent::Kind k, float v = 0.0f, int note = 60) { NoteEvent e; e.kind = k; e.value = v; e.note = (unsigned char) note; return e; }
struct Rig
{
    Registry r; const EffectDef* d = nullptr; std::unique_ptr<Effect> fx; long long taken = 0; std::vector<float> l, rr;
    Rig() { synth::addCloudKeys (r); d = r.find ("synth.cloud-keys"); fx = d->create(); fx->prepare (kRate, 256); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); set ("keylevel", 0); set ("panspray", 0); set ("spray", 0); set ("scan", 0); set ("attack", 1); set ("lowpass", 20000); fx->reset(); }
    void set (const std::string& id, float v) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, v); return; } std::printf ("no %s\n", id.c_str()); ++bad; }
    std::string load (const std::string& p) { std::string e; return fx->loadResource (p, e) ? "" : e; }
    void play (const std::vector<At>& what, int total, const std::vector<float>* in = nullptr) { l.assign ((size_t) total, 0.0f); if (in != nullptr) std::copy (in->begin(), in->begin() + total, l.begin()); rr = l; size_t next = 0; std::vector<NoteEvent> now; now.reserve (64); for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = what[next].at - at; ++next; } Block b; b.left = l.data() + at; b.right = rr.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); { bench::AllocationWatch w; fx->process (b); taken += w.count(); } fx->collectGarbage(); } if (in != nullptr) for (int i = 0; i < total; ++i) { l[(size_t) i] -= (*in)[(size_t) i]; rr[(size_t) i] -= (*in)[(size_t) i]; } }
};
using Bins = std::vector<double>;
constexpr int kSize = 65536;
Bins spectrum (const std::vector<float>& x, int from)
{
    std::vector<std::complex<double>> a ((size_t) kSize); double sum = 0.0;
    for (int i = 0; i < kSize; ++i) { const double t = kTau * i / kSize, w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t); sum += w; int j = 0; for (int b = 0; b < 16; ++b) j |= ((i >> b) & 1) << (15 - b); a[(size_t) j] = w * x[(size_t) (from + i)]; }
    for (int n = 2; n <= kSize; n *= 2) for (int k = 0; k < n / 2; ++k) { const auto w = std::polar (1.0, -kTau * k / n); for (int i = k; i < kSize; i += n) { const auto u = a[(size_t) i], v = w * a[(size_t) (i + n / 2)]; a[(size_t) i] = u + v; a[(size_t) (i + n / 2)] = u - v; } }
    Bins m; for (int i = 0; i <= kSize / 2; ++i) m.push_back (2.0 * std::abs (a[(size_t) i]) / sum); return m;
}
double line (const Bins& m, double hz) { const int k = (int) std::lround (hz * kSize / kRate); double p = 0.0; for (int i = std::max (0, k - 3); i <= std::min (kSize / 2, k + 3); ++i) p = std::max (p, m[(size_t) i]); return p; }
// The largest line that is none of the expected ones.
double strange (const Bins& m, const std::vector<double>& known, double upTo = 20000.0) { double p = 0.0; for (int i = 20; i < upTo * kSize / kRate; ++i) { bool k = false; for (const double f : known) k = k || std::abs (i - f * kSize / kRate) < 8.0; if (! k) p = std::max (p, m[(size_t) i]); } return p; }
std::vector<float> tone (double hz, double seconds, int rate, int partials = 1, double first = 1.0) { std::vector<float> x ((size_t) (seconds * rate)); for (int k = 1; k <= partials; ++k) if (k * hz < 0.45 * rate) for (size_t i = 0; i < x.size(); ++i) x[i] += (float) ((k == 1 ? first : 1.0) * 0.5 / k * std::sin (kTau * k * hz * (double) i / rate + k * k)); return x; }
double rms (const std::vector<float>& x, int a, int b) { double s = 0.0; for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }
// Hertz of the strongest line, between the bins.
double strongest (const Bins& m, double low = 30.0, double high = 20000.0) { int k = (int) (low * kSize / kRate); for (int i = k; i < high * kSize / kRate; ++i) if (m[(size_t) i] > m[(size_t) k]) k = i; const double p = std::log (m[(size_t) k - 1] + 1e-20), q = std::log (m[(size_t) k] + 1e-20), r = std::log (m[(size_t) k + 1] + 1e-20); return (k + 0.5 * (p - r) / (p - 2 * q + r)) * kRate / kSize; }
} // namespace

int main()
{
    const auto dir = std::filesystem::temp_directory_path() / "mr-cloud-keys-test"; std::filesystem::create_directories (dir); const auto at = [&] (const char* n) { return (dir / n).string(); }; const double c4 = synth::hertz (60);
    wav (at ("sine.wav"), { tone (c4, 6.0, 48000) }, 48000); wav (at ("rich.wav"), { tone (c4, 6.0, 48000, 80) }, 48000); std::mt19937 q (4); std::vector<float> hiss (6 * 48000); for (auto& v : hiss) v = (float) ((q() % 2001) / 1000.0 - 1.0) * 0.3f; wav (at ("noise.wav"), { hiss }, 48000);
    {   // --- grains: clock, pitch, number ---
        double worst = -200.0, loud = 0.0; for (const int key : { 45, 60, 84 }) { Rig g; g.load (at ("noise.wav")); g.set ("clock", 2); g.set ("size", 20); g.play ({ { 0, on (key) } }, 90000); const double f = synth::hertz (key); std::vector<double> known; for (int k = 1; k * f < 24000.0; ++k) known.push_back (k * f); const auto m = spectrum (g.l, 9000); double top = 0.0; for (const double k : known) top = std::max (top, line (m, k)); worst = std::max (worst, db (strange (m, known) / top)); loud = db (rms (g.l, 9000, 80000)); }
        check ("clock at the key's pitch, made of noise: the largest line that is no harmonic, dB", worst < -60.0, worst); check ("  and its level at C6, dBFS rms", loud > -40.0 && loud < -5.0, loud);
        worst = 0.0; for (const int key : { 48, 60, 67, 79 }) for (const int engine : { 0, 1 }) { Rig g; g.load (at ("sine.wav")); g.set ("engine", (float) engine); g.set ("size", 5000); g.set ("density", 0.2f); g.set ("position", 0); g.set ("pitch", 2); g.play ({ { 0, on (key) } }, 90000); worst = std::max (worst, std::abs (1200.0 * std::log2 (strongest (spectrum (g.l, 9000)) / synth::hertz (key + 2)))); }
        check ("both engines on four keys and two semitones up, cents off", worst < 0.5, worst);
        { Rig g; g.load (at ("rich.wav")); g.set ("size", 5000); g.set ("density", 0.2f); g.set ("position", 0); g.play ({ { 0, on (84) } }, 70000); std::vector<double> known; for (int k = 1; k * c4 * 4 < 24000.0; ++k) known.push_back (k * c4 * 4); const auto m = spectrum (g.l, 1000); const double s = db (strange (m, known, 18000.0) / line (m, c4 * 4)); check ("one long grain of a full spectrum two octaves up: the largest foreign line, dB", s < -60.0, s); }
        { Rig g; g.load (at ("sine.wav")); g.set ("size", 20); g.set ("density", 10); g.set ("position", 30); g.play ({ { 0, on (60) } }, 96000); int bursts = 0; bool quiet = true; int since = 0; for (const float v : g.l) { if (std::abs (v) > 0.02f) { if (quiet) ++bursts; quiet = false; since = 0; } else if (++since > 1000) quiet = true; } check ("ten grains a second: bursts in two seconds", bursts == 20, bursts); }
        { Rig g; g.load (at ("rich.wav")); g.set ("size", 5000); g.set ("density", 1000); double most = 0.0, top = 0.0; std::vector<At> w; for (int k = 0; k < 6; ++k) w.push_back ({ k * 9000, on (48 + 5 * k) }); for (int k = 0; k < 170; ++k) { g.play (k == 0 ? std::vector<At> { w[0] } : k % 4 == 0 && k / 4 < 6 ? std::vector<At> { { 0, w[(size_t) k / 4].e } } : std::vector<At> {}, 2048); most = std::max (most, (double) g.fx->readout (0)); for (const float v : g.l) top = std::max (top, (double) std::abs (v)); } double quietest = 1.0; for (int k = 0; k < 6; ++k) { g.play ({}, 9000); quietest = std::min (quietest, rms (g.l, 0, 9000)); } check ("six keys, the largest and densest grains: never more than 48", most <= 48.0 && most > 40.0, most); check ("  peak below 4", top < 4.0, top); check ("  and no hole, dBFS rms of the quietest stretch", db (quietest) > -30.0, db (quietest)); }
    }
    {   // --- place and direction: a file that rises an octave a second from 200 Hz ---
        std::vector<float> x (4 * 48000); double p = 0.0; for (size_t i = 0; i < x.size(); ++i) { p += 200.0 * std::exp2 (i / 48000.0) / 48000.0; x[i] = (float) (0.5 * std::sin (kTau * p)); } wav (at ("rise.wav"), { x }, 48000);
        const auto hz = [] (const std::vector<float>& y, int a, int b) { int n = 0; for (int i = a + 1; i < b; ++i) n += y[(size_t) i - 1] < 0.0f && y[(size_t) i] >= 0.0f ? 1 : 0; return n * kRate / (b - a); };
        Rig g; g.load (at ("rise.wav")); g.set ("root", 1 + 60 - 24); g.set ("size", 60); g.set ("density", 60); g.set ("position", 25); g.set ("scan", 100); g.play ({ { 0, on (60) } }, 96000); const double a = std::log2 (hz (g.l, 0, 9600) / 200.0), b = std::log2 (hz (g.l, 48000, 57600) / 200.0); check ("Position 25 % of four seconds is one second in, octaves", std::abs (a - 1.1) < 0.12, a); check ("Scan 100 % goes on as recorded, octaves after a second", std::abs (b - a - 1.0) < 0.12, b - a);
        Rig h; h.load (at ("rise.wav")); h.set ("root", 1 + 60 - 24); h.set ("size", 1000); h.set ("density", 0.2f); h.set ("direction", 100); h.set ("position", 50); h.play ({ { 0, on (60) } }, 48000); const double c = std::log2 (hz (h.l, 5000, 15000) / hz (h.l, 33000, 43000)); check ("a grain backwards falls, octaves in 0.58 s", std::abs (c - 0.583) < 0.1, c);
    }
    {   // --- the standing spectrum ---
        std::vector<float> chord = tone (261.63, 3.0, 48000); { const auto e = tone (329.63, 3.0, 48000), g = tone (392.0, 3.0, 48000), h = tone (1318.5, 3.0, 48000); for (size_t i = 0; i < chord.size(); ++i) chord[i] = 0.3f * (chord[i] + e[i] + g[i] + h[i]); } wav (at ("chord.wav"), { chord }, 48000);
        Rig g; g.load (at ("chord.wav")); g.set ("root", 1 + 60 - 24); g.set ("engine", 1); g.set ("position", 50); g.play ({ { 0, on (60) } }, 10 * 48000); const auto m = spectrum (g.l, 48000), n = spectrum (g.l, 400000); double drift = 0.0, off = 0.0; for (const double f : { 261.63, 329.63, 392.0, 1318.5 }) { drift = std::max (drift, std::abs (db (line (n, f) / line (m, f)))); off = std::max (off, std::abs (strongest (n, f - 20.0, f + 20.0) - f)); } const double s = db (strange (n, { 261.63, 329.63, 392.0, 1318.5 }) / line (n, 261.63));
        check ("a chord held still for ten seconds: change of its lines, dB", drift < 0.5, drift); check ("  hertz off", off < 0.1, off); check ("  the largest line that was not there, dB", s < -40.0, s);
        g.set ("shift", 100); g.play ({}, 90000); const double up = strongest (spectrum (g.l, 20000), 1380.0, 1460.0) - 1318.5; check ("Shift 100 Hz moves a line by, Hz", std::abs (up - 100.0) < 0.1, up);
        double e[2] {}; for (const int k : { 0, 1 }) { Rig t; t.load (at ("noise.wav")); t.set ("root", 1 + 60 - 24); t.set ("engine", 1); t.set ("scan", 100); t.set ("spectraltilt", k == 0 ? 0.0f : 6.0f); t.play ({ { 0, on (60) } }, 3 * 48000); double band[2] {}; for (int part = 0; part < 2; ++part) { const auto y = spectrum (t.l, 2000 + part * 65000); for (const int j : { 0, 1 }) for (int i = (int) ((j == 0 ? 900 : 3600) * kSize / kRate); i < (j == 0 ? 1100 : 4400) * kSize / kRate; ++i) band[j] += y[(size_t) i] * y[(size_t) i] / (j == 0 ? 1.0 : 4.0); } e[k] = 10.0 * std::log10 (band[1] / band[0]); } check ("Tilt 6 dB: two octaves differ by, dB", std::abs (e[1] - e[0] - 12.0) < 1.0, e[1] - e[0]);
        // Blur: a file of short bursts becomes even.
        std::vector<float> beat (4 * 48000); for (size_t i = 0; i < beat.size(); ++i) beat[i] = i % 12000 < 3000 ? (float) (0.5 * std::sin (kTau * 440.0 * i / 48000.0)) : 0.0f; wav (at ("beat.wav"), { beat }, 48000); double uneven[2] {}; for (const int k : { 0, 1 }) { Rig t; t.load (at ("beat.wav")); t.set ("root", 1 + 60 - 24); t.set ("engine", 1); t.set ("fft", 0); t.set ("scan", 100); t.set ("position", 0); t.set ("blur", k == 0 ? 0.0f : 60.0f); t.play ({ { 0, on (60) } }, 3 * 48000); double low = 1.0, high = 0.0; for (int i = 48000; i < 130000; i += 1200) { const double r = rms (t.l, i, i + 1200); low = std::min (low, r); high = std::max (high, r); } uneven[k] = db (high) - db (std::max (low, 1.0e-4)); } check ("Blur 60 %: loud against quiet in a file of bursts, dB less", uneven[0] - uneven[1] > 15.0, uneven[0] - uneven[1]);
        double most = 0.0; for (const int size : { 0, 1, 2, 3 }) { Rig t; t.load (at ("sine.wav")); t.set ("engine", 1); t.set ("position", 40); t.set ("fft", (float) size); t.play ({ { 0, on (60) } }, 48000); double least = 1.0, high = 0.0; for (int i = 1000; i < 40000; i += 1000) { const double r = rms (t.l, i, i + 1000); least = std::min (least, r); high = std::max (high, r); } most = std::max (most, db (high / least)); } check ("a sine is even from the first moment at every size, dB", most < 1.0, most);
    }
    {   // --- what comes in ---
        std::vector<float> in (40 * 48000); for (size_t i = 0; i < in.size(); ++i) in[i] = i < 6 * 48000 ? (float) (0.2 * std::sin (kTau * 500.0 * i / 48000.0)) : 0.0f; double worst = 0.0;
        for (const int engine : { 0, 1 }) for (const int key : { 60, 72 }) { Rig g; g.set ("source", 1); g.set ("engine", (float) engine); g.set ("position", 0); g.play ({ { 24000, on (key) } }, 3 * 48000, &in); worst = std::max (worst, std::abs (strongest (spectrum (g.l, 60000)) / (key == 60 ? 500.0 : 1000.0) - 1.0)); if (rms (g.l, 60000, 120000) < 0.01) worst = 9.0; } check ("a tone of 500 Hz that comes in, on C4 and C5, share off", worst < 0.01, worst);
        for (const int engine : { 0, 1 }) { Rig g; g.set ("source", 1); g.set ("engine", (float) engine); g.set ("position", 0); g.play ({ { 0, on (60) } }, 20 * 48000, &in); check (engine == 0 ? "grains: silent when nothing has come in for a while" : "spectral: silent when nothing has come in for a while", rms (g.l, 15 * 48000, 20 * 48000) < 1.0e-5, rms (g.l, 15 * 48000, 20 * 48000));
            Rig h; h.set ("source", 1); h.set ("engine", (float) engine); h.set ("position", 0); h.play ({ { 0, on (60) } }, 4 * 48000, &in); h.set ("freeze", 1); const std::vector<float> none (30 * 48000, 0.0f); h.play ({}, 30 * 48000, &none); const double r = db (rms (h.l, 29 * 48000, 30 * 48000)); check (engine == 0 ? "grains: Freeze holds it for half a minute, dBFS rms" : "spectral: Freeze holds it for half a minute, dBFS rms", r > -35.0, r); double step = 0.0; for (size_t i = 1; i < h.l.size(); ++i) step = std::max (step, (double) std::abs (h.l[i] - h.l[i - 1])); check ("  steepest step of a tone of 500 Hz at that level, times", step / (kTau * 500.0 / kRate * 1.414 * rms (h.l, 48000, 96000)) < 2.0, step / (kTau * 500.0 / kRate * 1.414 * rms (h.l, 48000, 96000))); h.play ({ { 0, other (NoteEvent::Kind::allOff) } }, 9600, &none); check ("  silent after allOff", rms (h.l, 2400, 9600) == 0.0, rms (h.l, 2400, 9600)); }
    }
    {   // --- refusals, exchange ---
        Rig g; wav (at ("long.wav"), { std::vector<float> (31 * 8000, 0.1f) }, 8000); wav (at ("three.wav"), std::vector<std::vector<float>> (3, std::vector<float> (4000, 0.2f)), 8000); wav (at ("silent.wav"), { std::vector<float> (8000, 0.0f) }, 8000); int refused = 0; for (const char* f : { "long.wav", "three.wav", "silent.wav", "missing.wav" }) { const auto e = g.load (at (f)); std::printf ("      %s\n", e.c_str()); refused += e.empty() ? 0 : 1; } check ("four files refused", refused == 4, refused);
        double worst = 0.0; for (const double note : { 33.0, 45.4, 60.0, 76.0 }) { wav (at ("key.wav"), { tone (synth::hertz (note), 1.0, 44100, 12) }, 44100); g.load (at ("key.wav")); g.play ({}, 512); worst = std::max (worst, 100.0 * std::abs (g.fx->readout (2) - note)); } check ("root of a file found, cents off", worst < 5.0, worst);
        double top = 0.0; const char* const files[] { "rich.wav", "noise.wav", "rise.wav" }; for (int k = 0; k < 24; ++k) { g.set ("engine", (float) (k / 3 % 2)); g.set ("fft", (float) (k % 4)); g.set ("source", k % 7 == 6 ? 1.0f : 0.0f); g.load (k % 4 == 3 ? "" : at (files[k % 3])); g.play ({ { 10, on (50 + k % 12) }, { 500, on (62 + k % 12) } }, 7000); for (const float v : g.l) top = std::max (top, (double) std::abs (v)); } g.play ({ { 0, other (NoteEvent::Kind::allOff) } }, 4000); check ("files, engines and sizes exchanged under six keys: peak below 3", top < 3.0, top); check ("  silent after allOff", rms (g.l, 1000, 4000) == 0.0, rms (g.l, 1000, 4000)); check ("  nothing asked for while playing", g.taken == 0, (double) g.taken);
    }
    std::error_code ec; std::filesystem::remove_all (dir, ec); std::printf ("%d failed\n", bad); return bad > 0 ? 1 : 0;
}
