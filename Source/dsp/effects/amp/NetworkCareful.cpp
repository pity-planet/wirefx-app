// Devices other than tubes, and the search for a solution where the quick way of
// NetworkStep.cpp finds none.
#include "Network.h"

#include "Constants.h"

#include <algorithm>
#include <cstring>

namespace mr::amp
{
namespace
{
constexpr int kMaxCareful = 25, kMaxWalk = 200, kMaxTrials = 40, kMaxPorts = 64;

double softplus (double x) noexcept { return x > 40.0 ? x : (x < -40.0 ? 0.0 : std::log1p (std::exp (x))); }
double sigmoid (double x) noexcept  { return x > 40.0 ? 1.0 : (x < -40.0 ? 0.0 : 1.0 / (1.0 + std::exp (-x))); }

// Voltage step of a junction that Newton can live with.
double limitedJunction (double next, double old, double vt, double critical) noexcept
{
    if (next <= critical || std::abs (next - old) <= 2.0 * vt) return next;
    if (old > 0.0) { const double a = 1.0 + (next - old) / vt; return a > 0.0 ? old + vt * std::log (a) : critical; }
    return vt * std::log (std::max (next / vt, 1.0e-12));
}
} // namespace

// Current and slopes at the control `e`. With `careful` diodes take steps of any size, else
// no larger ones than Newton can live with: then the result is the tangent at the nearer
// voltage, and the return value true.
bool Network::otherDevice (OtherSlot& s, const double* e, bool careful, double& i, double& g, double& h) noexcept
{
    i = g = h = 0.0;
    if (! s.on) return false;
    const double u = e[s.port];
    switch (s.kind)
    {
        case DeviceKind::jfet: jfetCurrent (e[s.port + 1], u, s.p[0], s.p[1], i, h, g); return false;
        case DeviceKind::diode:
        {
            // An exponential in each direction up to 0.1 A, a straight line beyond.
            double at = u;
            if (! careful) at = u >= 0.0 ? limitedJunction (u, s.last, s.p[1], s.p[4]) : -limitedJunction (-u, -s.last, s.p[3], s.p[5]);
            i = kDiodeLeak * at; g = kDiodeLeak;
            const auto junction = [&] (double is, double vt, double v, double sign)
            {
                if (is <= 0.0) return;
                const double knee = vt * std::log (0.1 / is), x = is * std::exp (std::min (v, knee) / vt);
                i += sign * (x - is + (v > knee ? x / vt * (v - knee) : 0.0)); g += x / vt;
            };
            junction (s.p[0], s.p[1], at, 1.0); junction (s.p[2], s.p[3], -at, -1.0);
            i += g * (u - at);
            s.last = at;
            return at != u;
        }
        case DeviceKind::clamp:
        {
            const double a = (u - s.p[0]) / kZenerKnee, b = (-u - s.p[0]) / kZenerKnee;
            i = kZenerSlope * kZenerKnee * (softplus (a) - softplus (b)); g = kZenerSlope * (sigmoid (a) + sigmoid (b));
            return false;
        }
        default: // rails of an operational amplifier; volts at its input instead of amperes
        {
            const double a = (u - s.p[1]) / kRailKnee, b = (s.p[0] - u) / kRailKnee;
            i = kRailSlope * kRailKnee * (softplus (a) - softplus (b)); g = kRailSlope * (sigmoid (a) + sigmoid (b));
            return false;
        }
    }
}

// Newton with a check, for the few samples at which several tubes or diodes tip over at
// once: a step is shortened until the next one, foreseen with the same matrix, is
// smaller than it. Slow and sure. Leaves the tangents of the solution in use.
bool Network::solveCarefully (int ci) noexcept
{
    auto& c = clusters_[(size_t) ci];
    const auto& limit = plan_->clusters[(size_t) ci].tolerance;
    const int n = c.ports;
    double* const e = c.e(); double* const i = c.i(); double* const from = c.at (c.triedAt);
    const double* const e0 = c.at (c.partAt); const double* const answers = c.at (c.controlAt) + c.given * c.controlRows;
    double* const jacobian = scratch_.data(); double* const slopes = jacobian + n * n; double* const tangents = slopes + n * n;
    int order[kMaxPorts]; double miss[kMaxPorts], step[kMaxPorts];
    const auto z = [&] (int control, int current) { return -answers[current * c.controlRows + control]; }; // volts taken from a control by a current

    const auto misfit = [&] // e - e0 + Z f (e)
    {
        look (ci, i, tangents);
        for (int k = 0; k < n; ++k) { double y = e[k] - e0[k]; for (int x = 0; x < n; ++x) y += z (k, x) * i[x]; miss[k] = y; }
    };
    const auto factorise = [&]
    {
        std::fill_n (slopes, n * n, 0.0);                    // slopes[current * n + control]
        const auto g = [&] (int current, int control) -> double& { return slopes[current * n + control]; };
        const double* s = tangents;
        for (const auto& d : c.triodes)  { const int k = d.port; g (k, k) = s[0]; g (k, k + 1) = s[1]; g (k + 1, k + 1) = s[2]; s += 4; }
        for (const auto& d : c.pentodes) { const int k = d.port; g (k, k) = s[0]; g (k, k + 1) = s[1]; g (k, k + 2) = s[2]; g (k + 2, k + 2) = s[3]; g (k + 1, k) = s[4]; g (k + 1, k + 1) = s[5]; g (k + 1, k + 2) = s[6]; s += 8; }
        for (const auto& d : c.others)   { g (d.port, d.port) = s[0]; if (d.kind == DeviceKind::jfet) g (d.port, d.port + 1) = s[1]; s += 4; }
        for (int k = n - plan_->clusters[(size_t) ci].loadPorts; k < n; ++k) g (k, k) = *s++;
        for (int r = 0; r < n; ++r) for (int k = 0; k < n; ++k) { double y = r == k ? 1.0 : 0.0; for (int x = 0; x < n; ++x) y += z (r, x) * slopes[x * n + k]; jacobian[r * n + k] = y; }
        for (int k = 0; k < n; ++k)
        {
            int best = k;
            for (int r = k + 1; r < n; ++r) if (std::abs (jacobian[r * n + k]) > std::abs (jacobian[best * n + k])) best = r;
            order[k] = best;
            if (best != k) for (int x = 0; x < n; ++x) std::swap (jacobian[best * n + x], jacobian[k * n + x]);
            for (int r = k + 1; r < n; ++r) { const double y = jacobian[r * n + k] /= jacobian[k * n + k]; if (y != 0.0) for (int x = k + 1; x < n; ++x) jacobian[r * n + x] -= y * jacobian[k * n + x]; }
        }
    };
    const auto solveStep = [&] // for the present misfit; returns its size in tolerances
    {
        for (int k = 0; k < n; ++k) step[k] = -miss[k];
        for (int k = 0; k < n; ++k) { std::swap (step[k], step[order[k]]); for (int r = k + 1; r < n; ++r) step[r] -= jacobian[r * n + k] * step[k]; }
        double size = 0.0, sum = 0.0;
        for (int k = n - 1; k >= 0; --k) { for (int x = k + 1; x < n; ++x) step[k] -= jacobian[k * n + x] * step[x]; step[k] /= jacobian[k * n + k]; const double x = std::abs (step[k]) * limit[(size_t) k]; size = std::max (size, x); sum += x; }
        return sum < 1.0e30 ? size : 1.0e30; // not a number: std::max would hide it
    };

    const double* const before = c.at (c.beforeAt + c.portRows);
    std::copy_n (before, n, e);
    misfit();
    bool done = false;
    for (int round = 0; round < kMaxCareful && ! done; ++round)
    {
        ++stats_.factorisations;
        factorise();
        const double size = solveStep();
        std::copy_n (e, n, from);
        double whole[kMaxPorts]; std::copy_n (step, n, whole);
        for (double share = 1.0;; share *= 0.5)
        {
            for (int k = 0; k < n; ++k) e[k] = from[k] + share * whole[k];
            misfit();
            const double next = solveStep();
            done = next < 0.5;
            if (done || next < size * (1.0 - 0.25 * share) || share < 1.0e-6) break;
        }
    }
    if (! done)
    {
        // Walk from the solution of the last step to this one: the voltages that the
        // currents work against change little by little, and every point on the way is a
        // state that the circuit could be in.
        double first[kMaxPorts], good[kMaxPorts];
        std::copy_n (before, n, e);
        misfit();
        std::copy_n (miss, n, first);
        std::copy_n (e, n, good);
        int work = 0;
        for (double way = 0.0, stride = 0.25; work < kMaxWalk && stride > 1.0e-6;)
        {
            const double next = std::min (1.0, way + stride);
            bool there = false;
            for (int round = 0; round < 12 && ! there; ++round, ++work)
            {
                misfit();
                for (int k = 0; k < n; ++k) miss[k] -= (1.0 - next) * first[k];
                factorise();
                const double size = solveStep();
                if (! (size < 1.0e9)) break;
                for (int k = 0; k < n; ++k) e[k] += step[k];
                there = size < 0.5;
            }
            if (there) { way = next; std::copy_n (e, n, good); stride *= 2.0; done = way >= 1.0; if (done) break; }
            else { std::copy_n (good, n, e); stride *= 0.25; }
        }

        // Two tubes that drive each other can tip over: then no path leads from the old
        // state to the new one. Try from many places; the first that leads anywhere is it.
        uint32_t seed = 1;
        const auto draw = [&seed] { seed = seed * 1664525u + 1013904223u; return seed * (1.0 / 4294967296.0); };
        for (int trial = 0; trial < kMaxTrials && ! done; ++trial)
        {
            const auto high = [&] (int k) { e[k] = 1.2 * draw() * std::max (e0[k], before[k]); };
            const auto low = [&] (int k) { e[k] = 3.0 - 60.0 * draw() * draw(); };
            std::copy_n (before, n, e);
            for (const auto& s : c.triodes)  { high (s.port); low (s.port + 1); }
            for (const auto& s : c.pentodes) { high (s.port); high (s.port + 1); low (s.port + 2); }
            misfit();
            for (int round = 0; round < 25 && ! done; ++round, ++work)
            {
                factorise();
                const double size = solveStep();
                if (! (size < 1.0e12)) break;
                const double share = std::min (1.0, 3.0e4 / size);
                for (int k = 0; k < n; ++k) e[k] += share * step[k];
                misfit();
                done = size < 0.5;
            }
        }
        if (! done) std::copy_n (good, n, e);
        stats_.factorisations += work;
        misfit(); // without a solution the currents of the last good point: never wild ones
    }
    // Make controls and currents agree with the linear side.
    for (int k = 0; k < n + c.inputs; ++k) { e[k] = e0[k]; for (int x = 0; x < n; ++x) e[k] -= z (k, x) * i[x]; }
    std::copy_n (tangents, c.slopeCount, c.at (c.slopesAt));
    c.stale = true;
    return done;
}
} // namespace mr::amp
