// A guitar or a bass as keys: how late a note comes, how often it is wrong, and what happens to bends, hammer-ons and
// noise. The strings are computed (partials that decay, a stretched series, a click of the pick, hum and hiss): nobody
// has played. StringEarTest --table prints every string by itself.
#include "PitchTestTools.h"
#include "../Source/plugin/StringEar.cpp"

#include <algorithm>
#include <cstring>

using namespace pitchtest;
using keys::StringEar;
namespace
{
constexpr double kRate = 48000.0;
struct Heard { double at; StringEar::Note n; };

// Partials as a pickup sees them: weaker where the pickup or the pick sits on a knot, a little sharp as on a stiff string,
// the high ones gone first. attack: how loud the click is.
void pluck (Signal& s, double hz, double amp, double at, double seconds, uint32_t seed, double pick, double pickup, double stiff, double lasts, double attack = 0.25)
{
    uint32_t r = seed * 2654435761u + 7u; const auto dice = [&r] { r = r * 1664525u + 1013904223u; return (double) (r >> 8) / 16777216.0; };
    const int from = (int) (at * kRate), end = std::min ((int) s.size(), from + (int) (seconds * kRate));
    for (int k = 1; k <= 40; ++k)
    {
        const double f = k * hz * std::sqrt (1.0 + stiff * k * k); if (f > 10000.0) break; const double a = amp * std::abs (std::sin (kPi * k * pick) * std::sin (kPi * k * pickup)) / k * 1.9, fall = 1.0 / (lasts / (1.0 + 0.10 * k * k * std::sqrt (hz / 110.0)) * kRate), swing = dice() < 0.5 ? -1.0 : 1.0;
        double g = a * swing, p = 0.0; const double step = 2.0 * kPi * f / kRate; for (int i = from; i < end; ++i) { const double t = i - from; s[(size_t) i] += (float) (g * std::sin (p) * std::min (1.0, t / 40.0)); p += step; g *= 1.0 - fall; }
    }
    for (int i = from; i < std::min (end, from + 240); ++i) s[(size_t) i] += (float) (amp * attack * (2.0 * dice() - 1.0) * std::exp (-(i - from) / 60.0));
    for (int i = std::max (from, end - 240); i < end; ++i) s[(size_t) i] *= (float) (end - i) / 240.0f;      // the finger is lifted
}
void noise (Signal& s, double hum, double hiss) { uint32_t r = 99; for (size_t i = 0; i < s.size(); ++i) { r = r * 1664525u + 1013904223u; s[i] += (float) (hum * (std::sin (2.0 * kPi * 60.0 * i / kRate) + 0.4 * std::sin (2.0 * kPi * 180.0 * i / kRate)) + hiss * ((double) (r >> 8) / 8388608.0 - 1.0)); } }

std::vector<Heard> listen (const Signal& s, StringEar::Range range, float sure = 0.90f, bool bends = true, int block = 256)
{
    StringEar e; e.set (range, sure, bends); e.prepare (kRate); std::vector<Heard> all; StringEar::Note out[64]; for (size_t at = 0; at < s.size(); at += (size_t) block) { const int n = (int) std::min (s.size() - at, (size_t) block), c = e.listen (s.data() + at, n, out, 64); for (int i = 0; i < c; ++i) all.push_back ({ ((double) at + out[i].offset) / kRate, out[i] }); } return all;
}
using What = StringEar::Note::What;

struct Tally { int played = 0, right = 0, octave = 0, other = 0, none = 0, extra = 0; std::vector<double> late; double end = 0.0;
    double middle() { if (late.empty()) return 0.0; std::sort (late.begin(), late.end()); return late[late.size() / 2]; } double most() { if (late.empty()) return 0.0; std::sort (late.begin(), late.end()); return late[(size_t) (0.95 * (double) (late.size() - 1) + 0.5)]; } };

// Each note by itself, struck in different places, hard and soft, over hum and hiss.
Tally string (int midi, StringEar::Range range, float sure, double lasts)
{
    Tally t; for (uint32_t k = 0; k < 24; ++k)
    {
        Signal s = silence ((int) (1.6 * kRate)); const double pick = 0.06 + 0.012 * (k % 12), pickup = k % 2 ? 0.07 : 0.21, amp = fromDb (-10.0 - 5.0 * (k % 4)); pluck (s, noteHz (midi), amp, 0.2 + 0.0007 * k, 1.0, k + 1, pick, pickup, range == StringEar::bass ? 1.2e-4 : 6.0e-5, lasts); noise (s, 3.0e-4, 1.5e-4);
        const auto h = listen (s, range, sure); ++t.played; const Heard* first = nullptr; int ons = 0; for (const auto& x : h) if (x.n.what == What::on) { ++ons; if (first == nullptr) first = &x; }
        if (first == nullptr) { ++t.none; continue; } t.extra += ons - 1; const int away = first->n.note - midi; if (away == 0) { ++t.right; t.late.push_back (1000.0 * (first->at - 0.2 - 0.0007 * k)); } else if (away % 12 == 0) ++t.octave; else ++t.other;
        for (const auto& x : h) if (x.n.what == What::off) t.end = std::max (t.end, x.at - 1.2 - 0.0007 * k);
    }
    return t;
}
}

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "--table") == 0; struct One { const char* name; int midi; StringEar::Range range; double lasts; double most; };
    const One all[] { { "bass low B", 23, StringEar::bass, 2.4, 80 }, { "bass E", 28, StringEar::bass, 2.2, 65 }, { "bass A", 33, StringEar::bass, 2.0, 55 }, { "bass D", 38, StringEar::bass, 1.8, 50 }, { "bass G", 43, StringEar::bass, 1.6, 45 }, { "bass G, 12th fret", 55, StringEar::bass, 1.0, 40 },
                      { "guitar E", 40, StringEar::guitar, 1.8, 40 }, { "guitar A", 45, StringEar::guitar, 1.6, 36 }, { "guitar D", 50, StringEar::guitar, 1.4, 33 }, { "guitar G", 55, StringEar::guitar, 1.2, 30 }, { "guitar B", 59, StringEar::guitar, 1.0, 28 }, { "guitar high E", 64, StringEar::guitar, 0.9, 26 }, { "guitar high E, 12th fret", 76, StringEar::guitar, 0.5, 24 } };
    std::printf ("string                     certainty  right  octave  other  none  extra  middle ms  95 %% ms  end ms\n");
    for (const float sure : { 0.90f, 0.75f }) for (const auto& o : all)
    {
        auto t = string (o.midi, o.range, sure, o.lasts); std::printf ("%-26s %.2f       %2d/%2d  %-6d  %-5d  %-4d  %-5d  %-9.1f  %-7.1f  %.1f\n", o.name, (double) sure, t.right, t.played, t.octave, t.other, t.none, t.extra, t.middle(), t.most(), 1000.0 * t.end);
        if (sure < 0.8f) continue; yes (text ("%s: every note is the right one", o.name), t.right == t.played); between (text ("%s: how late, 95 of 100, ms", o.name), t.most(), 1.0, o.most); between (text ("%s: notes nobody played", o.name), t.extra, 0, 0); between (text ("%s: over soon after the string is, ms", o.name), 1000.0 * t.end, -900.0, 110.0);
    }
    if (table) return 0;

    // A line in sixteenths, each note a new pick, some of them the same.
    for (const auto& [name, range, line, bpm] : { std::tuple ("bass, eighths at 120", StringEar::bass, std::vector<int> { 28, 28, 35, 33, 28, 31, 40, 28 }, 60.0), { "bass low B, eighths at 120", StringEar::bass, { 23, 23, 30, 23, 28, 23, 35, 23 }, 60.0 }, { "guitar, sixteenths at 120", StringEar::guitar, { 45, 52, 57, 60, 64, 60, 57, 57, 45, 45 }, 120.0 } })
    {
        const double each = 30.0 / bpm; Signal s = silence ((int) ((each * line.size() + 0.6) * kRate)); for (size_t i = 0; i < line.size(); ++i) pluck (s, noteHz (line[i]), 0.25, 0.1 + each * i, each * 0.97, (uint32_t) i + 3, 0.11, 0.15, 1.0e-4, 1.5); noise (s, 3.0e-4, 1.5e-4);
        std::vector<int> got; double late = 0.0; for (const auto& h : listen (s, range)) if (h.n.what == What::on) { if (got.size() < line.size()) late = std::max (late, 1000.0 * (h.at - 0.1 - each * got.size())); got.push_back (h.n.note); } std::string said; for (const int g : got) said += std::to_string (g) + " "; yes (text ("%s: the same notes, once each: %s", name, said.c_str()), got == line); between ("  the latest of them, ms", late, 1.0, 70.0);
    }
    {
        // A whole tone up and back on the B string, as a finger does it.
        Signal s = silence ((int) (1.5 * kRate)); double p[24] {}; for (int i = (int) (0.1 * kRate); i < (int) (1.4 * kRate); ++i) { const double t = i / kRate - 0.1, b = t < 0.3 ? 0.0 : t < 0.55 ? 1.0 - std::cos (kPi * (t - 0.3) / 0.25) : t < 0.8 ? 2.0 : t < 1.05 ? 1.0 + std::cos (kPi * (t - 0.8) / 0.25) : 0.0, hz = noteHz (59 + b); for (int k = 1; k <= 20; ++k) { p[k] += 2.0 * kPi * k * hz / kRate; s[(size_t) i] += (float) (0.2 / k * std::sin (p[k]) * std::exp (-t * (0.7 + 0.3 * k)) * std::min (1.0, t * 2000.0)); } } noise (s, 3.0e-4, 1.5e-4);
        const auto h = listen (s, StringEar::guitar); int ons = 0; double most = 0.0, last = 0.0, worst = 0.0; for (const auto& x : h) { if (x.n.what == What::on) ++ons; if (x.n.what == What::bend) { most = std::max (most, (double) x.n.value); last = x.n.value; const double t = x.at - 0.1, want = t < 0.3 ? 0.0 : t < 0.55 ? 1.0 - std::cos (kPi * (t - 0.3) / 0.25) : t < 0.8 ? 2.0 : t < 1.05 ? 1.0 + std::cos (kPi * (t - 0.8) / 0.25) : 0.0; worst = std::max (worst, std::abs (want - x.n.value)); } }
        between ("a bend is one note", ons, 1, 1); near ("  two semitones up", most, 2.0, 0.05); near ("  and back", last, 0.0, 0.02); between ("  how far it is behind the string at most, semitones", worst, 0.0, 0.35); int again = 0; for (const auto& x : listen (s, StringEar::guitar, 0.90f, false)) again += x.n.what == What::on; between ("without bends it goes there by keys: 59 60 61 60 59", again, 5, 5);
    }
    {
        // A hammer-on: the wave goes on, only higher; and its return.
        Signal s = silence ((int) (1.2 * kRate)); double p[24] {}; for (int i = (int) (0.1 * kRate); i < (int) (1.0 * kRate); ++i) { const double t = i / kRate - 0.1, hz = noteHz (t < 0.3 ? 50 : t < 0.6 ? 53 : 50); for (int k = 1; k <= 20; ++k) { p[k] += 2.0 * kPi * k * hz / kRate; s[(size_t) i] += (float) (0.2 / k * std::sin (p[k]) * std::exp (-t * (0.7 + 0.2 * k)) * std::min (1.0, t * 2000.0)); } } noise (s, 3.0e-4, 1.5e-4);
        std::string said; double late = 0.0; for (const auto& x : listen (s, StringEar::guitar)) if (x.n.what != What::bend) { said += (x.n.what == What::off ? "-" : "") + std::to_string (x.n.note) + " "; if (x.n.what == What::on && x.n.note == 53) late = 1000.0 * (x.at - 0.4); } yes ("a hammer-on and a pull-off: " + said, said == "50 53 -50 50 -53 -50 "); between ("  how late, ms", late, 1.0, 45.0);
    }
    {
        Signal s = silence ((int) (2.0 * kRate)); noise (s, 1.0e-3, 5.0e-4); int ons = 0; for (const auto& x : listen (s, StringEar::bass)) ons += x.n.what == What::on; between ("hum at -60 dBFS and hiss play nothing", ons, 0, 0); s = silence ((int) (2.0 * kRate)); for (int i = 0; i < 6; ++i) pluck (s, noteHz (40), 0.3, 0.1 + 0.3 * i, 0.03, (uint32_t) i, 0.1, 0.2, 1.0e-4, 0.008, 1.0); ons = 0; for (const auto& x : listen (s, StringEar::guitar)) ons += x.n.what == What::on; std::printf ("      six dead strokes of 30 ms: %d notes\n", ons);
        s = silence ((int) (1.5 * kRate)); for (const int n : { 40, 47, 52, 56, 59, 64 }) pluck (s, noteHz (n), 0.08, 0.1 + 0.003 * (n - 40) / 4, 1.2, (uint32_t) n, 0.13, 0.17, 6.0e-5, 1.4); std::string said; for (const auto& x : listen (s, StringEar::guitar)) if (x.n.what == What::on) said += std::to_string (x.n.note) + " "; std::printf ("      a chord of E major, six strings, gives: %s(one note at a time is what it can do)\n", said.empty() ? "nothing " : said.c_str());
    }
    { Signal s = silence ((int) (1.0 * kRate)); pluck (s, noteHz (45), 0.3, 0.1, 0.8, 5, 0.12, 0.2, 6.0e-5, 1.5); const auto a = listen (s, StringEar::guitar, 0.9f, true, 32), b = listen (s, StringEar::guitar, 0.9f, true, 512); bool same = a.size() == b.size(); for (size_t i = 0; same && i < a.size(); ++i) same = std::abs (a[i].at - b[i].at) < 1.0e-9 && a[i].n.note == b[i].n.note && a[i].n.value == b[i].n.value; yes ("the same in small and large blocks", same); }
    { StringEar e; e.prepare (kRate); Signal s = silence ((int) (10.0 * kRate)); for (int i = 0; i < 20; ++i) pluck (s, noteHz (40 + i), 0.3, 0.5 * i, 0.45, (uint32_t) i, 0.1, 0.2, 1.0e-4, 1.5); StringEar::Note out[64]; const auto began = std::chrono::steady_clock::now(); for (size_t at = 0; at + 256 <= s.size(); at += 256) e.listen (s.data() + at, 256, out, 64); between ("share of one core, percent", 100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 10.0, 0.0, 3.0); }
    return finish();
}
