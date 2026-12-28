// How far the dry sound stands in front of every delay and reverb at its defaults.
//   SpaceMap [threads] [part of an id]        csv
//   SpaceMap [threads] [part of an id] fit    the value of its mix or level at which the effect stands 9 dB (reverb) or 8 dB (delay) behind
// Plucked chords go in. What of the output is the input itself, only louder or softer, is the dry sound; the rest is the
// effect. Told are the effect against the dry sound while one plays, its loudest moment, and when it is first heard.
#include "dsp/Catalog.h"
#include "dsp/core/Effect.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace mr;
int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const int threads = argc > 1 ? std::max (1, std::atoi (argv[1])) : 4; const std::string part = argc > 2 ? argv[2] : ""; std::vector<const EffectDef*> all; for (const auto& d : reg.all()) if ((d->info.id.starts_with ("delay.") || d->info.id.starts_with ("reverb.")) && d->info.id.find (part) != std::string::npos) all.push_back (d.get());
    constexpr double fs = 48000.0; constexpr int B = 240, N = 48000 * 8 / B * B; std::vector<float> x ((size_t) N, 0.0f); const int notes[] { 45, 52, 57, 60, 64, 57, 55, 59, 62, 67, 50, 57, 62, 66 }; for (int k = 0; k < 28; ++k) { const int at = k * 12000; const double f = 440.0 * std::exp2 ((notes[k % 14] - 69) / 12.0); for (int i = at; i < N; ++i) { const double t = (i - at) / fs; if (t > 1.2) break; double v = 0.0; for (int h = 1; h < 9; ++h) v += std::sin (6.283185307 * f * h * t * (1.0 + 0.0003 * h * h)) / h * std::exp (-t * (1.5 + 0.9 * h)); x[(size_t) i] += (float) (0.12 * v); } }
    std::vector<std::string> out (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (int q = 0; q < threads; ++q) crew.emplace_back ([&] { for (size_t j; (j = next++) < all.size();)
    {
        const auto& d = *all[j]; int turned = -1; float turnedTo = 0.0f; const auto run = [&] (int stopAt) { auto fx = d.create(); fx->prepare (fs, B); for (size_t p = 0; p < d.info.params.size(); ++p) fx->setParameter ((int) p, (int) p == turned ? turnedTo : d.info.params[p].def); fx->reset(); std::vector<float> y ((size_t) N); Block b; b.numSamples = B; b.transport.bpm = 120.0; b.transport.playing = true; float l[B], r[B]; b.left = l; b.right = r; for (int at = 0; at < N; at += B) { for (int i = 0; i < B; ++i) l[i] = r[i] = at + i < stopAt ? x[(size_t) (at + i)] : 0.0f; fx->process (b); b.transport.ppq += B / fs * 2.0; for (int i = 0; i < B; ++i) y[(size_t) (at + i)] = 0.5f * (l[i] + r[i]); } return std::pair (std::move (y), fx->latencySamples()); };
        if (argc > 3)
        {
            const auto measure = [&] { const auto [y, late] = run (N / 2); double xy = 0.0, xx = 0.0, wet = 0.0; for (int i = 48000; i + late < N / 2; ++i) { xy += (double) x[(size_t) i] * y[(size_t) (i + late)]; xx += (double) x[(size_t) i] * x[(size_t) i]; } const double a = xy / xx; for (int i = 48000; i + late < N / 2; ++i) { const double e = y[(size_t) (i + late)] - a * x[(size_t) i]; wet += e * e; } return std::pair (a, 10.0 * std::log10 ((wet + 1e-20) / (a * a * xx + 1e-20))); };
            const double goal = d.info.id.starts_with ("reverb.") ? -9.0 : -8.0; const auto [a0, was] = measure(); for (const char* n : { "mix", "blend", "wet", "drywet", "effect", "effectlevel", "reverb", "echo", "echovolume", "echolevel", "delaylevel", "level" }) if (turned < 0) for (size_t p = 0; p < d.info.params.size(); ++p) if (d.info.params[p].id == n) turned = (int) p;
            char s[200]; if (turned < 0 || std::abs (a0) < 0.05 || was < goal + 1.0) { std::snprintf (s, sizeof s, "%s,,,,%.1f,", d.info.id.c_str(), was); out[j] = s; continue; } const auto& p = d.info.params[(size_t) turned]; float lo = p.min, hi = p.def; turnedTo = lo; if (measure().second > goal - 3.0) { std::snprintf (s, sizeof s, "%s,%s,%.4g,,%.1f,does not come down", d.info.id.c_str(), p.id.c_str(), (double) p.def, was); out[j] = s; continue; }
            double now = was; for (int k = 0; k < 9; ++k) { turnedTo = 0.5f * (lo + hi); now = measure().second; (now > goal ? hi : lo) = turnedTo; } std::snprintf (s, sizeof s, "%s,%s,%.4g,%.4g,%.1f,%.1f", d.info.id.c_str(), p.id.c_str(), (double) p.def, (double) turnedTo, was, now); out[j] = s; continue;
        }
        const auto [y, late] = run (N); double xy = 0.0, xx = 0.0; for (int i = 0; i + late < N; ++i) { xy += (double) x[(size_t) i] * y[(size_t) (i + late)]; xx += (double) x[(size_t) i] * x[(size_t) i]; } const double a = xy / xx; double wet = 0.0; for (int i = 48000 * 2; i + late < N; ++i) { const double e = y[(size_t) (i + late)] - a * x[(size_t) i]; wet += e * e; } double part_ = 0.0; for (int i = 48000 * 2; i + late < N; ++i) part_ += (double) x[(size_t) i] * x[(size_t) i]; const double dry = std::abs (a) * std::sqrt (part_), ratio = 20.0 * std::log10 ((std::sqrt (wet) + 1e-12) / (dry + 1e-12));
        // One stroke alone: the loudest moment of what comes after it, and when it has come up.
        const auto [z, late2] = run (4800); double hit = 0.0, top = 0.0; int when = 0; std::vector<double> env; for (int i = 0; i + 480 < N; i += 240) { double s = 0.0; for (int k = 0; k < 480; ++k) { const int n = i + k; const double e = z[(size_t) n] - (n >= late2 && n - late2 < 4800 ? a * x[(size_t) (n - late2)] : 0.0); s += e * e; } env.push_back (std::sqrt (s / 480.0)); top = std::max (top, env.back()); } for (int i = 0; i + 480 < 4800; i += 240) { double s = 0.0; for (int k = 0; k < 480; ++k) s += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)]; hit = std::max (hit, std::abs (a) * std::sqrt (s / 480.0)); } while (when < (int) env.size() && env[(size_t) when] < 0.1 * top) ++when;
        std::string mix, pre; for (const auto& p : d.info.params) { for (const char* n : { "mix", "blend", "level", "wet", "effect", "echo", "reverb", "effectlevel", "echovolume", "drywet" }) if (p.id == n && mix.empty()) mix = p.id + "=" + std::to_string (p.def).substr (0, 5) + " of " + std::to_string (p.max).substr (0, 5); if (p.id.find ("pre") == 0) pre = p.id + "=" + std::to_string (p.def).substr (0, 5); }
        std::string flags; if (a < 0.05) flags += "no-dry "; else if (ratio > 0.0) flags += "wet-over-dry "; else if (ratio > -6.0) flags += "wet-close "; if (a > 0.05 && 20.0 * std::log10 (top / (hit + 1e-12) + 1e-12) > -3.0) flags += "burst-over-dry ";
        char s[500]; std::snprintf (s, sizeof s, "%s,\"%s\",%.1f,%.1f,%.1f,%.0f,%s,%s,%s", d.info.id.c_str(), d.info.reference.substr (0, 60).c_str(), 20.0 * std::log10 (std::abs (a) + 1e-6), ratio, 20.0 * std::log10 (top / (hit + 1e-12) + 1e-12), (when * 240 - late2) / 48.0, mix.c_str(), pre.c_str(), flags.c_str()); out[j] = s;
    } }); for (auto& t : crew) t.join();
    if (argc > 3) { std::puts ("id,knob,was,now,effect was dB,effect now dB"); for (const auto& s : out) std::puts (s.c_str()); return 0; }
    std::puts ("id,original,dry gain dB,effect against dry dB,loudest after one stroke dB,first heard ms,mix,predelay,flags"); for (const auto& s : out) std::puts (s.c_str()); return 0;
}
