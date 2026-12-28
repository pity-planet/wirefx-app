// The contract for Workshop and Delta, which run other blocks of the family inside, and
// their folding. They cost as much as what they hold, so they get a program of their own.
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"

using namespace drivetest;

namespace
{
// The loudest line between the harmonics of a 1 kHz tone, against the tone.
double folded (Subject& s, double levelDb)
{
    constexpr size_t n = 32768, tone = 683;
    Samples x (n + 36000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10.0, levelDb / 20.0) * std::sin (2.0 * kPi * (double) tone * (double) i / (double) n));
    s.reset();
    const Samples y = s.run (x);
    std::vector<Cx> a (n);
    for (size_t i = 0; i < n; ++i) { const double t = 2.0 * kPi * (double) i / (double) n; a[i] = y[y.size() - n + i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t)); }
    transform (a);
    double worst = 0.0;
    for (size_t b = 14; b < n * 5 / 12; ++b) { const size_t off = b % tone; if (off > 6 && off < tone - 6) worst = std::max (worst, std::abs (a[b])); }
    return db (worst / std::abs (a[tone]));
}
} // namespace

int main()
{
    checkContract (63, 64);
    checkContract (70, 71);
    checkFolding (63, 64);
    section ("Delta folds as much as the circuit it holds, no more");
    // At the defaults the high band hands its circuit the tone 12 dB louder, less 1.5 dB lost
    // in the band's own high-pass. Some of the circuits fold more the harder they are driven.
    struct Held { const char* id; double type; std::vector<std::pair<const char*, double>> stands; };
    const std::vector<Held> held { { "drive.copper", 1.0, { { "blend", 10.0 }, { "grunt", 0.0 }, { "attack", 1.0 } } }, { "drive.umber", 2.0, { { "blend", 10.0 }, { "era", 0.0 } } },
                                   { "drive.twin-ridge", 3.0, { { "blend", 10.0 }, { "mod", 10.0 }, { "growl", 0.0 }, { "bite", 1.0 } } }, { "drive.flint", 5.0, { { "blend", 100.0 }, { "filter", 1.0 } } } };
    for (const auto& h : held)
    {
        Subject delta ("drive.delta"), own (h.id);
        delta.set ("low-mute", 1.0); delta.set ("mid-mute", 1.0); delta.set ("high-type", h.type);
        for (const auto& [id, value] : h.stands) own.set (id, value);
        const double inside = folded (delta, -20.0), alone = folded (own, -9.5);
        std::printf ("      %s: %.1f dB inside Delta, %.1f dB on its own\n", h.id, inside, alone);
        within (std::string (h.id) + ": more inside than alone by, dB", inside - alone, -100.0, 3.0);
    }
    return finish();
}
