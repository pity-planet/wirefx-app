#pragma once
// Tubes.h for four tubes at a time, without a jump in the usual case. The tubes may be of
// different types. Same tables, same results.

#include "Tubes.h"

namespace mr::amp
{
// One function and its slope for each of four places, each from a table of its own.
MR_AMP_INLINE void fourCurves (const double* const* cells, simd::Four place, simd::Four& y, simd::Four& slope) noexcept
{
    using simd::Four;
    alignas (16) int cell[4];
    const Four t = simd::wholeParts (place, cell), one = simd::firsts (t, t), two = simd::seconds (t, t); // t0 t0 t2 t2, t1 t1 t3 t3
    const double* const a = cells[0] + (size_t) cell[0] * 8; const double* const b = cells[1] + (size_t) cell[1] * 8;
    const double* const c = cells[2] + (size_t) cell[2] * 8; const double* const d = cells[3] + (size_t) cell[3] * 8;
    const Four p = plusProduct (simd::pairs (a, c), plusProduct (simd::pairs (a + 2, c + 2), plusProduct (simd::pairs (a + 4, c + 4), simd::pairs (a + 6, c + 6), one), one), one);
    const Four q = plusProduct (simd::pairs (b, d), plusProduct (simd::pairs (b + 2, d + 2), plusProduct (simd::pairs (b + 4, d + 4), simd::pairs (b + 6, d + 6), two), two), two);
    y = simd::firsts (p, q); slope = simd::seconds (p, q);
}

// Two functions of a voltage and their slopes, see VoltageCurves.
MR_AMP_INLINE void fourVoltageCurves (const double* const* cells, simd::Four v, simd::Four& a, simd::Four& da, simd::Four& b, simd::Four& db) noexcept
{
    using simd::Four;
    const auto fine = below (v, Four::all (VoltageCurves::kFine)), middle = below (v, Four::all (VoltageCurves::kKnee));
    const Four scale = choose (fine, Four::all (4.0), choose (middle, Four::all (2.0), Four::all (0.125)));
    const Four first = choose (fine, Four::all (-4.0 * VoltageCurves::kBottom), choose (middle, Four::all (128.0 - 2.0 * VoltageCurves::kFine), Four::all (208.0 - 0.125 * VoltageCurves::kKnee)));
    alignas (16) int cell[4]; alignas (32) double rest[4];
    simd::wholeParts (plusProduct (first, v, scale), cell).store (rest);
    const auto at = [&] (int k)
    {
        const double* const c = cells[k] + (size_t) cell[k] * 16; const Four t = Four::each (rest + k);
        return plusProduct (Four::load (c), plusProduct (Four::load (c + 4), plusProduct (Four::load (c + 8), Four::load (c + 12), t), t), t);
    };
    const Four one = at (0), two = at (1), three = at (2), four = at (3);
    const Four x = simd::firsts (one, two), y = simd::seconds (one, two), z = simd::firsts (three, four), w = simd::seconds (three, four);
    a = simd::lowHalves (x, z); da = simd::lowHalves (y, w); b = simd::highHalves (x, z); db = simd::highHalves (y, w);
}

struct FourGrids
{
    simd::Four i, g;
    static MR_AMP_INLINE FourGrids at (simd::Four vg) noexcept
    {
        using simd::Four;
        constexpr double scale = 0.12, conductance = 6.0e-4, end = 24.0 * scale;
        const auto off = below (vg, Four::all (-end));
        if (bits (off) == 15) return { Four::all (0.0), Four::all (0.0) };
        const double* const cells[4] { GridCurrent::curve_.cells(), GridCurrent::curve_.cells(), GridCurrent::curve_.cells(), GridCurrent::curve_.cells() };
        Four y, slope;
        fourCurves (cells, plusProduct (Four::all (192.0), lesser (greater (vg, Four::all (-end)), Four::all (end)), Four::all (8.0 / scale)), y, slope);
        const auto on = below (Four::all (-end), vg), beyond = below (Four::all (end), vg);
        return { only (on, choose (beyond, times (vg, Four::all (conductance)), times (y, Four::all (conductance * scale)))),
                 only (on, choose (beyond, Four::all (conductance), times (slope, Four::all (conductance)))) };
    }
};

// ln (1 + e^x)^ex of each tube.
template <typename Constants>
MR_AMP_INLINE void fourDrives (const Constants& c, simd::Four x, simd::Four& y, simd::Four& slope) noexcept
{
    using simd::Four;
    constexpr double from = -24.0, to = 40.0;
    fourCurves (c.drive, times (plus (lesser (greater (x, Four::all (from)), Four::all (to - 1.0e-9)), Four::all (-from)), Four::all (8.0)), y, slope);
    const auto alive = below (Four::all (from), x);
    y = only (alive, y); slope = only (alive, slope);
    if (allBelow (x, Four::all (to))) return;
    alignas (32) double at[4], a[4], b[4];                    // a grid far above its cathode
    x.store (at); y.store (a); slope.store (b);
    for (int k = 0; k < 4; ++k) if (at[k] >= to) { a[k] = std::pow (at[k], c.ex[k]); b[k] = c.ex[k] * a[k] / at[k]; }
    y = Four::load (a); slope = Four::load (b);
}

struct FourTriodes
{
    const double* plate[4] {}; const double* drive[4] {};
    alignas (32) double offset[4] {}, ex[4] {}, parallel[4] {};

    void set (int k, const Tube& t, double count) noexcept { plate[k] = t.plate_.cells(); drive[k] = t.drive_.cells(); offset[k] = t.offset_; ex[k] = t.c_.ex; parallel[k] = count; }
};

struct FourPentodes
{
    const double* plate[4] {}; const double* screen[4] {}; const double* drive[4] {};
    alignas (32) double offset[4] {}, ex[4] {}, kp[4] {}, inverseMu[4] {}, inverseKg2[4] {}, parallel[4] {};

    void set (int k, const Tube& t, double count) noexcept
    {
        plate[k] = t.plate_.cells(); screen[k] = t.screen_.cells(); drive[k] = t.drive_.cells();
        offset[k] = t.offset_; ex[k] = t.c_.ex; kp[k] = t.c_.kp; inverseMu[k] = t.inverseMu_; inverseKg2[k] = t.inverseKg2_; parallel[k] = count;
    }
};

// Many tubes. What one of them needs is a long chain of results that wait for each other, so
// every link of it is worked out for all tubes before the next one: then a processor finds
// enough to do at any time.
class TubeRow
{
public:
    static constexpr int kMost = 16;                         // fours of each kind
    struct Triode  { simd::Four vg, vp, a, da, b, db, s, ds, ig, gg; };
    struct Pentode { simd::Four vg, vp, vs, a, da, b, db, k, dk, inverse, steep, d, dd, ig, gg; };
    Triode triodes[kMost];                                   // vg and vp, or vg, vp and vs, are for the caller to fill in
    Pentode pentodes[kMost];

    void look (const FourTriodes* t, int numTriodes, const FourPentodes* p, int numPentodes) noexcept
    {
        using simd::Four;
        const Four bottom = Four::all (VoltageCurves::kBottom), top = Four::all (VoltageCurves::kTop - 1.0e-6);
        for (int n = 0; n < numTriodes; ++n) { Triode& y = triodes[n]; fourVoltageCurves (t[n].plate, lesser (greater (y.vp, bottom), top), y.a, y.da, y.b, y.db); }
        for (int n = 0; n < numPentodes; ++n)
        {
            Pentode& y = pentodes[n];
            const Four s = lesser (greater (y.vs, Four::all (Tube::kLowest)), top);
            Four unused, unusedToo;
            fourVoltageCurves (p[n].plate, lesser (greater (y.vp, bottom), top), y.a, y.da, y.b, y.db); // atan (Vp / kvb) and 1 + 0.6 exp (-Vp / 40)
            fourVoltageCurves (p[n].screen, s, y.k, y.dk, unused, unusedToo); // 2/kg1 * (Vs/kp)^ex
            y.vs = s; y.inverse = simd::ratio (Four::all (1.0), s); y.steep = times (Four::load (p[n].kp), y.inverse);
        }
        for (int n = 0; n < numTriodes; ++n) { Triode& y = triodes[n]; fourDrives (t[n], plusProduct (Four::load (t[n].offset), y.b, y.vg), y.s, y.ds); }
        for (int n = 0; n < numPentodes; ++n) { Pentode& y = pentodes[n]; fourDrives (p[n], plusProduct (Four::load (p[n].offset), y.steep, y.vg), y.d, y.dd); }
        for (int n = 0; n < numTriodes; ++n) { Triode& y = triodes[n]; const auto g = FourGrids::at (y.vg); y.ig = g.i; y.gg = g.g; }
        for (int n = 0; n < numPentodes; ++n) { Pentode& y = pentodes[n]; const auto g = FourGrids::at (y.vg); y.ig = g.i; y.gg = g.g; }
    }

    // Plate current, its slopes against Vp and Vg, grid current and its slope.
    struct TriodeValues { simd::Four i, gp, gm, ig, gg; };
    static MR_AMP_INLINE TriodeValues valuesOf (const Triode& y, const FourTriodes& t) noexcept
    {
        using simd::Four;
        const auto conducts = below (Four::all (VoltageCurves::kBottom), y.vp), inside = both (conducts, below (y.vp, Four::all (VoltageCurves::kTop - 1.0e-6)));
        const Four count = Four::load (t.parallel), slope = times (y.a, y.ds);
        return { times (count, only (conducts, times (y.a, y.s))), times (count, only (inside, plusProduct (times (y.da, y.s), slope, times (y.db, y.vg)))), times (count, only (conducts, times (slope, y.b))),
                 times (count, y.ig), times (count, y.gg) };
    }

    struct PentodeValues { simd::Four i, gp, gs, gm, is, sp, ss, sm, ig, gg; };
    static MR_AMP_INLINE PentodeValues valuesOf (const Pentode& y, const FourPentodes& p) noexcept
    {
        using simd::Four;
        const Four count = Four::load (p.parallel), perMu = Four::load (p.inverseMu);
        const Four base = times (times (y.k, y.d), count), slope = times (times (times (y.k, y.dd), y.a), times (y.steep, count));
        const Four q = greater (plusProduct (y.vg, y.vs, perMu), Four::all (0.0));
        const Four root = times (times (squareRoot (q), Four::load (p.inverseKg2)), count), drawn = times (root, q), steepness = times (times (Four::all (1.5), root), y.b);
        return { times (base, y.a), times (base, y.da), minus (times (times (times (y.dk, y.d), y.a), count), times (times (slope, y.vg), y.inverse)), slope,
                 times (drawn, y.b), times (drawn, y.db), times (steepness, perMu), steepness, times (count, y.ig), times (count, y.gg) };
    }
};
} // namespace mr::amp
