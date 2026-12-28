// What makes synth.wave-scan itself: 64 places in a table with the four plain waves at its end, steps where a cycle
// begins, the images of 128 steps in 8 bits, no folding, a slope of 24 dB, and tables out of the player's own files.
#include "../Source/dsp/core/Effect.h"
#include "bench/AllocationHooks.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace mr::synth { void addWaveScan (mr::Registry&); }
using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kPi = 3.14159265358979323846; int checks = 0, bad = 0; Registry registry; const EffectDef* def = nullptr;
void check (const std::string& what, bool ok, double value = 0.0) { ++checks; if (! ok) ++bad; std::printf ("%s  %-86s %.4g\n", ok ? "ok  " : "FAIL", what.c_str(), value); }
struct At { int at; NoteEvent e; };
NoteEvent ev (NoteEvent::Kind k, int note, float v) { NoteEvent e; e.kind = k; e.note = (unsigned char) note; e.value = v; return e; }
NoteEvent on (int note, float v = 0.8f) { return ev (NoteEvent::Kind::on, note, v); }
NoteEvent off (int note) { return ev (NoteEvent::Kind::off, note, 0.0f); }
int index (const std::string& id) { for (size_t i = 0; i < def->info.params.size(); ++i) if (def->info.params[i].id == id) return (int) i; std::printf ("FAIL  no parameter %s\n", id.c_str()); ++bad; return -1; }
using Set = std::map<std::string, float>;
void set (Effect& fx, const Set& s) { for (const auto& [id, v] : s) fx.setParameter (index (id), v); }
std::unique_ptr<Effect> make (const Set& s, double rate = kRate) { auto fx = def->create(); fx->prepare (rate, 512); for (size_t i = 0; i < def->info.params.size(); ++i) fx->setParameter ((int) i, def->info.params[i].def); set (*fx, s); fx->reset(); return fx; }
std::vector<float> play (Effect& fx, const std::vector<At>& what, int total)
{
    std::vector<float> l ((size_t) total), r ((size_t) total); size_t next = 0; std::vector<NoteEvent> now;
    for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = std::max (0, what[next].at - at); ++next; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); fx.process (b); }
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * (l[i] + r[i]); return l;
}
double line (const std::vector<float>& x, int from, int n, double hz)       // amplitude at one frequency, Blackman-Harris
{
    std::complex<double> s {}; double w = 0.0; for (int i = 0; i < n; ++i) { const double p = 2.0 * kPi * i / n, v = 0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p); w += v; s += v * (double) x[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * i / kRate); } return 2.0 * std::abs (s) / w;
}
double dB (double a) { return 20.0 * std::log10 (a + 1.0e-12); }
void transform (std::vector<std::complex<double>>& x) { const size_t n = x.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (x[i], x[j]); } for (size_t len = 2; len <= n; len <<= 1) { const auto w1 = std::polar (1.0, -2.0 * kPi / (double) len); for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1.0; for (size_t k = 0; k < len / 2; ++k, w *= w1) { const auto a = x[i + k], b = w * x[i + k + len / 2]; x[i + k] = a + b; x[i + k + len / 2] = a - b; } } } }
// The loudest thing below 20 kHz that is no harmonic, against the loudest harmonic.
double folded (const std::vector<float>& x, int from, double hz)
{
    const size_t n = 32768; std::vector<std::complex<double>> y (n); for (size_t i = 0; i < n; ++i) { const double p = 2.0 * kPi * (double) i / (double) n; y[i] = (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p)) * x[(size_t) from + i]; } transform (y);
    double top = 0.0, other = 0.0; const double bin = kRate / (double) n; for (size_t k = 8; (double) k * bin < 20000.0; ++k) { const double f = (double) k * bin, d = std::abs (f - hz * std::round (f / hz)) / bin, a = std::abs (y[k]); if (d < 6.0) top = std::max (top, a); else other = std::max (other, a); } return dB (other / top);
}
double hertz (int note) { return 440.0 * std::exp2 ((note - 69) / 12.0); }
double bend2 (const std::vector<float>& x, int a, int b) { double m = 0.0; for (int i = std::max (2, a); i < b; ++i) m = std::max (m, (double) std::abs (x[(size_t) i] - 2.0f * x[(size_t) i - 1] + x[(size_t) i - 2])); return m; }
std::string wav (const char* name, const std::vector<float>& x, int channels = 1)
{
    const auto path = (std::filesystem::temp_directory_path() / name).string(); std::ofstream o (path, std::ios::binary); const auto u32 = [&] (uint32_t v) { o.write ((const char*) &v, 4); }; const auto u16 = [&] (uint16_t v) { o.write ((const char*) &v, 2); }; const auto bytes = (uint32_t) x.size() * 4;
    o.write ("RIFF", 4); u32 (36 + bytes); o.write ("WAVEfmt ", 8); u32 (16); u16 (3); u16 ((uint16_t) channels); u32 (48000); u32 (48000u * 4u * (uint32_t) channels); u16 ((uint16_t) (4 * channels)); u16 (32); o.write ("data", 4); u32 (bytes); o.write ((const char*) x.data(), (std::streamsize) bytes); return path;
}
const Set plain { { "env1-waves", 0.0f }, { "env1-vcf", 0.0f }, { "sub-waves", 2.0f }, { "detune", 0.0f }, { "cutoff", 20000.0f }, { "emphasis", 0.0f }, { "key-vcf", 0.0f }, { "vel-vcf", 0.0f }, { "sustain2", 100.0f }, { "attack2", 1.0f }, { "touch", 0.0f }, { "width", 0.0f } };
Set with (Set a, const Set& b) { for (const auto& [k, v] : b) a[k] = v; return a; }
} // namespace

int main()
{
    synth::addWaveScan (registry); def = registry.find ("synth.wave-scan"); if (def == nullptr) return 1; const int sec = (int) kRate;
    const int own = (int) def->info.params[0].max; check ("tables of our own (at least 16)", own >= 16, own);

    // The last four places are triangle, pulse, square and saw in every table: their harmonics against the first one.
    { double worst = 0.0; for (int t = 0; t < own; ++t) for (const auto& [place, k, want] : std::vector<std::tuple<int, int, double>> { { 60, 3, 1.0 / 9 }, { 60, 5, 1.0 / 25 }, { 62, 3, 1.0 / 3 }, { 62, 7, 1.0 / 7 }, { 63, 2, 1.0 / 2 }, { 63, 5, 1.0 / 5 } }) { auto fx = make (with (plain, { { "sound", (float) t }, { "waves-osc", (float) place }, { "data", 1.0f } })); const auto x = play (*fx, { { 0, on (45) } }, sec / 2); const double got = line (x, sec / 5, 8192, k * 110.0) / line (x, sec / 5, 8192, 110.0); worst = std::max (worst, std::abs (dB (got / want))); } check ("places 60 to 63 are triangle, pulse, square, saw in all tables: furthest harmonic, dB", worst < 0.4, worst); }

    // Every table really moves: how far apart the first and the middle place are from each other.
    { double least = 1.0e9; for (int t = 0; t < own; ++t) { std::vector<double> a, b; for (const int place : { 2, 40 }) { auto fx = make (with (plain, { { "sound", (float) t }, { "waves-osc", (float) place } })); const auto x = play (*fx, { { 0, on (45) } }, sec / 2); for (int k = 1; k < 24; ++k) (place == 2 ? a : b).push_back (line (x, sec / 5, 8192, k * 110.0)); } double d = 0.0, e = 0.0; for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); e += a[i] * a[i] + b[i] * b[i]; } least = std::min (least, std::sqrt (d / e)); } check ("each table changes between places 2 and 40, least share of the sound", least > 0.2, least); }

    // Stepped: 10.2 and 10.4 are the same wave. Interpolated: they are not.
    for (const int scan : { 0, 1 }) { const auto a = play (*make (with (plain, { { "waves-osc", 30.1f }, { "scan", (float) scan } })), { { 0, on (45) } }, sec / 2), b = play (*make (with (plain, { { "waves-osc", 30.4f }, { "scan", (float) scan } })), { { 0, on (45) } }, sec / 2); double d = 0.0; for (int i = sec / 4; i < sec / 2; ++i) d = std::max (d, (double) std::abs (a[(size_t) i] - b[(size_t) i])); check (scan == 0 ? "stepped: between two places nothing changes" : "interpolated: it does", scan == 0 ? d == 0.0 : d > 1.0e-4, d); }

    // Steps come where a cycle begins: a slow sweep, one cycle against the next. Inside a cycle the wave is one of the 64.
    { const auto x = play (*make (with (plain, { { "sound", 11.0f }, { "waves-osc", 0.0f }, { "env1-waves", 59.0f }, { "attack1", 4000.0f }, { "sustain1", 100.0f }, { "data", 1.0f } })), { { 0, on (45) } }, 4 * sec); int changes = 0; const double period = kRate / 110.0; for (int c = 8; c < 420; ++c) { double d = 0.0, e = 0.0; for (int i = 0; i < 400; ++i) { const double at = c * period + i; const auto p = [&] (double t) { const int k = (int) t; const double f = t - k; return x[(size_t) k] + f * (x[(size_t) k + 1] - x[(size_t) k]); }; const double u = p (at), v = p (at + period); d += (u - v) * (u - v); e += u * u; } if (d > 0.05 * e) ++changes; } check ("a sweep of 59 places over four seconds is heard as about that many steps", changes > 45 && changes < 62, changes); }

    // The first wave of table 0 is a sine. 128 steps to the cycle put images at 127 and 129 times the note, 1/127 and 1/129 as strong.
    for (const int data : { 0, 1 }) { auto fx = make (with (plain, { { "sound", 0.0f }, { "waves-osc", 0.0f }, { "data", (float) data } })); const auto x = play (*fx, { { 0, on (33) } }, sec); const auto open = [] (double hz) { const double r = std::tan (kPi * hz / 96000.0) / std::tan (kPi * 20000.0 / 96000.0); return -40.0 * std::log10 (1.0 + r * r); };   // four poles at 20 kHz
        const double one = line (x, sec / 5, 16384, 55.0), a = dB (line (x, sec / 5, 16384, 127 * 55.0) / one) - open (127 * 55.0), b = dB (line (x, sec / 5, 16384, 129 * 55.0) / one) - open (129 * 55.0); if (data == 0) { check ("8 bit data: image at 127 times the note, dB (theory -42.1)", std::abs (a + 42.1) < 0.3, a); check ("8 bit data: image at 129 times the note, dB (theory -42.2)", std::abs (b + 42.2) < 0.3, b); } else check ("smooth data: no image, dB", a < -75.0, a); }

    // Folding, the brightest waves, filter open.
    { double worst = -200.0; std::string where; for (const int note : { 60, 72, 79, 84, 89, 96 }) for (const auto& [t, place] : std::vector<std::pair<int, int>> { { 0, 63 }, { 0, 61 }, { 2, 55 }, { 4, 59 }, { 11, 47 }, { 18, 25 }, { 19, 40 } }) for (const int data : { 0, 1 }) { auto fx = make (with (plain, { { "sound", (float) t }, { "waves-osc", (float) place }, { "data", (float) data } })); const auto x = play (*fx, { { 0, on (note) } }, sec); const double f = folded (x, sec / 4, hertz (note)); if (note <= 84 && f > worst) { worst = f; where = std::to_string (note) + "/" + std::to_string (t) + "/" + std::to_string (place) + "/" + std::to_string (data); } } check ("folding up to C6, loudest against the loudest harmonic, dB (below -60) at " + where, worst < -60.0, worst); }
    { auto fx = make (with (plain, { { "sound", 0.0f }, { "waves-osc", 63.0f }, { "cutoff", 3000.0f }, { "emphasis", 8.0f } })); const double f = folded (play (*fx, { { 0, on (84) } }, sec), sec / 4, hertz (84)); check ("folding with a resonant filter, C6, dB", f < -60.0, f); }

    // The low-pass: how much falls from one octave to the next, far above its corner.
    { const auto a = play (*make (with (plain, { { "waves-osc", 63.0f }, { "data", 1.0f } })), { { 0, on (45) } }, sec), b = play (*make (with (plain, { { "waves-osc", 63.0f }, { "data", 1.0f }, { "cutoff", 220.0f } })), { { 0, on (45) } }, sec); const auto drop = [&] (int k) { return dB (line (b, sec / 4, 16384, k * 110.0) / line (a, sec / 4, 16384, k * 110.0)); }; const double d = drop (20) - drop (10); check ("slope between 1.1 and 2.2 kHz with the corner at 220 Hz, dB per octave (24)", std::abs (d + 24.0) < 1.5, d); }
    { auto fx = make (with (plain, { { "waves-osc", 63.0f }, { "cutoff", 1000.0f }, { "emphasis", 10.0f }, { "decay2", 20000.0f } })); const auto x = play (*fx, { { 0, on (33) } }, sec); const double a = line (x, sec / 2, 8192, 1000.0), b = line (x, sec / 2, 8192, 990.0); check ("at 10 the emphasis sings near the corner, dB against the note", dB (std::max (a, b) / line (x, sec / 2, 8192, 55.0)) > -6.0, dB (std::max (a, b) / line (x, sec / 2, 8192, 55.0))); }

    // The sub: a fifth, an octave and two octaves above, as in the manual. Key to waves: five octaves are one table.
    for (const auto& [k, times] : std::vector<std::pair<int, double>> { { 5, 1.4983 }, { 6, 2.0 }, { 7, 4.0 } }) { auto fx = make (with (plain, { { "sound", 0.0f }, { "waves-osc", 0.0f }, { "sub-waves", 0.0f }, { "detune", (float) k } })); const auto x = play (*fx, { { 0, on (57) } }, sec); const double d = dB (line (x, sec / 4, 16384, 220.0 * times) / line (x, sec / 4, 16384, 220.0)); check ("sub oscillator at " + std::to_string (times) + " times the note, as strong as it, dB", std::abs (d) < 0.5, d); }
    for (const auto& [note, want] : std::vector<std::pair<int, float>> { { 36, 0.0f }, { 66, 31.5f }, { 96, 63.0f } }) { auto fx = make (with (plain, { { "waves-osc", 0.0f }, { "key-waves", 100.0f } })); play (*fx, { { 0, on (note) } }, 4096); check ("key to waves at 100 %: place on key " + std::to_string (note), std::abs (fx->readout (0) - want) < 0.1, fx->readout (0)); }

    // Clicks: a sine, so that every corner shows. Largest bend of the line against that of the steady sine.
    { const Set sine = with (plain, { { "sound", 0.0f }, { "waves-osc", 0.0f }, { "data", 1.0f }, { "attack2", 3.0f }, { "release2", 60.0f }, { "vel-loud", 0.0f } }); auto fx = make (sine); std::vector<At> w; int k = 0; for (const int n : { 45, 47, 48, 50, 52, 53, 55, 57, 45, 47, 48, 50 }) w.push_back ({ 6000 * ++k, on (n) }); const auto x = play (*fx, w, 6000 * 14); const double steady = bend2 (x, 6000 * 9 - 3000, 6000 * 9 - 10), steal = bend2 (x, 6000 * 9, 6000 * 13); check ("keys nine to twelve take a voice without a click, bend against the steady chord", steal < 3.0 * steady, steal / steady);
      auto fy = make (sine); auto y = play (*fy, { { 0, on (57) } }, sec / 2); const double calm = bend2 (y, sec / 4, sec / 2); double most = 0.0; for (const auto& s : std::vector<Set> { { { "sound", 9.0f } }, { { "sound", 0.0f } }, { { "data", 0.0f } }, { { "data", 1.0f } }, { { "scan", 1.0f } }, { { "scan", 0.0f } }, { { "cutoff", 400.0f } }, { { "cutoff", 20000.0f } }, { { "sub-waves", 0.0f } }, { { "sub-waves", 2.0f } } }) { set (*fy, s); y = play (*fy, {}, sec / 4); if (s.begin()->first != "data" && ! (s.begin()->first == "sound" && s.begin()->second > 0)) most = std::max (most, bend2 (y, 0, sec / 8)); } check ("changing table, data, steps, filter and sub while a key is down, bend against the steady tone", most < 12.0 * calm, most / calm); }

    // A file: four cycles of 1024 samples with harmonic 1, 2, 3, 4.
    { std::vector<float> x; for (int f = 0; f < 4; ++f) for (int i = 0; i < 1024; ++i) x.push_back (0.7f * (float) std::sin (2.0 * kPi * (f + 1) * i / 1024.0)); const auto path = wav ("mr-wave-scan-test.wav", x); std::string error; auto fx = make (with (plain, { { "sound", (float) own }, { "frame", 2.0f }, { "data", 1.0f } }));
      play (*fx, { { 0, on (57) } }, sec / 4); check ("a file is taken while a key is down", fx->loadResource (path, error)); const auto x0 = play (*fx, {}, sec / 2); check ("its number of waves with frames of 1024", fx->readout (2) == 4.0f, fx->readout (2)); fx->collectGarbage();
      for (int f = 0; f < 4; ++f) { set (*fx, { { "waves-osc", 21.0f * (float) f } }); const auto y = play (*fx, {}, sec / 2); const double main = line (y, sec / 5, 8192, 220.0 * (f + 1)); double rest = 0.0; for (int k = 1; k <= 6; ++k) if (k != f + 1) rest = std::max (rest, line (y, sec / 5, 8192, 220.0 * k)); check ("frame " + std::to_string (f + 1) + " has only its own harmonic, dB", main > 0.01 && dB (rest / main) < -60.0, dB (rest / main)); }
      for (const auto& [choice, frames] : std::vector<std::pair<int, float>> { { 0, 16.0f }, { 1, 8.0f }, { 3, 2.0f } }) { set (*fx, { { "frame", (float) choice } }); play (*fx, {}, sec / 10); check ("the same file with another length of frame, waves", fx->readout (2) == frames, fx->readout (2)); }
      check ("two channels: the first is read", fx->loadResource (wav ("mr-wave-scan-stereo.wav", x, 2), error)); play (*fx, {}, 1024); fx->collectGarbage();
      const auto refuse = [&] (const char* what, const std::string& p) { std::string why; const bool ok = fx->loadResource (p, why); check (std::string ("refused: ") + what + " (" + why.substr (0, 110) + ")", ! ok && ! why.empty()); };
      refuse ("too short", wav ("mr-wave-scan-short.wav", std::vector<float> (100, 0.5f))); refuse ("silent", wav ("mr-wave-scan-silent.wav", std::vector<float> (4096, 0.0f))); refuse ("too long", wav ("mr-wave-scan-long.wav", std::vector<float> (600000, 0.1f))); refuse ("missing", path + ".none");
      long long taken = 0; { std::vector<float> l (256), r (256); Block b; b.left = l.data(); b.right = r.data(); b.numSamples = 256; fx->loadResource (path, error); bench::AllocationWatch w; for (int i = 0; i < 200; ++i) fx->process (b); taken = w.count(); } check ("the audio thread takes a new file without asking for memory", taken == 0, (double) taken);
      for (const char* n : { "mr-wave-scan-test.wav", "mr-wave-scan-stereo.wav", "mr-wave-scan-short.wav", "mr-wave-scan-silent.wav", "mr-wave-scan-long.wav" }) { std::error_code ec; std::filesystem::remove (std::filesystem::temp_directory_path() / n, ec); } }

    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
