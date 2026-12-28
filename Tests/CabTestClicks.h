#pragma once
// A 220 Hz sine at -18 dBFS plays while something moves for a second: nothing may click.
#include "CabTestTools.h"

#include <functional>

namespace cabtest
{
// Eighth order at 4 kHz: what a click leaves and a 220 Hz sine does not.
inline double above4k (const Signal& s, size_t from, double fs = 48000.0)
{
    struct Section { double b0, b1, a1, a2, z1 = 0, z2 = 0; double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b0 * x - a2 * y; return y; } };
    std::vector<Section> f;
    for (double q : { 0.5098, 0.6013, 0.9000, 2.5629 })
    {
        const double w = 2 * kPi * 4000 / fs, a = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + a;
        f.push_back ({ (1 + c) / 2 / a0, -(1 + c) / a0, -2 * c / a0, (1 - a) / a0 });
    }
    double peak = 0;
    for (size_t i = 0; i < s.size(); ++i) { double x = s[i]; for (auto& k : f) x = k.run (x); if (i >= from) peak = std::max (peak, std::abs (x)); }
    return peak;
}

using Turn = std::function<void (Unit&, double)>; // 0 .. 1

// `stops`: settings on the way at which the level of a steady sine is measured.
inline void clicks (const std::string& name, const std::string& id, const Turn& prepare, const Turn& turn, int stops)
{
    constexpr double fs = 48000.0;
    double loudest = 0;
    {
        Unit u (id);
        prepare (u, 0);
        for (int i = 0; i <= stops; ++i)
        {
            turn (u, (double) i / stops);
            const auto [l, r] = u.impulse (4096);
            loudest = std::max ({ loudest, std::abs (gain (l, fs, 220)), std::abs (gain (r, fs, 220)) });
        }
    }
    Unit u (id, fs, 32);
    prepare (u, 0); turn (u, 0); u.settle();
    const double amp = fromDb (-18);
    Signal l (72000), r;
    for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (amp * std::sin (2 * kPi * 220 * (double) i / fs));
    r = l;
    for (int i = 0; i < 72000; i += 32)
    {
        if (i >= 9600 && i <= 57600) turn (u, (i - 9600) / 48000.0);
        u.run (l.data() + i, r.data() + i, 32);
    }
    double peak = 0, step = 0;
    for (const Signal* s : { &l, &r })
        for (size_t i = 4801; i < s->size(); ++i) { peak = std::max (peak, (double) std::abs ((*s)[i])); step = std::max (step, (double) std::abs ((*s)[i] - (*s)[i - 1])); }
    between (name + ": above 4 kHz against the sine, dB", db (std::max (above4k (l, 4800), above4k (r, 4800)) / peak), -200, -90);
    between (name + ": largest step against a steady sine", step / (loudest * amp * 2 * std::sin (kPi * 220 / fs)), 0, 1.02);
}
} // namespace cabtest
