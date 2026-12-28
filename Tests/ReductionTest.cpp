// Every compressor and limiter says how hard it presses, and what it says is true.
//
//   ReductionTest            the test
//   ReductionTest list       every effect that says something, with what it says at a loud note
//
// Asked are all effects of the kind "Compressor" (dynamics without gates and swells) and every other
// effect with a control that is called after a compressor or a limiter: amps, drives, tapes, echoes.
#include "../Source/dsp/Catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace mr;
namespace
{
int checks = 0, failed = 0;
void yes (const std::string& what, bool ok) { ++checks; if (! ok) { ++failed; std::printf ("FAIL  %s\n", what.c_str()); } }
std::string small (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }
bool has (const std::string& s, const char* w) { return s.find (w) != std::string::npos; }

int reductionOf (const Effect& fx) { for (int i = 0; i < fx.numReadouts(); ++i) { const std::string n = fx.readoutName (i); if (n == "Gain reduction" || n == "Reduction, dB") return i; } return -1; }

// Controls that are called after a compressor but are none.
bool isNone (const std::string& id, const std::string& name)
{
    if (id == "fuzz.geyser") return true;                                        // Comp of the Fuzz Factory is the bias of a transistor
    return has (name, "comp level") || has (name, "comp mode") || has (name, "comp type") || has (name, "comp ratio") || has (name, "compander") || has (name, "compensat");
}

struct Heard { float most = 0.0f, rest = 0.0f; double out = 0.0; };
// A steady note, then silence. What the effect says at its hardest, and what is left at the end.
Heard play (Effect& fx, int readout, double peak, double hz = 110.0, double seconds = 0.8, double quiet = 2.5)
{
    constexpr double fs = 48000.0; constexpr int n = 240; std::vector<float> l (n), r (n); Heard h; long long at = 0;
    for (int part = 0; part < 2; ++part)
        for (int k = 0; k < (int) ((part == 0 ? seconds : quiet) * fs / n); ++k)
        {
            for (int i = 0; i < n; ++i, ++at) l[(size_t) i] = r[(size_t) i] = part == 0 ? (float) (peak * std::sin (2.0 * 3.14159265358979 * hz * (double) at / fs)) : 0.0f;
            Block b; b.left = l.data(); b.right = r.data(); b.numSamples = n; fx.process (b); const float v = fx.readout (readout);
            if (part == 0) { h.most = std::max (h.most, std::abs (v)); if (k * n > (int) (0.6 * seconds * fs)) for (const float x : l) h.out = std::max (h.out, (double) std::abs (x)); } h.rest = std::abs (v);
        }
    return h;
}
} // namespace

int main (int argc, char** argv)
{
    Registry registry; registerAll (registry);
    if (argc > 1 && std::strcmp (argv[1], "list") == 0)
    {
        for (const auto& d : registry.all()) { auto fx = d->create(); fx->prepare (48000.0, 240); const int i = reductionOf (*fx); if (i < 0) continue; const auto h = play (*fx, i, 0.7); std::printf ("%-30s %6.1f dB   %s\n", d->info.id.c_str(), h.most, d->info.reference.c_str()); }
        return 0;
    }

    int compressors = 0, inside = 0;
    for (const auto& d : registry.all())
    {
        const auto& info = d->info; const bool dynamics = info.id.rfind ("dynamics.", 0) == 0; int knob = -1;
        for (int p = 0; p < (int) info.params.size(); ++p) { const auto n = small (info.params[(size_t) p].name); if ((has (n, "comp") || has (n, "limiter")) && ! has (n, "threshold") && ! isNone (info.id, n)) { knob = p; break; } }
        auto fx = d->create(); fx->prepare (48000.0, 240); const int i = reductionOf (*fx);
        if (dynamics)
        {
            // Gates, swells and feedback say what they do in words of their own.
            const std::string first = fx->numReadouts() > 0 ? fx->readoutName (0) : ""; if (first == "Gain" || first == "Swell" || first == "Feedback") continue;
        }
        else if (knob < 0) { if (i >= 0 && info.id != "vocal.breath-gate" && play (*fx, i, 0.0, 110.0, 0.1, 0.2).most > 0.5f) yes (info.id + ": presses on silence", false); continue; }
        yes (info.id + " (" + info.reference + "): has a compressor and says nothing about it", i >= 0); if (i < 0) continue;
        ++(dynamics ? compressors : inside);

        // Everything that presses harder is turned up, everything else stays as it comes.
        for (int p = 0; p < (int) info.params.size(); ++p)
        {
            const auto& s = info.params[(size_t) p]; const auto n = small (s.name);
            if (has (n, "threshold")) fx->setParameter (p, s.min + 0.2f * (s.max - s.min));
            else if (p == knob || has (n, "sustain") || has (n, "peak reduction") || has (n, "squeeze") || has (n, "compress")) fx->setParameter (p, s.max);
            else if (has (n, "limiter") && (s.unit == Unit::onOff || s.unit == Unit::choice)) fx->setParameter (p, s.max);
        }
        // The limiter of an amplifier works on what the amplifier gives.
        if (info.id.rfind ("amp.", 0) == 0) for (int p = 0; p < (int) info.params.size(); ++p) if (has (small (info.params[(size_t) p].name), "master") || has (small (info.params[(size_t) p].name), "gain")) fx->setParameter (p, 0.8f * info.params[(size_t) p].max);
        fx->reset(); auto loud = play (*fx, i, 0.7);
        // Some let go in two steps: what the slow one holds is gone after a few seconds more.
        if (loud.rest > 1.0f) loud.rest = play (*fx, i, 0.0, 110.0, 0.0, 6.0).rest;
        yes (info.id + ": a loud note is pressed, it says " + std::to_string (loud.most) + " dB", loud.most > 0.8f && loud.most < 80.0f);
        yes (info.id + ": in silence it lets go, " + std::to_string (loud.rest) + " dB are left", loud.rest < 1.0f || loud.rest < 0.25f * loud.most);
        fx->reset(); const auto soft = play (*fx, i, 0.007, 110.0, 0.8, 0.1);
        yes (info.id + ": a soft note is pressed less, " + std::to_string (soft.most) + " against " + std::to_string (loud.most) + " dB", soft.most < 0.8f * loud.most);
        // Two of several bands: a low note is pressed in the lowest, a high one in the highest.
        if (fx->numReadouts() > 2 && std::strcmp (fx->readoutName (1), "Gain reduction, low") == 0)
        {
            const int last = fx->numReadouts() - 1; fx->reset(); const auto low = play (*fx, 1, 0.7, 60.0, 0.6, 0.0); fx->reset(); const auto lowAbove = play (*fx, last, 0.7, 60.0, 0.6, 0.0);
            yes (info.id + ": a low note belongs to the low band", low.most >= lowAbove.most);      // one with both bands tied together presses them alike
        }
    }
    std::printf ("%d compressors, %d effects with one inside\n%d checks, %d failed\n", compressors, inside, checks, failed); return failed ? 1 : 0;
}
