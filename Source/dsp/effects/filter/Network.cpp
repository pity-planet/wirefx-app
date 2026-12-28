#include "Network.h"

namespace mr::filter
{
namespace
{
constexpr double kLeak = 1.0e-12;           // from every node to ground, so that a coupling capacitor may float
// A coil at rest is a short of a milliohm. With much less its steady current, read from
// the voltage across it, would drown in rounding, and every reset() would start with a ring.
constexpr double kShort = 1.0e3;
constexpr double kRailWidth = 0.03;         // volts per e-fold of the clamp current
constexpr double kRailCurrent = 1.0;        // ampere at the rail: what a hard driven output pushes into it

// Exponential that goes on as a straight line, so that a bad guess stays finite. A
// junction that is blocked by a volt carries nothing.
inline void junction (double a, double& e, double& de) noexcept
{
    constexpr double end = 50.0;
    if (a < -40.0) { e = de = 0.0; return; }
    if (a > end) { const double top = std::exp (end); e = top * (1.0 + a - end); de = top; return; }
    e = de = std::exp (a);
}

// A Newton step up an exponential overshoots; walk along its logarithm instead.
inline double climb (double next, double old, double vt, double knee) noexcept
{
    if (next <= knee || next - old <= 2.0 * vt) return next;
    return old > knee ? old + vt * std::log1p ((next - old) / vt) : knee + vt * std::log1p ((next - knee) / vt);
}
} // namespace

bool Network::prepare (const Netlist& list, double sampleRate)
{
    nx_ = (int) list.stores_.size(); nu_ = list.inputs_; nn_ = (int) list.ports_.size();
    ny_ = (int) list.outputs_.size(); nj_ = (int) list.movable_.size();
    ready_ = false;
    if (nn_ > kMaxPorts) return false;
    rows_ = nx_ + nn_ + ny_ + nj_;
    cols_ = nx_ + 1 + nu_ + nn_ + nj_;
    stride_ = (nx_ + nn_ + ny_ + 3) / 4 * 4;

    m_.assign ((size_t) (rows_ * cols_), 0.0);
    f_.assign ((size_t) (stride_ * (cols_ - nj_)), 0.0);
    small_.assign ((size_t) (nj_ * cols_), 0.0);
    gx_.assign ((size_t) nx_, 0.0); sign_.assign ((size_t) nx_, 1.0);
    g_.clear(); for (const auto& r : list.movable_) g_.push_back (r.g);
    g0_ = g_;
    x_.assign ((size_t) nx_, 0.0); xRest_ = x_;
    y_.assign ((size_t) std::max (ny_, 1), 0.0); yRest_ = y_;
    sum_.assign ((size_t) stride_, 0.0);
    devices_ = list.devices_;
    partner_.fill (-1); owner_.fill (0);
    for (int d = 0; d < (int) devices_.size(); ++d)
    {
        const int a = devices_[(size_t) d].port;
        owner_[(size_t) a] = d;
        if (devices_[(size_t) d].kind == Kind::npn) { owner_[(size_t) a + 1] = d; partner_[(size_t) a] = a + 1; partner_[(size_t) a + 1] = a; }
    }

    // Operating point: capacitors open, coils short. The supplies come up in steps,
    // so that every solution is close to the one before.
    if (! reduce (list, true)) return false;
    assemble (true);
    v_.fill (0.0);
    look();
    const double* steady = f_.data() + (size_t) (nx_ * stride_);
    for (int step = 1; step <= 50; ++step)
    {
        double p[kMaxPorts];
        for (int a = 0; a < nn_; ++a) p[a] = steady[nx_ + a] * step / 50.0;
        if (! solve (p) && step == 50) return false;
    }
    for (int polish = 0; polish < 3; ++polish)           // down to the last digit
    {
        look();
        double p[kMaxPorts];
        for (int a = 0; a < nn_; ++a) p[a] = steady[nx_ + a];
        solve (p);
    }
    look();
    const auto rest = [&] (int row)
    {
        double s = steady[row];
        for (int c = 0; c < nn_; ++c) s += f_[(size_t) ((nx_ + 1 + nu_ + c) * stride_ + row)] * i_[(size_t) c];
        return s;
    };
    for (int j = 0; j < nx_; ++j) xRest_[(size_t) j] = rest (j);          // branch voltages for now
    for (int j = 0; j < ny_; ++j) yRest_[(size_t) j] = rest (nx_ + nn_ + j);
    vRest_ = v_;

    for (int j = 0; j < nx_; ++j)
    {
        const auto& s = list.stores_[(size_t) j];
        gx_[(size_t) j] = s.coil ? 1.0 / (2.0 * sampleRate * s.value) : 2.0 * sampleRate * s.value;
        sign_[(size_t) j] = s.coil ? -1.0 : 1.0;
        // The branch current is g v - x: none through a capacitor, a steady one through a coil.
        xRest_[(size_t) j] *= s.coil ? -kShort : gx_[(size_t) j];
    }
    if (! reduce (list, false)) return false;
    assemble (false);
    stale_ = false;
    stats_ = {};
    ready_ = true;
    reset();
    return true;
}

// Solves the node equations for unit values of every column.
bool Network::reduce (const Netlist& list, bool atRest)
{
    const int nodes = list.nodes_, sources = (int) list.sources_.size(), size = nodes + sources + (int) list.amps_.size(), width = size + cols_;
    std::vector<double> work ((size_t) (size * width), 0.0);
    const auto at = [&] (int row, int col) -> double& { return work[(size_t) (row * width + col)]; };
    const auto conductor = [&] (int a, int b, double g)
    {
        if (a >= 0) at (a, a) += g;
        if (b >= 0) at (b, b) += g;
        if (a >= 0 && b >= 0) { at (a, b) -= g; at (b, a) -= g; }
    };
    const auto inject = [&] (int a, int b, int col) { if (a >= 0) at (a, size + col) += 1.0; if (b >= 0) at (b, size + col) -= 1.0; };

    for (int n = 0; n < nodes; ++n) at (n, n) += kLeak;
    for (const auto& r : list.fixed_)   conductor (r.a, r.b, r.g);
    for (const auto& r : list.movable_) conductor (r.a, r.b, r.g);
    for (int j = 0; j < nx_; ++j)
    {
        const auto& s = list.stores_[(size_t) j];
        conductor (s.a, s.b, atRest ? (s.coil ? kShort : kLeak) : gx_[(size_t) j]);
        if (! atRest) inject (s.a, s.b, j);
    }
    int row = nodes;
    for (const auto& s : list.sources_)
    {
        at (row, s.a) = 1.0; at (s.a, row) = 1.0;
        at (row, size + (s.input < 0 ? nx_ : nx_ + 1 + s.input)) = s.input < 0 ? s.volts : 1.0;
        ++row;
    }
    for (const auto& o : list.amps_)
    {
        if (o.plus  >= 0) at (row, o.plus)  += 1.0;
        if (o.minus >= 0) at (row, o.minus) -= 1.0;
        at (row, o.out) -= o.inverseGain;
        at (o.out, row) += 1.0;
        ++row;
    }
    for (int j = 0; j < nn_; ++j) { const auto& p = list.ports_[(size_t) j];   inject (p.ib, p.ia, nx_ + 1 + nu_ + j); }
    for (int j = 0; j < nj_; ++j) { const auto& r = list.movable_[(size_t) j]; inject (r.b, r.a, nx_ + 1 + nu_ + nn_ + j); }

    for (int c = 0; c < size; ++c)
    {
        int best = c;
        for (int r = c + 1; r < size; ++r) if (std::abs (at (r, c)) > std::abs (at (best, c))) best = r;
        if (std::abs (at (best, c)) < 1.0e-18) return false;
        if (best != c) for (int q = c; q < width; ++q) std::swap (at (best, q), at (c, q));
        const double inverse = 1.0 / at (c, c);
        for (int q = c; q < width; ++q) at (c, q) *= inverse;
        for (int r = 0; r < size; ++r)
        {
            const double f = at (r, c);
            if (r == c || f == 0.0) continue;
            for (int q = c; q < width; ++q) at (r, q) -= f * at (c, q);
        }
    }

    const auto across = [&] (int r, int a, int b)
    {
        for (int c = 0; c < cols_; ++c) m (r, c) = (a >= 0 ? at (a, size + c) : 0.0) - (b >= 0 ? at (b, size + c) : 0.0);
    };
    int r = 0;
    for (const auto& s : list.stores_)  across (r++, s.a, s.b);
    for (const auto& p : list.ports_)   across (r++, p.sa, p.sb);
    for (const auto& o : list.outputs_) across (r++, o.a, o.b);
    for (const auto& q : list.movable_) across (r++, q.a, q.b);
    return true;
}

void Network::assemble (bool branches) noexcept
{
    const int used = cols_ - nj_, plain = nx_ + nn_ + ny_; // columns and rows without the movable resistors
    // Voltages of the movable resistors by every column: (I - Mjj dG) v = Mj.
    const int width = cols_;
    const auto s = [&] (int row, int col) -> double& { return small_[(size_t) (row * width + col)]; };
    for (int a = 0; a < nj_; ++a)
    {
        for (int b = 0; b < nj_; ++b) s (a, b) = (a == b ? 1.0 : 0.0) - m (plain + a, used + b) * (g_[(size_t) b] - g0_[(size_t) b]);
        for (int c = 0; c < used; ++c) s (a, nj_ + c) = m (plain + a, c);
    }
    for (int c = 0; c < nj_; ++c)
    {
        int best = c;
        for (int r = c + 1; r < nj_; ++r) if (std::abs (s (r, c)) > std::abs (s (best, c))) best = r;
        if (best != c) for (int q = c; q < width; ++q) std::swap (s (best, q), s (c, q));
        const double inverse = 1.0 / s (c, c);
        for (int q = c; q < width; ++q) s (c, q) *= inverse;
        for (int r = 0; r < nj_; ++r)
        {
            const double f = s (r, c);
            if (r == c || f == 0.0) continue;
            for (int q = c; q < width; ++q) s (r, q) -= f * s (c, q);
        }
    }

    for (int c = 0; c < used; ++c)
    {
        double* to = f_.data() + (size_t) (c * stride_);
        for (int r = 0; r < plain; ++r) to[r] = m (r, c);
        for (int a = 0; a < nj_; ++a)
        {
            const double j = (g_[(size_t) a] - g0_[(size_t) a]) * s (a, nj_ + c);
            const double* from = m_.data() + (size_t) ((used + a) * rows_);
            if (j != 0.0) for (int r = 0; r < plain; ++r) to[r] += j * from[r];
        }
        if (! branches)
        {
            for (int r = 0; r < nx_; ++r) to[r] *= 2.0 * sign_[(size_t) r] * gx_[(size_t) r];
            if (c < nx_) to[c] -= sign_[(size_t) c];
        }
    }
    for (int a = 0; a < nn_; ++a)
        for (int b = 0; b < nn_; ++b) k_[(size_t) (a * nn_ + b)] = f_[(size_t) ((nx_ + 1 + nu_ + b) * stride_ + nx_ + a)];
}

void Network::reset() noexcept
{
    std::copy (xRest_.begin(), xRest_.end(), x_.begin());
    std::copy (yRest_.begin(), yRest_.end(), y_.begin());
    v_ = vRest_;
    look();
}

void Network::evaluate (const double* v, double* i, Partial* d) const noexcept
{
    for (const auto& q : devices_)
    {
        const int a = q.port;
        switch (q.kind)
        {
            case Kind::npn:
            {
                double ef, df, er, dr;
                junction (v[a] * (1.0 / kVt), ef, df); junction (v[a + 1] * (1.0 / kVt), er, dr);
                const double through = q.p[0] * (ef - er), gf = df * (1.0 / kVt), gr = dr * (1.0 / kVt);
                i[a]     = q.p[1] * (ef - 1.0) + through;
                i[a + 1] = q.p[2] * (er - 1.0) - through;
                d[a]     = { (q.p[1] + q.p[0]) * gf, -q.p[0] * gr };
                d[a + 1] = { (q.p[2] + q.p[0]) * gr, -q.p[0] * gf };
                break;
            }
            case Kind::diodes:
            {
                double ef, df, er, dr;
                junction (v[a] / q.p[1], ef, df); junction (-v[a] / q.p[3], er, dr);
                i[a] = q.p[0] * (ef - 1.0) - q.p[2] * (er - 1.0);
                d[a] = { q.p[0] * df / q.p[1] + q.p[2] * dr / q.p[3], 0.0 };
                break;
            }
            case Kind::ota:
            {
                const TanhSlope t = tanhSlope (v[a] * (0.5 / kVt));
                i[a] = q.p[0] * t.y;
                d[a] = { q.p[0] * t.dy * (0.5 / kVt), 0.0 };
                break;
            }
            case Kind::rails:
            {
                double ef, df, er, dr;
                junction ((v[a] - q.p[1]) * (1.0 / kRailWidth), ef, df); junction ((q.p[0] - v[a]) * (1.0 / kRailWidth), er, dr);
                i[a] = kRailCurrent * (ef - er);
                d[a] = { kRailCurrent / kRailWidth * (df + dr), 0.0 };
                break;
            }
        }
    }
}

double Network::limited (int port, double next, double old) const noexcept
{
    const auto& q = devices_[(size_t) owner_[(size_t) port]];
    switch (q.kind)
    {
        case Kind::npn:    return climb (next, old, kVt, 0.6);
        case Kind::diodes: return next >= 0.0 ? climb (next, old, q.p[1], 8.0 * q.p[1]) : -climb (-next, -old, q.p[3], 8.0 * q.p[3]);
        case Kind::rails:  return next > q.p[1] ? climb (next, old, kRailWidth, q.p[1]) : (next < q.p[0] ? -climb (-next, -old, kRailWidth, -q.p[0]) : next);
        case Kind::ota:    break;
    }
    return next;
}

// Finds v with v = p + K i (v). Between two looks at the devices their currents are
// taken as straight lines through the last look; a solution counts only within 10 uV
// of it, where the line is right to 1e-7 of the current. The first step uses the
// lines of the sample before.
template <int N>
bool Network::newton (const double* p, int most) noexcept
{
    constexpr double close = 1.0e-5;
    double r[N], step[N];
    for (int turn = 1; turn <= most; ++turn)
    {
        for (int a = 0; a < N; ++a)
        {
            r[a] = p[a] - v_[(size_t) a];
            for (int b = 0; b < N; ++b) r[a] += k_[(size_t) (a * N + b)] * i_[(size_t) b];
        }
        // (I - K di/dv) step = r. A blocked port moves no current: its column is empty,
        // and its own step follows from the others. That leaves one port per transistor
        // while none of them is saturated.
        int live[N], count = 0;
        double kd[N][N];
        for (int port = 0; port < N; ++port)
        {
            const int other = partner_[(size_t) port];
            const double own = slope_[(size_t) port].own, cross = other >= 0 ? slope_[(size_t) other].cross : 0.0;
            if (own == 0.0 && cross == 0.0) continue;
            for (int row = 0; row < N; ++row)
            {
                const double* k = k_.data() + (size_t) (row * N);
                kd[row][count] = k[port] * own + (other >= 0 ? k[other] * cross : 0.0);
            }
            live[count++] = port;
        }
        double move[N];
        if (count == 1) move[0] = r[live[0]] / (1.0 - kd[live[0]][0]);
        else if constexpr (N > 1)
        {
            if (count == 2)
            {
                const double a = 1.0 - kd[live[0]][0], b = -kd[live[0]][1], c = -kd[live[1]][0], d = 1.0 - kd[live[1]][1];
                const double inverse = 1.0 / (a * d - b * c), r0 = r[live[0]], r1 = r[live[1]];
                move[0] = (r0 * d - b * r1) * inverse;
                move[1] = (a * r1 - c * r0) * inverse;
            }
            else if (count > 2)
            {
                double a[N][N + 1];
                for (int row = 0; row < count; ++row)
                {
                    for (int q = 0; q < count; ++q) a[row][q] = (row == q ? 1.0 : 0.0) - kd[live[row]][q];
                    a[row][count] = r[live[row]];
                }
                for (int q = 0; q < count; ++q)
                {
                    int best = q;
                    for (int row = q + 1; row < count; ++row) if (std::abs (a[row][q]) > std::abs (a[best][q])) best = row;
                    if (best != q) for (int t = q; t <= count; ++t) std::swap (a[best][t], a[q][t]);
                    const double inverse = 1.0 / a[q][q];
                    for (int t = q + 1; t <= count; ++t) a[q][t] *= inverse;
                    for (int row = q + 1; row < count; ++row)
                        for (int t = q + 1; t <= count; ++t) a[row][t] -= a[row][q] * a[q][t];
                }
                for (int q = count - 1; q >= 0; --q)
                {
                    move[q] = a[q][count];
                    for (int t = q + 1; t < count; ++t) move[q] -= a[q][t] * move[t];
                }
            }
        }
        for (int row = 0; row < N; ++row)
        {
            step[row] = r[row];
            for (int q = 0; q < count; ++q) step[row] += kd[row][q] * move[q];
        }
        for (int q = 0; q < count; ++q) step[live[q]] = move[q];
        ++stats_.iterations;
        double longest = 0.0, away = 0.0;
        for (int c = 0; c < N; ++c)
        {
            longest = std::max (longest, std::abs (step[c]));
            away = std::max (away, std::abs (v_[(size_t) c] + step[c] - seen_[(size_t) c]));
        }
        if (away < close)
        {
            for (int c = 0; c < N; ++c) v_[(size_t) c] += step[c];
            for (int c = 0; c < N; ++c)
            {
                const int other = partner_[(size_t) c];
                i_[(size_t) c] = iSeen_[(size_t) c] + slope_[(size_t) c].own * (v_[(size_t) c] - seen_[(size_t) c]) + (other >= 0 ? slope_[(size_t) c].cross * (v_[(size_t) other] - seen_[(size_t) other]) : 0.0);
            }
            return true;
        }
        if (! (longest < 1.0e30)) return false;

        for (int q = 0; q < N; ++q) v_[(size_t) q] = limited (q, v_[(size_t) q] + step[q], v_[(size_t) q]);
        look();
    }
    return false;
}

// For the rare sample where Newton's steps circle: walk from the last solution to the
// new one. Whatever v is, it solves the equations for p = v - K i (v), so there is
// always a point to start from, and the way between is continuous.
template <int N>
bool Network::creep (const double* p, const std::array<double, kMaxPorts>& from) noexcept
{
    std::array<double, kMaxPorts> safe = from;
    double start[N], at[N];
    v_ = safe; look();
    for (int a = 0; a < N; ++a)
    {
        start[a] = v_[(size_t) a];
        for (int b = 0; b < N; ++b) start[a] -= k_[(size_t) (a * N + b)] * i_[(size_t) b];
    }
    double done = 0.0, stride = 0.25;
    for (int tries = 0; tries < 200 && done < 1.0; ++tries)
    {
        const double next = std::min (1.0, done + stride);
        for (int a = 0; a < N; ++a) at[a] = start[a] + next * (p[a] - start[a]);
        if (newton<N> (at, 12)) { done = next; safe = v_; stride *= 2.0; }
        else                    { v_ = safe; look(); stride *= 0.5; }
    }
    return done >= 1.0;
}

template <int N>
bool Network::solveFor (const double* p) noexcept
{
    const auto from = v_;
    return newton<N> (p, 24) || creep<N> (p, from);
}

bool Network::solve (const double* p) noexcept
{
    switch (nn_)
    {
        case 0: return true;
        case 1: return solveFor<1> (p);
        case 2: return solveFor<2> (p);
        case 3: return solveFor<3> (p);
        case 4: return solveFor<4> (p);
        case 5: return solveFor<5> (p);
        case 6: return solveFor<6> (p);
        case 7: return solveFor<7> (p);
        default: return solveFor<8> (p);
    }
}

void Network::process (const double* in) noexcept
{
    if (! ready_) { std::fill (y_.begin(), y_.end(), 0.0); return; }
    if (stale_) { stale_ = false; assemble (false); }
    if (changed_) look();

    double* sum = sum_.data();
    const double* column = f_.data();
    const int stride = stride_;
    std::copy (column + nx_ * stride, column + (nx_ + 1) * stride, sum);
    for (int c = 0; c < nx_; ++c)
    {
        const double w = x_[(size_t) c]; const double* f = column + c * stride;
        for (int r = 0; r < stride; ++r) sum[r] += w * f[r];
    }
    for (int c = 0; c < nu_; ++c)
    {
        const double w = in[c]; const double* f = column + (nx_ + 1 + c) * stride;
        for (int r = 0; r < stride; ++r) sum[r] += w * f[r];
    }
    ++stats_.samples;
    if (nn_ > 0)
    {
        const long long before = stats_.iterations;
        if (! solve (sum + nx_)) ++stats_.failures;
        stats_.worst = std::max (stats_.worst, (int) (stats_.iterations - before));
        for (int c = 0; c < nn_; ++c)
        {
            const double w = i_[(size_t) c]; const double* f = column + (nx_ + 1 + nu_ + c) * stride;
            for (int r = 0; r < stride; ++r) sum[r] += w * f[r];
        }
    }

    double all = 0.0;
    for (int r = 0; r < stride; ++r) all += sum[r];
    if (! std::isfinite (all))
    {
        ++stats_.notFinite;
        reset();
        return;
    }
    for (int c = 0; c < nx_; ++c) x_[(size_t) c] = sum[c];
    for (int c = 0; c < ny_; ++c) y_[(size_t) c] = sum[nx_ + nn_ + c];
}
} // namespace mr::filter
