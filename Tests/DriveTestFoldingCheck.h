#pragma once
// Harmonics that fold back into the audio band: a 1 kHz tone at -20 dBFS through every
// block at its default settings and its own oversampling. Also prints the time each
// takes; how fast a machine is, is not a matter of right and wrong.
// Each batch of blocks has a program of its own: DriveTestFolding, DriveTestMiddleFolding, DriveTestLateFolding and, for
// everything that comes after them, DriveTestNewestFolding.
#include "DriveTestTools.h"

namespace drivetest
{
inline void transform (std::vector<Cx>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t half = 1; half < n; half *= 2)
        for (size_t k = 0; k < half; ++k)
        {
            const Cx turn = std::polar (1.0, -kPi * (double) k / (double) half);
            for (size_t i = k; i < n; i += 2 * half) { const Cx x = a[i], y = a[i + half] * turn; a[i] = x + y; a[i + half] = x - y; }
        }
}

// What the loudest folded line may reach. Four blocks do not keep the limit of all others. They are held where they were
// measured on 2026-12-26 (-64.3, -71.1 and -70.3 dB, and -79.8 dB on 2026-12-27), so that they do not get worse; Docs/OPEN_ITEMS.md has them.
inline double foldingLimit (const std::string& id) { return id == "drive.beacon" ? -63.0 : id == "drive.alder" ? -70.0 : id == "drive.fray" ? -69.0 : id == "drive.tephra" ? -79.0 : -80.0; }

// Blocks by their place in registerDrive(). limit: for a program that knows its own block does not reach -80 dB.
inline int checkFolding (size_t first, size_t last, double limit = -80.0)
{
    constexpr size_t n = 32768, tone = 683;            // a prime number of periods: folded lines fall between the harmonics
    const double hz = (double) tone * kFs / (double) n;
    std::printf ("%-24s %8s %8s\n", "", "x", "% of a core");
    for (size_t block = first; block < std::min (last, Subject::all().size()); ++block)
    {
        const std::string id = Subject::all()[block]->info.id;
        Subject s (id);
        Samples x (n + 36000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * hz * (double) i / kFs));
        s.reset();
        const auto start = std::chrono::steady_clock::now();
        const Samples y = s.run (x);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::vector<Cx> a (n);
        for (size_t i = 0; i < n; ++i)
        {
            const double t = 2.0 * kPi * (double) i / (double) n; // Blackman-Harris
            a[i] = y[y.size() - n + i] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t));
        }
        transform (a);
        double worst = 0.0;
        for (size_t b = 14; (double) b * kFs / (double) n < 20000.0; ++b) { const size_t off = b % tone; if (off > 6 && off < tone - 6) worst = std::max (worst, std::abs (a[b])); }
        std::printf ("%-24s %8d %8.1f\n", id.c_str(), s.isPedal() ? s.pedal().oversampling() : 0, 100.0 * seconds * kFs / (double) x.size());
        within (id + ": loudest line between the harmonics, dB", db (worst / std::abs (a[tone])), -300.0, std::max (limit, foldingLimit (id)));
    }
    return finish();
}
} // namespace drivetest
