// Rooms and echoes are to stay clean at the levels that a rig has. A low tone that comes in and goes out softly is played through every one of them, wet alone, at four
// strengths: what stands far above the tone was made by the effect. Prints level | dirt at each strength, in dB against the tone.
//     SpaceDirtTest [part of] [parts]
//     SpaceDirtTest one <id> [dial=value]...      from far softer on
//     SpaceDirtTest loud <id> [dial=value]...     how strong it is on strings of all pitches, in dB against what comes in
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/engine/EngineDsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace mr;
int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const engine::FlushDenormals flush; const bool loud = argc > 2 && std::string (argv[1]) == "loud", one = loud || (argc > 2 && std::string (argv[1]) == "one"); const int part = argc > 1 && ! one ? std::atoi (argv[1]) : 0, parts = argc > 2 && ! one ? std::atoi (argv[2]) : 1; int k = 0;
    for (const auto& d : reg.all())
    {
        const auto& id = d->info.id; if (one && id != argv[2]) continue; if (! one && (! id.starts_with ("reverb.") && ! id.starts_with ("delay.") && ! id.starts_with ("texture.") && ! id.starts_with ("grain."))) continue; if (k++ % parts != part) continue;
        std::string line; double worst = -200.0;
        for (const double peak : loud ? std::vector<double> { 0.1 } : one ? std::vector<double> { 0.001, 0.004, 0.015, 0.03, 0.06, 0.12, 0.25, 0.35, 0.5, 0.8, 1.2 } : std::vector<double> { 0.03, 0.12, 0.35, 0.8 })
        {
            auto e = d->create(); e->prepare (48000.0, 128); for (size_t i = 0; i < d->info.params.size(); ++i) { const auto& p = d->info.params[i]; float v = p.def; for (const char* wet : { "mix", "wet" }) if (p.id == wet) v = p.max; if (p.id == "dry" || p.id == "direct") v = p.min; if (one) for (int k2 = 3; k2 < argc; ++k2) { const std::string s = argv[k2]; const auto at = s.find ('='); if (at != std::string::npos && s.substr (0, at) == p.id) v = (float) std::atof (s.c_str() + at + 1); } e->setParameter ((int) i, v); } e->reset();
            const double hz = 220.0; double into = 0, low = 0, high = 0, a[4] {}, b[4] {}; const double g = std::tan (3.14159265358979 * 1500.0 / 48000.0); std::vector<float> l (128), r (128); double z1 = 0, z2 = 0, y1 = 0, y2 = 0;
            // A high-pass of eight poles at 1.5 kHz: four times the same second order one, for each side.
            struct Hp { double x1 = 0, x2 = 0; double run (double x, double w) { const double R = 1.0 / 0.7071; const double h = (x - (R + w) * x1 - x2) / (1.0 + R * w + w * w), v = w * h + x1; x1 = w * h + v; const double q = w * v + x2; x2 = w * v + q; return h; } }; Hp hp[2][4]; (void) a; (void) b; (void) z1; (void) z2; (void) y1; (void) y2;
            for (int n = 0; n < 48000 * 3; n += 128)
            {
                for (int i = 0; i < 128; ++i) { const double t = (n + i) / 48000.0, w = t < 0.4 ? 0.5 - 0.5 * std::cos (3.14159265358979 * t / 0.4) : t < 1.2 ? 1.0 : t < 1.6 ? 0.5 + 0.5 * std::cos (3.14159265358979 * (t - 1.2) / 0.4) : 0.0; l[(size_t) i] = r[(size_t) i] = (float) (peak * w * std::sin (2.0 * 3.14159265358979 * hz * t)); if (loud) { const double s = std::fmod (t, 0.125); const int k3 = (int) (t / 0.125) * 5 % 24; double y = 0.0; for (int h = 1; h < 8; ++h) y += std::sin (2.0 * 3.14159265358979 * 98.0 * std::exp2 (k3 / 12.0) * h * t) / h; l[(size_t) i] = r[(size_t) i] = (float) (t < 1.6 ? peak * y * std::exp (-12.0 * s) : 0.0); into += (double) l[(size_t) i] * l[(size_t) i] * 2.0; } }
                Block x; x.left = l.data(); x.right = r.data(); x.numSamples = 128; x.transport.bpm = 120.0; x.transport.playing = true; x.transport.ppq = n / 24000.0; e->process (x);
                for (int i = 0; i < 128; ++i) for (int c = 0; c < 2; ++c) { const double y = c == 0 ? l[(size_t) i] : r[(size_t) i]; low += y * y; double h = y; for (auto& f : hp[c]) h = f.run (h, g); if (n > 4800) high += h * h; }
            }
            const double dirt = 10.0 * std::log10 ((high + 1.0e-20) / (low + 1.0e-12)); char text[40]; if (loud) std::snprintf (text, sizeof text, "|%.1f", 10.0 * std::log10 ((low + 1.0e-20) / into)); else if (one) std::snprintf (text, sizeof text, "|%.3g: %.1f, %.1f", peak, dirt, 10.0 * std::log10 ((low + 1.0e-20) / (peak * peak * 48000.0))); else std::snprintf (text, sizeof text, "|%6.1f", dirt); line += text; if (peak < 0.5) worst = std::max (worst, dirt);
        }
        std::printf ("%6.1f%s|%s|%s\n", worst, line.c_str(), id.c_str(), d->info.reference.c_str()); std::fflush (stdout);
    }
}
