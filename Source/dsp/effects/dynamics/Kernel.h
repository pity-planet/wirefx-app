#pragma once
// Small fixed-size circuit kernel for this family.
//
// core/Circuit.h solves any netlist, but it has no transconductance amplifier
// and no log VCA, it rebuilds itself when a resistance changes, and it is too
// slow for a detector with ten junctions. Here a circuit is cut where a buffer
// or a slow capacitor isolates two halves. Each half is a Net: resistors,
// capacitors, ideal op-amps, sources and injected currents, reduced once to
//
//     y = C x + D u        x: capacitor states   u: sources and device currents
//
// Whatever is not linear is solved around it, one or two junctions at a time.
// Everything is a member or on the stack, so a pot may move on the audio thread.

#include "../../core/Exp.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace mr::dynamics
{
constexpr double kVt = 0.02585; // thermal voltage near 27 C, as in core/Circuit.h

// exp() to about nine digits, one power after the other. Gains worked out from dB go on using it
// and not the quicker one below: a gate in front of a distorting amplifier would come out with
// other last bits, and the amplifier makes those a hundred thousand times larger.
inline double steadyExp (double x) noexcept
{
    x = x < -700.0 ? -700.0 : (x > 700.0 ? 700.0 : x);
    const double scaled = x * 1.4426950408889634;
    const auto k = (int64_t) (scaled + (scaled < 0.0 ? -0.5 : 0.5));
    const double r = (x - (double) k * 0.693147180369123816490) - (double) k * 1.90821492927058770002e-10;
    double p = 1.0 / 40320.0;
    p = p * r + 1.0 / 5040.0; p = p * r + 1.0 / 720.0; p = p * r + 1.0 / 120.0; p = p * r + 1.0 / 24.0;
    p = p * r + 1.0 / 6.0;    p = p * r + 0.5;         p = p * r + 1.0;         p = p * r + 1.0;
    return p * std::bit_cast<double> ((uint64_t) (k + 1023) << 52);
}

// exp() for junctions, which cannot overflow.
#if defined (_MSC_VER)
__forceinline
#else
inline __attribute__ ((always_inline))
#endif
double fastExp (double x) noexcept { return dsp::quickExp (x < -700.0 ? -700.0 : (x > 700.0 ? 700.0 : x)); }

// Current through a junction and its slope. Beyond 60 vt it goes on as a line.
struct Junction
{
    double is = 2.52e-9, vt = 1.752 * kVt;
    void eval (double v, double& i, double& di) const noexcept
    {
        const double a = v / vt;
        if (a > 60.0) { const double m = is * fastExp (60.0); i = m * (a - 59.0) - is; di = m / vt; return; }
        const double e = is * fastExp (a);
        i = e - is; di = e / vt;
    }
    double voltage (double i) const noexcept { return vt * std::log1p (std::max (i, 0.0) / is); }
};

// Step limit for a junction, so that Newton does not jump up the exponential.
inline double limitStep (double next, double old, double vt) noexcept
{
    if (next > 8.0 * vt && next - old > 2.0 * vt)
        return old > 0.0 ? old + vt * std::log1p ((next - old) / vt) : vt * std::log1p (next / vt);
    return next;
}

struct SolverCount { long long failures = 0; };

// Solves v = p + k i(v) for a device with rising current and k <= 0.
// `fn (v, i, di)` gives the current. Returns v; `current` belongs to that v.
template <typename Fn>
double solvePort (double p, double k, double v, double vt, double& current, SolverCount& count, Fn&& fn) noexcept
{
    for (int n = 0; n < 60; ++n)
    {
        double i, di;
        fn (v, i, di);
        const double full = (p + k * i - v) / (1.0 - k * di);
        const double next = limitStep (v + full, v, vt), step = next - v;
        v = next;
        if (std::abs (step - full) < 1.0e-12 && std::abs (full) < 1.0e-5) { current = i + di * full; return v; }
        current = i;
    }
    ++count.failures;
    if (! std::isfinite (v)) { v = 0.0; current = 0.0; }
    return v;
}

// Ebers-Moll transistor in transport form, the same law as in core/Circuit.h.
struct Bjt
{
    double is = 1.0e-14, bf = 200.0, br = 2.0;
    // Currents into base through each junction; jac = d(ibe, ibc) / d(vbe, vbc).
    void eval (double vbe, double vbc, double* i, double (*j)[2]) const noexcept
    {
        const double ef = is * fastExp (std::min (vbe / kVt, 60.0)), er = is * fastExp (std::min (vbc / kVt, 60.0));
        i[0] = (ef - is) / bf + (ef - er);
        i[1] = (er - is) / br - (ef - er);
        const double gf = ef / kVt, gr = er / kVt;
        j[0][0] = gf / bf + gf; j[0][1] = -gr;
        j[1][0] = -gf;          j[1][1] = gr / br + gr;
    }
};

// Two coupled ports, v = p + K i(v), with both voltages limited as junctions.
// `limit` false leaves the second one alone (a drain-source voltage).
template <typename Fn>
bool solvePair (const double* p, const double (*k)[2], double* v, double* i, bool limitSecond, SolverCount& count, Fn&& fn) noexcept
{
    for (int n = 0; n < 80; ++n)
    {
        double j[2][2];
        fn (v, i, j);
        const double r0 = p[0] + k[0][0] * i[0] + k[0][1] * i[1] - v[0], r1 = p[1] + k[1][0] * i[0] + k[1][1] * i[1] - v[1];
        const double a = 1.0 - k[0][0] * j[0][0] - k[0][1] * j[1][0], b = -k[0][0] * j[0][1] - k[0][1] * j[1][1];
        const double c = -k[1][0] * j[0][0] - k[1][1] * j[1][0], d = 1.0 - k[1][0] * j[0][1] - k[1][1] * j[1][1];
        const double det = a * d - b * c, d0 = (r0 * d - b * r1) / det, d1 = (a * r1 - c * r0) / det;
        const double n0 = limitStep (v[0] + d0, v[0], kVt), n1 = limitSecond ? limitStep (v[1] + d1, v[1], kVt) : v[1] + d1;
        const double miss = std::abs (n0 - v[0] - d0) + std::abs (n1 - v[1] - d1);
        v[0] = n0; v[1] = n1;
        if (miss < 1.0e-12 && std::abs (d0) + std::abs (d1) < 1.0e-5)
        {
            i[0] += j[0][0] * d0 + j[0][1] * d1;
            i[1] += j[1][0] * d0 + j[1][1] * d1;
            return true;
        }
    }
    ++count.failures;
    if (! std::isfinite (v[0] + v[1])) { v[0] = v[1] = 0.0; i[0] = i[1] = 0.0; }
    return false;
}

// Square-law JFET, symmetric in drain and source; same law as in core/Circuit.h.
struct Jfet
{
    double beta = 1.0e-3, vp = -2.0, lambda = 0.01;
    static Jfet of (double idss, double vp) noexcept { return { idss / (vp * vp), vp, 0.01 }; }
    void channel (double vgs, double vds, double& id, double& gm, double& gds) const noexcept
    {
        const bool turned = vds < 0.0;
        const double vg = turned ? vgs - vds : vgs, vd = std::abs (vds), ov = vg - vp;
        if (ov <= 0.0) { id = gm = gds = 0.0; return; }
        const double m = 1.0 + lambda * vd;
        double i, a, b;
        if (vd < ov) { const double q = (2.0 * ov - vd) * vd; i = beta * q * m; a = 2.0 * beta * vd * m; b = beta * ((2.0 * ov - 2.0 * vd) * m + q * lambda); }
        else         { i = beta * ov * ov * m; a = 2.0 * beta * ov * m; b = beta * ov * ov * lambda; }
        if (turned) { id = -i; gm = -a; gds = a + b; } else { id = i; gm = a; gds = b; }
    }
};

// The linear half of a circuit after reduction.
template <int NX, int NU, int NY>
struct Reduced
{
    double a[NX][NX] {}, b[NX][NU] {}, c[NY][NX] {}, d[NY][NU] {}, rest[NX][NU] {};
    double x[NX] {};

    double out (int row, const double* u) const noexcept
    {
        double s = 0.0;
        for (int q = 0; q < NX; ++q) s += c[row][q] * x[q];
        for (int q = 0; q < NU; ++q) s += d[row][q] * u[q];
        return s;
    }
    void advance (const double* u) noexcept
    {
        double next[NX];
        for (int j = 0; j < NX; ++j)
        {
            double s = 0.0;
            for (int q = 0; q < NX; ++q) s += a[j][q] * x[q];
            for (int q = 0; q < NU; ++q) s += b[j][q] * u[q];
            next[j] = s;
        }
        for (int j = 0; j < NX; ++j) x[j] = next[j];
    }
    // Charges the capacitors to where they come to rest with these sources.
    void settle (const double* u) noexcept
    {
        for (int j = 0; j < NX; ++j) { x[j] = 0.0; for (int q = 0; q < NU; ++q) x[j] += rest[j][q] * u[q]; }
    }
};

// Netlist with node 0 as ground and nodes 1 .. N. `Extra` counts voltage
// sources and op-amps, which each add an unknown current.
template <int N, int Extra, int NX, int NU, int NY>
class Net
{
public:
    using Model = Reduced<NX, NU, NY>;

    void r (int p, int n, double ohms) noexcept    { stamp (g_, p, n, 1.0 / ohms); }
    void c (int p, int n, double farads) noexcept  { caps_[(size_t) nc_++] = { p, n, farads }; }
    // Track of a pot between two nodes with the wiper at `fraction` from `low`; 1 ohm stays at each end.
    void pot (int low, int wiper, int high, double ohms, double fraction) noexcept { r (low, wiper, ohms * fraction + 1.0); r (wiper, high, ohms * (1.0 - fraction) + 1.0); }
    void source (int p, int u) noexcept            { rows_[(size_t) ne_++] = { p, 0, p, u }; }
    void opamp (int plus, int minus, int o) noexcept { rows_[(size_t) ne_++] = { plus, minus, o, -1 }; }
    // Input u is a current that flows into `node`, times `weight`.
    void inject (int node, int u, double weight) noexcept { if (node > 0) in_[node - 1][u] += weight; }
    void out (int row, int p, int n = 0) noexcept  { outs_[(size_t) row] = { p, n }; }

    bool reduce (double fs, Model& m) const noexcept
    {
        double w[kZ][kW];
        if (! eliminate (w, 0.0)) return false;               // capacitors open: where they come to rest
        for (int j = 0; j < NX; ++j)
            for (int q = 0; q < NU; ++q) m.rest[j][q] = 2.0 * fs * caps_[(size_t) j].f * diff (w, caps_[(size_t) j].p, caps_[(size_t) j].n, kZ + NX + q);
        return reduceMoving (fs, m);
    }

    // Keeps the capacitor states. For a control that has moved.
    bool reduceMoving (double fs, Model& m) const noexcept
    {
        double w[kZ][kW];
        if (! eliminate (w, 2.0 * fs)) return false;          // trapezoidal rule: i = g v - x
        for (int j = 0; j < NX; ++j)
        {
            const auto& cap = caps_[(size_t) j];
            const double twice = 4.0 * fs * cap.f;
            for (int q = 0; q < NX; ++q) m.a[j][q] = twice * diff (w, cap.p, cap.n, kZ + q) - (j == q ? 1.0 : 0.0);
            for (int q = 0; q < NU; ++q) m.b[j][q] = twice * diff (w, cap.p, cap.n, kZ + NX + q);
        }
        for (int j = 0; j < NY; ++j)
        {
            const auto& o = outs_[(size_t) j];
            for (int q = 0; q < NX; ++q) m.c[j][q] = diff (w, o.p, o.n, kZ + q);
            for (int q = 0; q < NU; ++q) m.d[j][q] = diff (w, o.p, o.n, kZ + NX + q);
        }
        return true;
    }

private:
    static constexpr int kZ = N + Extra, kW = kZ + NX + NU;
    struct Cap { int p = 0, n = 0; double f = 1.0e-9; };
    struct Row { int plus = 0, minus = 0, o = 0, u = -1; };
    struct Out { int p = 0, n = 0; };

    static void stamp (double (*m)[N], int p, int n, double g) noexcept
    {
        if (p > 0) m[p - 1][p - 1] += g;
        if (n > 0) m[n - 1][n - 1] += g;
        if (p > 0 && n > 0) { m[p - 1][n - 1] -= g; m[n - 1][p - 1] -= g; }
    }
    static double diff (const double (*w)[kW], int p, int n, int col) noexcept { return (p > 0 ? w[p - 1][col] : 0.0) - (n > 0 ? w[n - 1][col] : 0.0); }

    bool eliminate (double (*w)[kW], double twiceFs) const noexcept
    {
        for (int i = 0; i < kZ; ++i) for (int q = 0; q < kW; ++q) w[i][q] = 0.0;
        double g[N][N];
        for (int i = 0; i < N; ++i) for (int q = 0; q < N; ++q) g[i][q] = g_[i][q] + (i == q ? 1.0e-12 : 0.0);
        for (int j = 0; j < NX; ++j)
        {
            const auto& cap = caps_[(size_t) j];
            stamp (g, cap.p, cap.n, twiceFs > 0.0 ? twiceFs * cap.f : 1.0e-12);
            if (cap.p > 0) w[cap.p - 1][kZ + j] += 1.0;
            if (cap.n > 0) w[cap.n - 1][kZ + j] -= 1.0;
        }
        for (int i = 0; i < N; ++i)
        {
            for (int q = 0; q < N; ++q) w[i][q] = g[i][q];
            for (int q = 0; q < NU; ++q) w[i][kZ + NX + q] = in_[i][q];
        }
        for (int j = 0; j < Extra; ++j)
        {
            const auto& e = rows_[(size_t) j]; const int row = N + j;
            if (e.o > 0)     w[e.o - 1][row] += 1.0;
            if (e.plus > 0)  w[row][e.plus - 1] += 1.0;
            if (e.minus > 0) w[row][e.minus - 1] -= 1.0;
            if (e.u >= 0)    w[row][kZ + NX + e.u] = 1.0;
        }
        for (int col = 0; col < kZ; ++col)
        {
            int best = col;
            for (int i = col + 1; i < kZ; ++i) if (std::abs (w[i][col]) > std::abs (w[best][col])) best = i;
            if (std::abs (w[best][col]) < 1.0e-18) return false;
            if (best != col) for (int q = col; q < kW; ++q) std::swap (w[best][q], w[col][q]);
            const double inv = 1.0 / w[col][col];
            for (int q = col; q < kW; ++q) w[col][q] *= inv;
            for (int i = 0; i < kZ; ++i)
            {
                const double f = w[i][col];
                if (i == col || f == 0.0) continue;
                for (int q = col; q < kW; ++q) w[i][q] -= f * w[col][q];
            }
        }
        return true;
    }

    double g_[N][N] {}, in_[N][NU] {};
    std::array<Cap, (size_t) NX> caps_ {};
    std::array<Row, (size_t) (Extra > 0 ? Extra : 1)> rows_ {};
    std::array<Out, (size_t) NY> outs_ {};
    int nc_ = 0, ne_ = 0;
};

// Peak detector half used by the pedals: a drive through a resistance and a
// small capacitor into the base of a grounded-emitter transistor. A return
// resistor and a clamp diode sit at the base. Returns the collector current.
class PulseHalf
{
public:
    void prepare (double fs, double series, double farads, double returnOhms, const Junction& clamp) noexcept
    {
        half_ = 1.0 / (2.0 * fs * farads);
        k_ = -(series + half_);
        g_ = 1.0 / returnOhms; clamp_ = clamp;
    }
    void rest (double drive) noexcept { vc_ = drive; vb_ = 0.0; last_ = 0.0; }
    double tick (double drive, SolverCount& count) noexcept
    {
        double ic = 0.0, i = 0.0;
        vb_ = solvePort (drive - vc_ - half_ * last_, k_, vb_, kVt, i, count, [&] (double v, double& cur, double& slope)
        {
            const double e = kIs * fastExp (std::min (v / kVt, 60.0));
            ic = e;
            cur = e / kBf + g_ * v; slope = e / (kBf * kVt) + g_;
            if (v < 0.25)
            {
                double id, dd; clamp_.eval (-v, id, dd);
                cur -= id; slope += dd;
            }
        });
        vc_ += half_ * (i + last_);
        last_ = i;
        return ic;
    }
    double base() const noexcept { return vb_; }

private:
    static constexpr double kIs = 1.0e-14, kBf = 200.0;
    double half_ = 0.0, k_ = 0.0, g_ = 0.0, vc_ = 0.0, vb_ = 0.0, last_ = 0.0;
    Junction clamp_;
};
} // namespace mr::dynamics

namespace mr::dynamics
{
// Operating point of a circuit half with one junction: finds the current i that
// adds i * share to the inputs, and leaves inputs and capacitors where they rest.
template <typename Model, int NU, typename Fn>
double restPort (Model& m, double (&u)[NU], const double (&share)[NU], int row, double start, SolverCount& count, Fn&& fn) noexcept
{
    constexpr double probe = 1.0e-4;
    const auto add = [&] (double i) { for (int q = 0; q < NU; ++q) u[q] += i * share[q]; m.settle (u); return m.out (row, u); };
    const double p = add (0.0), k = (add (probe) - p) / probe;
    double i = 0.0;
    const double v = solvePort (p, k, start, kVt, i, count, fn);
    add (i - probe);
    return v;
}
} // namespace mr::dynamics
