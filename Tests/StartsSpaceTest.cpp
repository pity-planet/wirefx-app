// Starting sounds of delays and reverbs: does the dry sound stand in front of the echo or the room? StartsTest does not tell,
// it hears both together. Loudness, mono, switching and scenes are its part.
//
//   StartsSpaceTest                       checks those of StartsSpace.cpp, prints failures only
//   StartsSpaceTest --table [part of an id]     what was measured for every delay and reverb, as csv
//
// Nobody has listened to any of this.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/plugin/Starts.cpp"
#include "../Source/plugin/StartsMotion.cpp"
#include "../Source/plugin/StartsTone.cpp"
#include "../Source/plugin/SynthStarts.cpp"
#include "../Source/plugin/StartsIconA.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-a.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-b.cpp"
#include "../Source/plugin/StartsWanted_00c-whole-amps-c.cpp"
#include "../Source/plugin/StartsWanted_marshall-a.cpp"
#include "../Source/plugin/StartsWanted_marshall-b.cpp"
#include "../Source/plugin/StartsWanted_marshall-c.cpp"
#include "../Source/plugin/StartsWanted_f03-amps.cpp"
#include "../Source/plugin/StartsWanted_r01-amps.cpp"
#include "../Source/plugin/StartsWanted_preamps-02-a.cpp"
#include "../Source/plugin/StartsDrives.cpp"
#include "../Source/plugin/StartsIconC.cpp"
#include "../Source/plugin/StartsIconD.cpp"
#include "../Source/plugin/StartsIconE.cpp"
#include "../Source/plugin/StartsIconF.cpp"
#include "../Source/plugin/StartsWanted_00a-whole-strymon-mended.cpp"
#include "../Source/plugin/StartsAmp.cpp"
#include "../Source/plugin/StartsSpace.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-a.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-c.cpp"
#include "../Source/plugin/StartsWanted_f06-gain.cpp"
#include "../Source/plugin/StartsWanted_b01-wampler-b.cpp"
#include "../Source/plugin/StartsWanted_b02-keeley-a.cpp"
#include "../Source/plugin/StartsWanted_f01-boss.cpp"
#include "../Source/plugin/StartsWanted_f04-room.cpp"
#include "../Source/plugin/StartsWanted_f05-octave-filter.cpp"
#include "../Source/plugin/StartsWanted_f07-chasebliss.cpp"
#include "../Source/plugin/StartsWanted_f08-vibe.cpp"
#include "../Source/plugin/StartsWanted_f09-walrus.cpp"
#include "../Source/plugin/StartsWanted_r03-pedals.cpp"
#include "../Source/plugin/StartsWanted_comp-01-a.cpp"
#include "../Source/plugin/StartsWanted_comp-01-b.cpp"
#include "../Source/plugin/StartsWanted_r02-comps.cpp"
#include "../Source/plugin/StartsWanted_f02-strymon.cpp"
#include "../Source/plugin/StartsWanted_00b-whole-pedals.cpp"
#include "../Source/plugin/ReverseStarts.cpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace mr;

namespace
{
constexpr double kRate = 48000.0, kTwoPi = 6.283185307179586;
constexpr int kBlock = 240;

// Plucked chords in eighths at 120 BPM, as tools/SpaceMap.cpp plays them, but as loud as the app asks for: peaks at -12 dBFS.
std::vector<float> chords (double seconds)
{
    const int notes[] { 45, 52, 57, 60, 64, 57, 55, 59, 62, 67, 50, 57, 62, 66 }; const int n = (int) (seconds * kRate) / kBlock * kBlock; std::vector<float> x ((size_t) n, 0.0f);
    for (int k = 0; k * 12000 < n; ++k)
    {
        const double f = 440.0 * std::exp2 ((notes[k % 14] - 69) / 12.0);
        for (int i = k * 12000; i < n; ++i) { const double t = (i - k * 12000) / kRate; if (t > 1.2) break; double v = 0.0; for (int h = 1; h < 9; ++h) v += std::sin (kTwoPi * f * h * t * (1.0 + 0.0003 * h * h)) / h * std::exp (-t * (1.5 + 0.9 * h)); x[(size_t) i] += (float) (0.12 * v); }
    }
    float top = 1.0e-9f; for (const float v : x) top = std::max (top, std::abs (v)); for (float& v : x) v *= 0.2512f / top;
    return x;
}

struct Measured { double dry = 0, front = 0; };

// What of the output is the input itself, louder or softer, is the dry sound; the rest is the effect.
void spaceOf (const EffectDef& def, const std::vector<float>& values, const std::vector<float>& x, Measured& m)
{
    const auto fx = def.create(); fx->prepare (kRate, kBlock); for (size_t i = 0; i < values.size(); ++i) fx->setParameter ((int) i, values[i]); fx->reset();
    std::array<std::vector<float>, 2> y { x, x }; Block b; b.numSamples = kBlock; b.transport.bpm = 120.0; b.transport.playing = true;
    for (size_t at = 0; at + (size_t) kBlock <= x.size(); at += (size_t) kBlock) { b.left = &y[0][at]; b.right = &y[1][at]; fx->process (b); b.transport.ppq += kBlock / kRate * 2.0; }
    const size_t late = (size_t) fx->latencySamples(), from = (size_t) (2.0 * kRate); double xx = 0.0; std::array<double, 2> xy { 0.0, 0.0 };
    for (size_t i = from; i + late < x.size(); ++i) { const double l = y[0][i + late], r = y[1][i + late]; xx += (double) x[i] * x[i]; xy[0] += l * x[i]; xy[1] += r * x[i]; }
    double wet = 0.0; for (size_t c = 0; c < 2; ++c) { const double a = xy[c] / xx; for (size_t i = from; i + late < x.size(); ++i) { const double e = y[c][i + late] - a * x[i]; wet += 0.5 * e * e; } }
    const double dry = 0.5 * (xy[0] * xy[0] + xy[1] * xy[1]) / xx; m.dry = 10.0 * std::log10 (dry / xx + 1e-12); m.front = 10.0 * std::log10 ((dry + 1e-20) / (wet + 1e-20));
}

// By nature without a dry sound in front, or with one only between the notes: swells, vanishing and solo devices, a machine
// that is two tape decks and nothing else, and what is held down with the foot.
bool withoutDry (const Start& s)
{
    static const std::set<std::string> ids { "delay.swelldigital", "delay.swellbucket", "delay.swelltape", "delay.doubler", "delay.gyre", "delay.turned-solo", "delay.reverie", "reverb.vanish" }; const std::string id = s.effectId;
    return ids.contains (id) || id + "|" + s.name == "delay.expanse|Every note swells";
}
} // namespace

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::string (argv[1]) == "--table"; const std::string part = argc > 2 ? argv[2] : ""; Registry registry; registerAll (registry); std::vector<Start> all;
    for (const auto& s : table ? starts() : spaceStarts()) if (const std::string id = s.effectId; (id.starts_with ("delay.") || id.starts_with ("reverb.")) && id.find (part) != std::string::npos) all.push_back (s);
    const auto x = chords (8.0); std::vector<Measured> got (all.size()); std::atomic<size_t> next { 0 }; std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::clamp (std::thread::hardware_concurrency(), 1u, 4u); ++k) crew.emplace_back ([&] { for (size_t i; (i = next++) < all.size();) { std::vector<float> values; std::string why; if (const auto* def = registry.find (all[i].effectId); def != nullptr && startValues (registry, all[i], values, why)) spaceOf (*def, values, x, got[i]); } });
    for (auto& t : crew) t.join();

    int wrong = 0; if (table) std::printf ("effect,start,recommended,dry dB,dry sound in front by dB\n");
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& s = all[i]; const auto& m = got[i]; if (table) { std::printf ("%s,\"%s\",%s,%.1f,%.1f\n", s.effectId, s.name, s.first ? "yes" : "", m.dry, m.front); continue; }
        // The recommended one leaves the notes clear. A wash may come closer, never level with them.
        if (! withoutDry (s) && m.front < (s.first ? 4.0 : 2.0)) { ++wrong; std::printf ("FAIL  %s \"%s\": the effect stands too close to the dry sound (%.1f)\n", s.effectId, s.name, m.front); }
    }
    if (wrong == 0 && ! table) std::printf ("%d starts with the dry sound in front\n", (int) all.size());
    return wrong != 0;
}
