#pragma once
// Tube currents from the published equations, evaluated through tables.
//
// Triode:  E = Vp/kp * ln (1 + exp (kp * (1/mu + Vg / sqrt (kvb + Vp^2)))),  Ip = 2 E^ex / kg1
// Pentode: E = Vs/kp * ln (1 + exp (kp * (1/mu + Vg / Vs))),                Ip = 2 E^ex / kg1 * atan (Vp / kvb)
//          Is = max (0, Vg + Vs/mu)^1.5 / kg2 * (1 + 0.6 exp (-Vp / 40))
// Grid:    Ig = 6e-4 * 0.12 * ln (1 + exp (Vg / 0.12))
//
// Close to zero volts the plate voltage in these equations is 0.5 * ln (1 + exp (Vp / 0.5)):
// electrons leave the cathode with some speed, so the plate current fades out over about a
// volt instead of ending in a corner. Above 5 V this changes nothing.
//
// Both plate currents are products of functions of one variable, so tables of one
// variable with cubic interpolation are enough; they stay within 1e-5 of the equations.

#include "Simd.h"

#include <cmath>

namespace mr::amp
{
struct TubeConstants
{
    const char* type;
    bool pentode;
    double mu, ex, kg1, kp, kvb, kg2;
    double cgk, cgp, cpk;                 // farads
    double plateWatts;                    // 0 when not listed
};
const TubeConstants* findTube (const char* type) noexcept;

// Coefficients of a piecewise cubic with matching slopes: a value and its slope, for the
// place within a cell from 0 to 1. `stride` numbers lie between one power and the next.
inline void setCubic (double* k, int stride, double h, double y0, double y1, double s0, double s1) noexcept
{
    const double d0 = s0 * h, d1 = s1 * h, c2 = 3.0 * (y1 - y0) - 2.0 * d0 - d1, c3 = 2.0 * (y0 - y1) + d0 + d1;
    k[0] = y0;     k[stride] = d0;               k[2 * stride] = c2;            k[3 * stride] = c3;
    k[1] = d0 / h; k[stride + 1] = 2.0 * c2 / h; k[2 * stride + 1] = 3.0 * c3 / h; k[3 * stride + 1] = 0.0;
}

// One function of one variable and its slope. A cell is one cache line.
class Curve
{
public:
    struct Values { double a, da; };

    template <typename A, typename DA>
    void build (int cells, double from, double step, A&& a, DA&& da)
    {
        cells_.assign ((size_t) cells * 8, 0.0);
        for (int i = 0; i < cells; ++i) { const double x = from + i * step, y = x + step; setCubic (cells_.data() + (size_t) i * 8, 2, step, a (x), a (y), da (x), da (y)); }
    }
    const double* cells() const noexcept { return cells_.data(); } // eight numbers each
    // At `place` cells from the beginning.
    MR_AMP_INLINE Values at (double place) const noexcept
    {
        using simd::Two;
        double rest; const int cell = simd::wholePart (place, rest);
        const double* const k = cells_.data() + (size_t) cell * 8;
        const Two t = Two::all (rest);
        const Two y = simd::plusProduct (simd::plusProduct (Two::load (k), Two::load (k + 2), t), simd::plusProduct (Two::load (k + 4), Two::load (k + 6), t), simd::times (t, t));
        return { y.first(), y.second() };
    }
private:
    simd::Buffer cells_;
};

// Two functions of one variable and their slopes.
class Curves
{
public:
    struct Values { double a, da, b, db; };

    void resize (int cells) { cells_.assign ((size_t) cells * 16, 0.0); }
    const double* cells() const noexcept { return cells_.data(); } // sixteen numbers each
    template <typename A, typename DA, typename B, typename DB>
    void fill (int first, int count, double from, double step, A&& a, DA&& da, B&& b, DB&& db)
    {
        for (int i = 0; i < count; ++i)
        {
            const double x = from + i * step, y = x + step;
            double* const k = cells_.data() + (size_t) (first + i) * 16;
            setCubic (k, 4, step, a (x), a (y), da (x), da (y));
            setCubic (k + 2, 4, step, b (x), b (y), db (x), db (y));
        }
    }
    MR_AMP_INLINE Values at (double place) const noexcept
    {
        using simd::Four;
        double rest; const int cell = simd::wholePart (place, rest);
        const double* const k = cells_.data() + (size_t) cell * 16;
        const Four t = Four::all (rest);
        const Four y = simd::plusProduct (simd::plusProduct (Four::load (k), Four::load (k + 4), t), simd::plusProduct (Four::load (k + 8), Four::load (k + 12), t), simd::times (t, t));
        const simd::Two one = simd::lowHalf (y), two = simd::highHalf (y);
        return { one.first(), one.second(), two.first(), two.second() };
    }

private:
    simd::Buffer cells_;
};

// Curves over -8 .. 1536 V: steps of 0.25 V up to 24 V, 0.5 V up to 64 V, 8 V above.
class VoltageCurves
{
public:
    static constexpr double kBottom = -8.0, kFine = 24.0, kKnee = 64.0, kTop = 1536.0;
    template <typename A, typename DA, typename B, typename DB>
    void build (A&& a, DA&& da, B&& b, DB&& db)
    {
        curves_.resize (kSecond + 80 + 184);
        curves_.fill (0, kSecond, kBottom, 0.25, a, da, b, db);
        curves_.fill (kSecond, 80, kFine, 0.5, a, da, b, db);
        curves_.fill (kSecond + 80, 184, kKnee, 8.0, a, da, b, db);
    }
    MR_AMP_INLINE Curves::Values operator() (double v) const noexcept // kBottom <= v < kTop
    {
        return curves_.at (v < kFine ? 4.0 * (v - kBottom) : (v < kKnee ? kSecond + 2.0 * (v - kFine) : kSecond + 80 + 0.125 * (v - kKnee)));
    }
    const double* cells() const noexcept { return curves_.cells(); }
private:
    static constexpr int kSecond = 128;
    Curves curves_;
};

class Tube
{
public:
    explicit Tube (const TubeConstants& c);
    const TubeConstants& constants() const noexcept { return c_; }

    struct Triode { double i, gm, gp; };                       // plate current, slopes against Vg and Vp
    struct Pentode { double i, gm, gp, gs, is, sm, sp, ss; };  // plate and screen current, slopes against Vg, Vp, Vs

    MR_AMP_INLINE Triode triode (double vg, double vp) const noexcept
    {
        if (! (vp >= VoltageCurves::kBottom)) return { 0.0, 0.0, 0.0 }; // also NaN, which must not reach a table
        const bool inside = vp < VoltageCurves::kTop;          // beyond the table the current stays what it is
        const auto p = plate_ (inside ? vp : VoltageCurves::kTop - 1.0e-6); // (Vp/kp)^ex * 2/kg1 and kp / sqrt (kvb + Vp^2)
        const double x = simd::joined (offset_, p.b, vg);
        if (! (x >= kFrom)) return { 0.0, 0.0, 0.0 };
        const auto s = drive (x);
        const double slope = p.a * s.da;
        return { p.a * s.a, slope * p.b, inside ? simd::joined (p.da * s.a, slope, p.db * vg) : 0.0 };
    }

    MR_AMP_INLINE Pentode pentode (double vg, double vp, double vs) const noexcept
    {
        const double s = vs >= kLowest ? (vs < VoltageCurves::kTop ? vs : VoltageCurves::kTop - 1.0e-6) : kLowest;
        const double p = vp >= VoltageCurves::kBottom ? (vp < VoltageCurves::kTop ? vp : VoltageCurves::kTop - 1.0e-6) : VoltageCurves::kBottom;
        const auto plate = plate_ (p);                         // atan (Vp / kvb) and 1 + 0.6 exp (-Vp / 40)
        const double inverse = 1.0 / s, ratio = c_.kp * inverse, x = offset_ + ratio * vg;
        Pentode r { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
        if (x >= kFrom)
        {
            const auto d = drive (x);
            const auto a = screen_ (s);                        // 2/kg1 * (Vs/kp)^ex
            const double base = a.a * d.a, slope = a.a * d.da * plate.a;
            r.i = base * plate.a;
            r.gm = slope * ratio;
            r.gp = base * plate.da;
            r.gs = a.da * d.a * plate.a - slope * ratio * vg * inverse;
        }
        const double q = vg + s * inverseMu_;
        if (q > 0.0)
        {
            const double root = simd::squareRoot (q) * inverseKg2_, k = root * q, slope = 1.5 * root * plate.b;
            r.is = k * plate.b; r.sm = slope; r.ss = slope * inverseMu_;
            r.sp = k * plate.db;
        }
        return r;
    }

    // One table for every tube of a type, made on first use (not on the audio thread).
    static const Tube* of (const char* type);

private:
    friend struct FourTriodes;
    friend struct FourPentodes; friend class TubeRow;
    static constexpr double kFrom = -24.0, kTo = 40.0, kLowest = 0.01;
    MR_AMP_INLINE Curve::Values drive (double x) const noexcept // ln (1 + e^x)^ex
    {
        if (x < kTo) return drive_.at ((x - kFrom) * 8.0);
        return beyond (x);
    }
    MR_AMP_OUTSIDE Curve::Values beyond (double x) const noexcept { const double y = std::pow (x, c_.ex); return { y, c_.ex * y / x }; }

    TubeConstants c_;
    double offset_, inverseMu_, inverseKg2_;                   // kp / mu, 1 / mu, 1 / kg2
    Curve drive_;
    VoltageCurves plate_, screen_;
};

// Grid current of one tube and its slope.
struct GridCurrent
{
    double i, g;
    static MR_AMP_INLINE GridCurrent at (double vg) noexcept
    {
        constexpr double scale = 0.12, conductance = 6.0e-4;
        if (! (vg >= -24.0 * scale)) return { 0.0, 0.0 };
        if (vg > 24.0 * scale) return { conductance * vg, conductance };
        const auto p = curve_.at (vg * (8.0 / scale) + 192.0);
        return { conductance * scale * p.a, conductance * p.da };
    }
private:
    friend struct FourGrids;
    static const Curve curve_;
    static Curve make();
};
} // namespace mr::amp
