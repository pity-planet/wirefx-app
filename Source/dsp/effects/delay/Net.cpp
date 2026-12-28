#include "Net.h"

#include "../../core/Exp.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>

namespace mr::delay
{
namespace
{
constexpr double kGmin = 1.0e-12;
constexpr double kVt = circuit::kVt;

using dsp::quickExp; // for the junctions, good to 1e-11
// exp() that goes on as a straight line, so a wild step cannot overflow.
inline void expLine (double a, double& e, double& slope) noexcept
{
    constexpr double top = 60.0;
    if (a < -40.0)     { e = slope = 0.0; } // a blocked junction: far below its leakage
    else if (a > top)  { slope = quickExp (top); e = slope * (1.0 + a - top); }
    else               { e = slope = quickExp (a); }
}
// ln (1 + e^a) and its derivative from one exponential.
inline double softplus (double a, double& slope) noexcept
{
    if (a > 36.0)  { slope = 1.0; return a; }
    const double e = quickExp (std::max (a, -600.0));
    slope = e / (1.0 + e);
    return std::log1p (e);
}

// A function of one variable as cubics between points where value and slope are exact.
class Curve
{
public:
    template <typename Fn> // fn (x, value, slope)
    Curve (double from, double to, int steps, Fn&& fn) : from_ (from), to_ (to), h_ ((to - from) / steps), inverse_ (steps / (to - from))
    {
        points_.resize ((size_t) (2 * (steps + 2)));
        for (int i = 0; i <= steps + 1; ++i) { fn (from + i * h_, points_[(size_t) (2 * i)], points_[(size_t) (2 * i + 1)]); points_[(size_t) (2 * i + 1)] *= h_; }
    }
    bool covers (double x) const noexcept { return x >= from_ && x <= to_; }
    void at (double x, double& value, double& slope) const noexcept
    {
        const double t = (x - from_) * inverse_;
        const int i = (int) t;
        const double u = t - i, *p = points_.data() + 2 * i, c = p[2] - p[0], a = p[1] + p[3] - 2.0 * c, b = c - p[1] - a;
        value = ((a * u + b) * u + p[1]) * u + p[0];
        slope = ((3.0 * a * u + 2.0 * b) * u + p[1]) * inverse_;
    }

private:
    double from_, to_, h_, inverse_;
    std::vector<double> points_;
};

inline void addColumn (double* __restrict to, const double* __restrict from, double f, int rows) noexcept
{
    for (int r = 0; r < rows; ++r) to[r] += f * from[r];
}
} // namespace

// Koren's plate law is (vp / kp)^x times ln (1 + e^a)^x with a = kp (1 / mu + vg / s), and the grid
// current depends on the grid alone. Three curves of one variable, exact to 1e-6.
struct TubeCurves
{
    explicit TubeCurves (const circuit::TriodeModel& m)
        : bend (-30.0, 60.0, 900, [&m] (double a, double& f, double& df) { double k; const double l = softplus (a, k); f = std::pow (l, m.ex); df = m.ex * f / l * k; }),
          plate (8.0, 600.0, 592, [&m] (double v, double& f, double& df) { f = std::pow (v, m.ex); df = m.ex * f / v; }),
          grid (-1.2, 2.0, 640, [&m] (double v, double& f, double& df) { double k; const double g = softplus (12.0 * v, k) / 12.0, r = std::sqrt (g); f = m.gridG * g * r; df = 1.5 * m.gridG * r * k; })
    {
    }
    // One set per kind of tube, kept for good: copying a netlist on the audio thread must
    // not free the tables of the one it replaces.
    static const TubeCurves& of (const circuit::TriodeModel& m)
    {
        using Key = std::array<double, 6>;
        static std::mutex lock;
        static std::vector<std::pair<Key, std::unique_ptr<const TubeCurves>>> known;
        const Key key { m.mu, m.ex, m.kg1, m.kp, m.kvb, m.gridG };
        const std::lock_guard<std::mutex> guard (lock);
        for (const auto& k : known) if (k.first == key) return *k.second;
        known.emplace_back (key, std::make_unique<const TubeCurves> (m));
        return *known.back().second;
    }
    Curve bend, plate, grid;
};

int Net::node (const std::string& name)
{
    if (name == "0") return -1;
    const auto it = std::find (names_.begin(), names_.end(), name);
    if (it != names_.end()) return (int) (it - names_.begin());
    names_.push_back (name);
    return (int) names_.size() - 1;
}

void Net::R (const char* a, const char* b, double ohms) { const int na = node (a), nb = node (b); resistors_.push_back ({ na, nb, 1.0 / ohms }); }
void Net::C (const char* a, const char* b, double f)    { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, f, false }); }
void Net::L (const char* a, const char* b, double h)    { const int na = node (a), nb = node (b); reactive_.push_back ({ na, nb, h, true }); }

int Net::pot (const char* low, const char* wiper, const char* high, double ohms, circuit::Taper taper, double position)
{
    const int l = node (low), w = node (wiper), h = node (high);
    pots_.push_back ({ l, w, h, ohms, taper, position });
    return (int) pots_.size() - 1;
}
int Net::resistor (const char* a, const char* b, double ohms)
{
    const int na = node (a), nb = node (b);
    variables_.push_back ({ na, nb, ohms });
    return (int) variables_.size() - 1;
}
void Net::supply (const char* name, double volts) { const int n = node (name); sources_.push_back ({ n, volts, -1 }); }
int  Net::input (const char* name, double bias)   { const int n = node (name); sources_.push_back ({ n, bias, nu_ }); return nu_++; }
int  Net::output (const char* p, const char* n)   { const int a = node (p), b = node (n); outputs_.push_back ({ a, b }); return (int) outputs_.size() - 1; }
void Net::opamp (const char* plus, const char* minus, const char* out) { const int a = node (plus), b = node (minus), o = node (out); ideals_.push_back ({ a, b, o }); }

// Every device here has a control port a-c and an output port b-c or a-b.
void Net::addDevice (Kind kind, Use use, int sa, int sb, int sc, bool junctionA, bool junctionB, double tolA, double tolB, const double (&p)[6])
{
    const double polarity = kind == Kind::triode ? 1.0 : p[3];
    const auto vcrit = [&] (double is) { return kVt * std::log (kVt / (std::sqrt (2.0) * is)); };
    Device d { kind, use, (int) ports_.size(), -1, {}, {}, {}, 0.0, nullptr };
    std::copy (std::begin (p), std::end (p), d.p);
    ports_.push_back ({ sa, sc, sa, sc, tolA, junctionA, kind == Kind::bjt, polarity, junctionA ? vcrit (kind == Kind::bjt ? p[0] : 1.0e-14) : 0.0 });
    if (kind == Kind::bjt) ports_.push_back ({ sa, sb, sa, sb, tolB, junctionB, true, polarity, vcrit (p[0]) }); // base to collector
    else                   ports_.push_back ({ sb, sc, sb, sc, tolB, junctionB, false, polarity, 0.0 });
    devices_.push_back (d);
}
void Net::bjt (const char* c, const char* b, const char* e, const circuit::BjtModel& m, Use use)
{
    const int nc = node (c), nb = node (b), ne = node (e);
    addDevice (Kind::bjt, use, nb, nc, ne, true, true, 3.0e-5, 1.0e-3, { m.is, m.bf, m.br, m.pnp ? -1.0 : 1.0, 0.0, 0.0 });
}
void Net::jfet (const char* d, const char* g, const char* s, const circuit::JfetModel& m, Use use)
{
    const int nd = node (d), ng = node (g), ns = node (s);
    const double vp = -std::abs (m.vp);
    addDevice (Kind::jfet, use, ng, nd, ns, true, false, 2.0e-4, 1.0e-2, { m.idss / (vp * vp), vp, m.lambda, m.pChannel ? -1.0 : 1.0, 0.0, 0.0 });
}
void Net::triode (const char* p, const char* g, const char* k, const circuit::TriodeModel& m, Use use)
{
    const int np = node (p), ng = node (g), nk = node (k);
    addDevice (Kind::triode, use, ng, np, nk, false, false, 5.0e-4, 5.0e-2, { m.mu, m.ex, m.kg1, m.kp, m.kvb, m.gridG });
    devices_.back().curves = &TubeCurves::of (m);
    devices_.back().scale = 2.0 / (m.kg1 * std::pow (m.kp, m.ex));
}

void Net::setPot (int id, double position) noexcept  { auto& p = pots_[(size_t) id];      if (p.position != position) { p.position = position; stale_ = true; } }
void Net::setResistor (int id, double ohms) noexcept { auto& r = variables_[(size_t) id]; if (r.ohms != ohms) { r.ohms = ohms; stale_ = true; } }

// --- devices ---------------------------------------------------------------------------------
void Net::evaluate (const Device& d, const double* v, double* cur, double* j) noexcept
{
    const auto& p = d.p;
    switch (d.kind)
    {
        case Kind::bjt: // Ebers-Moll, transport form. v[0]: base-emitter, v[1]: base-collector
        {
            double ef, def, er, der;
            expLine (p[3] * v[0] / kVt, ef, def);
            expLine (p[3] * v[1] / kVt, er, der);
            const double transport = p[0] * (ef - er), gf = p[0] * def / kVt, gr = p[0] * der / kVt;
            cur[0] = p[3] * (p[0] / p[1] * (ef - 1.0) + transport) + kGmin * v[0];
            cur[1] = p[3] * (p[0] / p[2] * (er - 1.0) - transport) + kGmin * v[1];
            j[0] = gf / p[1] + gf + kGmin; j[1] = -gr;
            j[2] = -gf;                    j[3] = der > 0.0 ? gr / p[2] + gr + kGmin : 0.0; // blocked: nothing follows its voltage
            return;
        }
        case Kind::jfet: // square law with gate junction. v[0]: gate-source, v[1]: drain-source
        {
            const double vgs = p[3] * v[0], vds = p[3] * v[1];
            double id = 0.0, gm = 0.0, gds = 0.0;
            const double over = (vds >= 0.0 ? vgs : vgs - vds) - p[1], along = std::abs (vds);
            if (over > 0.0)
            {
                const double m = 1.0 + p[2] * along;
                if (along < over) { const double q = (2.0 * over - along) * along; id = p[0] * q * m; gm = 2.0 * p[0] * along * m; gds = p[0] * (2.0 * (over - along) * m + q * p[2]); }
                else              { id = p[0] * over * over * m; gm = 2.0 * p[0] * over * m; gds = p[0] * over * over * p[2]; }
            }
            if (vds < 0.0) { id = -id; gds += gm; gm = -gm; } // drain and source change places
            double e, de; expLine (vgs / kVt, e, de);
            cur[0] = p[3] * 1.0e-14 * (e - 1.0) + kGmin * v[0];
            cur[1] = p[3] * id + 1.0e-9 * v[1];
            j[0] = 1.0e-14 * de / kVt + kGmin; j[1] = 0.0;
            j[2] = gm;                         j[3] = gds + 1.0e-9;
            return;
        }
        case Kind::triode: // Koren's plate law with a smooth onset of grid current. v[0]: grid, v[1]: plate
        {
            const double vg = v[0], vp = v[1];
            const TubeCurves& c = *d.curves;
            double ip = 0.0, gm = 0.0, gp = 0.0;
            if (vp > 0.0)
            {
                const double inv = 1.0 / std::sqrt (p[4] + vp * vp), a = p[3] * (1.0 / p[0] + vg * inv);
                double f = 0.0, df = 0.0, q, dq;
                if (c.bend.covers (a)) c.bend.at (a, f, df);
                else if (a > 0.0) { double k; const double l = softplus (a, k); f = std::pow (l, p[1]); df = p[1] * f / l * k; }
                if (c.plate.covers (vp)) c.plate.at (vp, q, dq);
                else { q = std::pow (vp, p[1]); dq = p[1] * q / vp; }
                ip = d.scale * q * f;
                const double steer = d.scale * q * df * p[3] * inv;
                gm = steer;
                gp = d.scale * dq * f - steer * vg * vp * inv * inv;
            }
            double ig = 0.0, gg = 0.0;                                  // below -1.2 V: picoamperes
            if (c.grid.covers (vg)) c.grid.at (vg, ig, gg);
            else if (vg > 0.0) { const double r = std::sqrt (vg); ig = p[5] * vg * r; gg = 1.5 * p[5] * r; }
            cur[0] = ig + 1.0e-10 * vg;
            cur[1] = ip + 1.0e-9 * vp;
            j[0] = gg + 1.0e-10; j[1] = 0.0;
            j[2] = gm;           j[3] = gp + 1.0e-9;
            return;
        }
    }
}

double Net::limited (const Port& port, double next, double old) noexcept
{
    if (! port.junction) return next;
    const double n = port.polarity * next, o = port.polarity * old;
    if (n <= port.vcrit || std::abs (n - o) <= 2.0 * kVt) return next;
    if (o <= 0.0) return port.polarity * kVt * std::log (std::max (n / kVt, 1.0e-12));
    const double arg = 1.0 + (n - o) / kVt;
    return port.polarity * (arg > 0.0 ? o + kVt * std::log (arg) : port.vcrit);
}

// v = p + K i (v). Fixed: number of ports when known, 0 for any.
template <int Fixed>
bool Net::newton (const double* p, int limit, double exact) noexcept
{
    const int n = Fixed > 0 ? Fixed : nn_;
    double* const v = v_.data();
    double* const cur = i_.data();
    double* const jac = jac_.data();   // 4 per device
    double* const a = a_.data();       // n x (n + 1)
    const auto devices = [&] { for (size_t d = 0; d < live_.size(); ++d) evaluate (live_[d], v + live_[d].live, cur + live_[d].live, jac + 4 * d); };

    devices();
    for (int it = 0; it < limit; ++it)
    {
        // (1 - K J) dv = p + K i - v. A port whose voltage moves no current, a blocked
        // junction, has an empty column: it is left out and follows afterwards.
        int* const used = used_.data();
        int m = 0;
        for (int c = 0; c < n; ++c)
        {
            const double* j = jac + 2 * (c & ~1);
            if (j[c & 1] != 0.0 || j[2 + (c & 1)] != 0.0) used[m++] = c;
        }
        for (int r = 0; r < n; ++r)
        {
            const double* k = k_.data() + (size_t) r * (size_t) n;
            double s = p[r] - v[r];
            for (int c = 0; c < n; ++c) s += k[c] * cur[c];
            rest_[(size_t) r] = s;
        }
        // Two devices at once: eliminates the first pair of unknowns as a block. Without
        // pivots, so the general way below stands by for a pair that cannot be inverted.
        const auto inPairs = [&] (const int* u, const auto& w) noexcept
        {
            double q[4][4];
            for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) q[r][c] = w (u[r], u[c]); q[r][r] += 1.0; }
            const double d = q[0][0] * q[1][1] - q[0][1] * q[1][0];
            if (! (std::abs (d) > 1.0e-6)) return false;
            const double i = 1.0 / d;
            // x = inverse of the first block times its coupling to the second, and times its right side.
            const double b0 = rest_[(size_t) u[0]], b1 = rest_[(size_t) u[1]];
            const double x02 = (q[1][1] * q[0][2] - q[0][1] * q[1][2]) * i, x03 = (q[1][1] * q[0][3] - q[0][1] * q[1][3]) * i, y0 = (q[1][1] * b0 - q[0][1] * b1) * i;
            const double x12 = (q[0][0] * q[1][2] - q[1][0] * q[0][2]) * i, x13 = (q[0][0] * q[1][3] - q[1][0] * q[0][3]) * i, y1 = (q[0][0] * b1 - q[1][0] * b0) * i;
            const double s00 = q[2][2] - q[2][0] * x02 - q[2][1] * x12, s01 = q[2][3] - q[2][0] * x03 - q[2][1] * x13, t0 = rest_[(size_t) u[2]] - q[2][0] * y0 - q[2][1] * y1;
            const double s10 = q[3][2] - q[3][0] * x02 - q[3][1] * x12, s11 = q[3][3] - q[3][0] * x03 - q[3][1] * x13, t1 = rest_[(size_t) u[3]] - q[3][0] * y0 - q[3][1] * y1;
            const double e = s00 * s11 - s01 * s10;
            if (! (std::abs (e) > 1.0e-6)) return false;
            const double z2 = (t0 * s11 - t1 * s01) / e, z3 = (t1 * s00 - t0 * s10) / e;
            dv_[(size_t) u[0]] = y0 - x02 * z2 - x03 * z3; dv_[(size_t) u[1]] = y1 - x12 * z2 - x13 * z3;
            dv_[(size_t) u[2]] = z2; dv_[(size_t) u[3]] = z3;
            return true;
        };
        const auto coupling = [&] (int r, int c) // -(K J)
        {
            const double* k = k_.data() + (size_t) (r * n + (c & ~1));
            const double* j = jac + 2 * (c & ~1) + (c & 1);
            return -(k[0] * j[0] + k[1] * j[2]);
        };
        if (m == 2)
        {
            const int x = used[0], y = used[1];
            const double a00 = 1.0 + coupling (x, x), a01 = coupling (x, y), a10 = coupling (y, x), a11 = 1.0 + coupling (y, y), det = a00 * a11 - a01 * a10;
            if (! (std::abs (det) > 1.0e-30)) return false;
            const double inv = 1.0 / det, b0 = rest_[(size_t) x], b1 = rest_[(size_t) y];
            dv_[(size_t) x] = (b0 * a11 - b1 * a01) * inv;
            dv_[(size_t) y] = (b1 * a00 - b0 * a10) * inv;
        }
        else if (! (m == 4 && inPairs (used, coupling)))
        {
            const int w = m + 1;
            for (int r = 0; r < m; ++r)
            {
                for (int c = 0; c < m; ++c) a[r * w + c] = coupling (used[r], used[c]);
                a[r * w + r] += 1.0;
                a[r * w + m] = rest_[(size_t) used[r]];
            }
            for (int c = 0; c < m; ++c)
            {
                int best = c;
                for (int r = c + 1; r < m; ++r) if (std::abs (a[r * w + c]) > std::abs (a[best * w + c])) best = r;
                if (! (std::abs (a[best * w + c]) > 1.0e-30)) return false;
                if (best != c) for (int q = c; q < w; ++q) std::swap (a[best * w + q], a[c * w + q]);
                const double inv = 1.0 / a[c * w + c];
                for (int r = c + 1; r < m; ++r)
                {
                    const double f = a[r * w + c] * inv;
                    if (f != 0.0) for (int q = c + 1; q < w; ++q) a[r * w + q] -= f * a[c * w + q];
                }
            }
            for (int r = m - 1; r >= 0; --r)
            {
                double s = a[r * w + m];
                for (int c = r + 1; c < m; ++c) s -= a[r * w + c] * dv_[(size_t) used[c]];
                dv_[(size_t) used[r]] = s / a[r * w + r];
            }
        }
        for (int r = 0, k = 0; r < n; ++r)
        {
            if (k < m && used[k] == r) { ++k; continue; }
            double s = rest_[(size_t) r];
            for (int c = 0; c < m; ++c) s -= coupling (r, used[c]) * dv_[(size_t) used[c]];
            dv_[(size_t) r] = s;
        }

        // Small enough for the tangent to be the curve: the error left is of second order.
        // A blocked junction is a straight line already, however far its voltage moves.
        bool close = true;
        for (int r = 0; r < n; ++r)
        {
            const Port& q = livePorts_[(size_t) r];
            const double move = std::abs (dv_[(size_t) r]);
            close = close && (move < q.tol * exact || (exact == 1.0 && q.alone && q.polarity * v[r] + move < -0.2));
        }
        if (close)
        {
            last_ = it + 1;
            for (int c = 0; c < n; c += 2)
            {
                const double* j = jac + 2 * c;
                const double d0 = dv_[(size_t) c], d1 = dv_[(size_t) c + 1];
                v[c] += d0; v[c + 1] += d1;
                cur[c] += j[0] * d0 + j[1] * d1; cur[c + 1] += j[2] * d0 + j[3] * d1;
            }
            return true;
        }
        // Newton steps with limited junctions; shorter ones when they go round in circles.
        const double step = it < 12 ? 1.0 : (it < 30 ? 0.5 : 0.2);
        for (int r = 0; r < n; ++r) v[r] = limited (livePorts_[(size_t) r], v[r] + step * dv_[(size_t) r], v[r]);
        devices();
    }
    return false;
}

// --- matrices ------------------------------------------------------------------------------------
// Rows of work_: nz unknowns, then right-hand sides for x, u, the constant and i.
bool Net::assemble (bool dc) noexcept
{
    const int nodes = (int) names_.size(), nn = dc ? (int) ports_.size() : nn_;
    const auto& ports = dc ? ports_ : livePorts_;
    const int cx = nz_, cu = cx + nx_, c1 = cu + nu_, cn = c1 + 1, width = cn + nn;
    std::fill (work_.begin(), work_.end(), 0.0);
    double* const w = work_.data();
    const auto at = [w, width] (int row, int col) -> double& { return w[(size_t) row * (size_t) width + (size_t) col]; };
    // Conductance between a and b, controlled by the voltage sa - sb.
    const auto stamp = [&] (int a, int b, int sa, int sb, double g)
    {
        if (a >= 0 && sa >= 0) at (a, sa) += g;
        if (a >= 0 && sb >= 0) at (a, sb) -= g;
        if (b >= 0 && sa >= 0) at (b, sa) -= g;
        if (b >= 0 && sb >= 0) at (b, sb) += g;
    };
    const auto current = [&] (int a, int b, int col, double i) // from a through the part to b
    {
        if (a >= 0) at (a, col) -= i;
        if (b >= 0) at (b, col) += i;
    };

    for (int n = 0; n < nodes; ++n) at (n, n) += kGmin;
    for (const auto& r : resistors_) stamp (r.a, r.b, r.a, r.b, r.g);
    for (const auto& r : variables_) stamp (r.a, r.b, r.a, r.b, 1.0 / std::max (r.ohms, 1.0e-3));
    for (const auto& p : pots_)
    {
        const double f = circuit::taperFraction (p.taper, p.position);
        constexpr double endStop = 1.0; // ohms left at the end of the track
        stamp (p.low, p.wiper, p.low, p.wiper, 1.0 / (p.ohms * f + endStop));
        stamp (p.wiper, p.high, p.wiper, p.high, 1.0 / (p.ohms * (1.0 - f) + endStop));
    }
    for (int k = 0; k < nx_; ++k)
    {
        auto& c = reactive_[(size_t) k];
        c.g = dc ? (c.coil ? 1.0e6 : 0.0) : (c.coil ? 1.0 / (2.0 * fs_ * c.value) : 2.0 * fs_ * c.value); // trapezoidal rule
        stamp (c.a, c.b, c.a, c.b, c.g);
        current (c.a, c.b, cx + k, -1.0);
    }
    int row = nodes;
    for (const auto& s : sources_)
    {
        if (s.node >= 0) { at (row, s.node) += 1.0; at (s.node, row) += 1.0; }
        at (row, c1) = s.volts;
        if (s.input >= 0) at (row, cu + s.input) = 1.0;
        ++row;
    }
    for (const auto& o : ideals_)
    {
        if (o.plus  >= 0) at (row, o.plus)  += 1.0;
        if (o.minus >= 0) at (row, o.minus) -= 1.0;
        if (o.out   >= 0) at (o.out, row) += 1.0;
        ++row;
    }
    if (! dc)
        for (const auto& d : devices_)
        {
            if (d.use == Use::full) continue;
            const Port *a = &ports_[(size_t) d.port], *b = a + 1;
            stamp (a->ia, a->ib, a->sa, a->sb, d.g[0]); stamp (a->ia, a->ib, b->sa, b->sb, d.g[1]);
            stamp (b->ia, b->ib, a->sa, a->sb, d.g[2]); stamp (b->ia, b->ib, b->sa, b->sb, d.g[3]);
            current (a->ia, a->ib, c1, d.rest[0]);
            current (b->ia, b->ib, c1, d.rest[1]);
        }
    for (int k = 0; k < nn; ++k) current (ports[(size_t) k].ia, ports[(size_t) k].ib, cn + k, 1.0);

    // Gauss-Jordan with partial pivoting: the right-hand block becomes S^-1 B.
    for (int c = 0; c < nz_; ++c)
    {
        int best = c;
        for (int r = c + 1; r < nz_; ++r) if (std::abs (at (r, c)) > std::abs (at (best, c))) best = r;
        if (std::abs (at (best, c)) < 1.0e-18) return false;
        if (best != c) std::swap_ranges (&at (best, c), &at (best, c) + (width - c), &at (c, c));
        const double inv = 1.0 / at (c, c);
        double* pivot = &at (c, 0);
        for (int q = c; q < width; ++q) pivot[q] *= inv;
        for (int r = 0; r < nz_; ++r)
        {
            const double f = at (r, c);
            if (r != c && f != 0.0) addColumn (&at (r, 0) + c, pivot + c, -f, width - c);
        }
    }
    return true;
}

bool Net::solveRest()
{
    const int all = (int) ports_.size();
    if (! assemble (true)) return false;
    const int c1 = nz_ + nx_ + nu_, cn = c1 + 1, width = cn + all;
    const auto at = [&] (int row, int col) { return row >= 0 ? work_[(size_t) row * (size_t) width + (size_t) col] : 0.0; };

    // Every device on its full curve, supplies raised in steps.
    nn_ = all; live_ = devices_; livePorts_ = ports_;
    for (auto& d : live_) d.live = d.port;
    k_.assign ((size_t) (all * all), 0.0); v_.assign ((size_t) all, 0.0); i_.assign ((size_t) all, 0.0); dv_.assign ((size_t) all, 0.0); rest_.assign ((size_t) all, 0.0); used_.assign ((size_t) all, 0);
    jac_.assign ((size_t) (4 * std::max<size_t> (devices_.size(), 1)), 0.0); a_.assign ((size_t) (all * (all + 1)), 0.0);
    std::vector<double> p ((size_t) all), full ((size_t) all);
    for (int r = 0; r < all; ++r)
    {
        const Port& q = ports_[(size_t) r];
        full[(size_t) r] = at (q.sa, c1) - at (q.sb, c1);
        for (int c = 0; c < all; ++c) k_[(size_t) (r * all + c)] = at (q.sa, cn + c) - at (q.sb, cn + c);
    }
    bool ok = true;
    for (int s = 1; s <= 50 && all > 0; ++s)
    {
        for (int r = 0; r < all; ++r) p[(size_t) r] = full[(size_t) r] * s / 50.0;
        ok = newton<0> (p.data(), 400, 1.0);
    }
    if (! ok) return false;
    // On to the last digits, or the start of every sound would hear the state settle. If
    // rounding keeps the steps from getting that small, the point is as good as it gets.
    if (all > 0) (void) newton<0> (p.data(), 60, 1.0e-7);

    zRest_.assign ((size_t) nz_, 0.0);
    for (int r = 0; r < nz_; ++r)
    {
        double s = at (r, c1);
        for (int c = 0; c < all; ++c) s += at (r, cn + c) * i_[(size_t) c];
        zRest_[(size_t) r] = s;
    }
    const auto volts = [&] (int n) { return n >= 0 ? zRest_[(size_t) n] : 0.0; };

    // Tangents of the small-signal devices; the others stay ports.
    std::vector<double> rest;
    std::vector<Device> live;
    std::vector<Port> livePorts;
    for (size_t d = 0; d < devices_.size(); ++d)
    {
        Device& dev = devices_[d];
        const double* v = v_.data() + dev.port;
        double cur[2];
        evaluate (dev, v, cur, dev.g);
        dev.rest[0] = cur[0] - dev.g[0] * v[0] - dev.g[1] * v[1];
        dev.rest[1] = cur[1] - dev.g[2] * v[0] - dev.g[3] * v[1];
        if (dev.use == Use::smallSignal) continue;
        dev.live = (int) livePorts.size();
        live.push_back (dev);
        for (int k : { 0, 1 }) { livePorts.push_back (ports_[(size_t) (dev.port + k)]); rest.push_back (v[k]); }
    }
    live_ = std::move (live); livePorts_ = std::move (livePorts); vRest_ = std::move (rest);
    nn_ = (int) livePorts_.size();

    // A capacitor at rest carries no current, a coil no voltage.
    xRest_.assign ((size_t) nx_, 0.0);
    for (int k = 0; k < nx_; ++k)
    {
        const auto& c = reactive_[(size_t) k];
        const double u = volts (c.a) - volts (c.b);
        xRest_[(size_t) k] = c.coil ? -1.0e6 * u : 2.0 * fs_ * c.value * u;
    }
    yRest_.clear();
    for (const auto& o : outputs_) yRest_.push_back (volts (o.p) - volts (o.n));
    return true;
}

bool Net::prepare (double sampleRate)
{
    fs_ = sampleRate;
    nx_ = (int) reactive_.size();
    ny_ = (int) outputs_.size();
    const int all = (int) ports_.size();
    nz_ = (int) names_.size() + (int) sources_.size() + (int) ideals_.size();
    work_.assign ((size_t) nz_ * (size_t) (nz_ + nx_ + nu_ + 1 + all), 0.0);
    y_.assign ((size_t) std::max (ny_, 1), 0.0);
    failures_ = 0;
    ready_ = solveRest();
    if (! ready_) return false;

    rows_ = (nn_ + ny_ + nx_ + 3) / 4 * 4;
    m_.assign ((size_t) (rows_ * (nx_ + nu_)), 0.0); one_.assign ((size_t) rows_, 0.0); n_.assign ((size_t) (rows_ * std::max (nn_, 1)), 0.0);
    k_.assign ((size_t) (nn_ * nn_), 0.0); r_.assign ((size_t) rows_, 0.0);
    x_.assign ((size_t) nx_, 0.0); v_.assign ((size_t) nn_, 0.0); before_.assign ((size_t) nn_, 0.0); i_.assign ((size_t) nn_, 0.0); dv_.assign ((size_t) nn_, 0.0); rest_.assign ((size_t) nn_, 0.0); used_.assign ((size_t) nn_, 0);
    jac_.assign ((size_t) (2 * std::max (nn_, 2)), 0.0); a_.assign ((size_t) (nn_ * (nn_ + 1)), 0.0);
    stale_ = true;
    reset();
    return true;
}

void Net::reset() noexcept
{
    std::copy (xRest_.begin(), xRest_.end(), x_.begin());
    std::copy (vRest_.begin(), vRest_.end(), v_.begin());
    std::copy (vRest_.begin(), vRest_.end(), before_.begin());
    std::fill (y_.begin(), y_.end(), 0.0);
}

double Net::dc (const char* name) const
{
    const auto it = std::find (names_.begin(), names_.end(), std::string (name));
    return it == names_.end() || zRest_.empty() ? std::nan ("") : zRest_[(size_t) (it - names_.begin())];
}

void Net::process (const double* in) noexcept
{
    if (! ready_) return;
    if (stale_)
    {
        // Rows: ports, outputs, next state. Next state is 2 g (branch voltage) - x, negated for coils.
        stale_ = false;
        if (! assemble (false)) { ready_ = false; std::fill (y_.begin(), y_.end(), 0.0); return; }
        const int cx = nz_, c1 = nz_ + nx_ + nu_, cn = c1 + 1, width = cn + nn_;
        const auto at = [&] (int row, int col) { return row >= 0 ? work_[(size_t) row * (size_t) width + (size_t) col] : 0.0; };
        const auto fill = [&] (int row, int a, int b, double f)
        {
            for (int c = 0; c < nx_ + nu_; ++c) m_[(size_t) (c * rows_ + row)] = f * (at (a, cx + c) - at (b, cx + c));
            one_[(size_t) row] = f * (at (a, c1) - at (b, c1));
            for (int c = 0; c < nn_; ++c) n_[(size_t) (c * rows_ + row)] = f * (at (a, cn + c) - at (b, cn + c));
        };
        for (int k = 0; k < nn_; ++k)
        {
            const Port& p = livePorts_[(size_t) k];
            fill (k, p.sa, p.sb, 1.0);
            for (int c = 0; c < nn_; ++c) { k_[(size_t) (k * nn_ + c)] = n_[(size_t) (c * rows_ + k)]; n_[(size_t) (c * rows_ + k)] = 0.0; }
        }
        for (int k = 0; k < ny_; ++k) { fill (nn_ + k, outputs_[(size_t) k].p, outputs_[(size_t) k].n, 1.0); one_[(size_t) (nn_ + k)] -= yRest_[(size_t) k]; }
        for (int k = 0; k < nx_; ++k)
        {
            const auto& c = reactive_[(size_t) k];
            const double sign = c.coil ? -1.0 : 1.0;
            fill (nn_ + ny_ + k, c.a, c.b, sign * 2.0 * c.g);
            m_[(size_t) (k * rows_ + nn_ + ny_ + k)] -= sign;
        }
    }

    const int rows = rows_;
    double* __restrict r = r_.data();
    const double* __restrict one = one_.data();
    for (int k = 0; k < rows; ++k) r[k] = one[k];
    const int columns = nx_ + nu_;
    const auto z = [&] (int c) { return c < nx_ ? x_[(size_t) c] : in[c - nx_]; };
    int c = 0;
    for (; c + 4 <= columns; c += 4)
    {
        const double *__restrict a0 = m_.data() + (size_t) (c * rows), *__restrict a1 = a0 + rows, *__restrict a2 = a1 + rows, *__restrict a3 = a2 + rows;
        const double z0 = z (c), z1 = z (c + 1), z2 = z (c + 2), z3 = z (c + 3);
        for (int k = 0; k < rows; ++k) r[k] += z0 * a0[k] + z1 * a1[k] + z2 * a2[k] + z3 * a3[k];
    }
    for (; c < columns; ++c) addColumn (r, m_.data() + (size_t) (c * rows), z (c), rows);

    if (nn_ > 0)
    {
        // Start where the last two samples point to; a junction must not be thrown far.
        for (int k = 0; k < nn_; ++k)
        {
            const double v = v_[(size_t) k], d = v - before_[(size_t) k], most = livePorts_[(size_t) k].junction ? 0.005 : 5.0;
            before_[(size_t) k] = v;
            v_[(size_t) k] = v + std::clamp (d, -most, most);
        }
        const bool ok = nn_ == 2 ? newton<2> (r, 100, 1.0) : (nn_ == 4 ? newton<4> (r, 100, 1.0) : newton<0> (r, 100, 1.0));
        if (! ok) ++failures_;
        for (int k = 0; k < nn_; ++k) addColumn (r, n_.data() + (size_t) (k * rows), i_[(size_t) k], rows);
        rounds_ += last_;
    }

    bool finite = true;
    for (int k = 0; k < ny_; ++k) { y_[(size_t) k] = r[nn_ + k]; finite = finite && std::abs (r[nn_ + k]) < 1.0e6; }
    if (finite) for (int k = 0; k < nx_; ++k) x_[(size_t) k] = r[nn_ + ny_ + k];
    else        { ++failures_; reset(); }
}
} // namespace mr::delay
