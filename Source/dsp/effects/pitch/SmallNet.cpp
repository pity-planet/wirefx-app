#include "SmallNet.h"
#include "Simd.h"

#include <algorithm>
#include <cmath>

namespace mr::pitch
{
namespace
{
#if MR_PITCH_AVX2
struct Four
{
    __m256d v = _mm256_setzero_pd();
    void add (const double* column, __m256d by) noexcept { v = _mm256_add_pd (v, _mm256_mul_pd (_mm256_load_pd (column), by)); }
    void store (double* to) const noexcept               { _mm256_store_pd (to, v); }
    static __m256d all (double x) noexcept               { return _mm256_set1_pd (x); }
};
#else
struct Four
{
    double v[4] {};
    void add (const double* column, double by) noexcept { for (int k = 0; k < 4; ++k) v[k] += column[k] * by; }
    void store (double* to) const noexcept              { for (int k = 0; k < 4; ++k) to[k] = v[k]; }
    static double all (double x) noexcept               { return x; }
};
#endif

// Solves w + ln (w) = x. The search starts from the answer of the sample before, or, when
// x has moved far, from the exponential below -2 and the logarithm above 1. A pass of
// the correction leaves about the fourth power of the error.
double omega (double x, double lastX, double lastW) noexcept
{
    if (x < -36.0) return x < -700.0 ? 0.0 : std::exp (x);
    double w;
    const double move = (x - lastX) / (1.0 + lastW);
    if (std::abs (move) < 0.3 && lastW > 0.0) w = lastW * (1.0 + move + 0.5 * move * move / (1.0 + lastW));
    else w = x < -2.0 ? std::exp (x) : (x < 1.0 ? 0.5671433 + 0.3618963 * x + 0.07 * x * x : x - std::log (x));
    for (int pass = 0; pass < 4; ++pass)
    {
        const double r = x - w - std::log (w), a = 1.0 + w, b = 2.0 * a * (a + (2.0 / 3.0) * r);
        w *= 1.0 + r / a * (b - r) / (b - 2.0 * r);
        if (std::abs (r) < 3.0e-3) break;
    }
    return w;
}
} // namespace

int SmallNet::node (const std::string& name)
{
    if (name == "0") return -1;
    for (size_t i = 0; i < names_.size(); ++i) if (names_[i] == name) return (int) i;
    names_.push_back (name);
    return (int) names_.size() - 1;
}

int SmallNet::pot (const char* low, const char* wiper, const char* high, double ohms, circuit::Taper taper, double initial)
{
    const int l = node (low), w = node (wiper), h = node (high);
    pots_.push_back ({ l, w, h, ohms, taper, initial });
    return (int) pots_.size() - 1;
}

void SmallNet::diode (const char* anode, const char* cathode, const circuit::DiodeModel& m)
{
    const int a = node (anode), b = node (cathode);
    const double vt = m.n * circuit::kVt;
    ports_.push_back ({ a, b, m.is, vt, false, 0.0, 0.0, vt * std::log (vt / (1.4142 * m.is)) });
}

// Linear gain, 100 ohms at the output and two steep junctions at the rails that carry
// one ampere exactly at the rail: the model of the core.
void SmallNet::opamp (const char* plus, const char* minus, const char* out, const circuit::OpAmpModel& m)
{
    constexpr double is = 1.0e-14, vt = 0.02;
    const double drop = vt * std::log (1.0 / is);
    const int p = node (plus), n = node (minus), o = node (out), inner = node ("amp " + std::to_string (amps_.size()));
    amps_.push_back ({ p, n, inner, 1.0 / m.gain });
    parts_.push_back ({ inner, o, 0.01 });
    ports_.push_back ({ o, -1, is, vt, true, m.hi - drop, m.lo + drop, 0.0 });
}

bool SmallNet::prepare (double sampleRate)
{
    rate_ = sampleRate;
    size_ = (int) (names_.size() + sources_.size() + amps_.size());
    ready_ = (int) capacitors_.size() <= kStates && (int) sources_.size() <= kSources && (int) ports_.size() <= kPorts
          && (int) outputs_.size() <= kOutputs;
    if (! ready_) return false;
    states_ = (int) capacitors_.size(); numPorts_ = (int) ports_.size(); numOutputs_ = (int) outputs_.size();
    columns_ = states_ + (int) sources_.size();
    groups_ = (numPorts_ + numOutputs_ + states_ + 3) / 4;
    for (size_t s = 0; s < sources_.size(); ++s) { volts_[s] = sources_[s].volts; feed_[s] = sources_[s].input; }
    work_.assign ((size_t) size_ * (size_t) (size_ + kColumns), 0.0);

    // At rest no current flows into the capacitors; they hold the voltage they see.
    Reduced still;
    if (! reduce (still, true)) return ready_ = false;
    x_.fill (0.0); junctions_ = {};
    const auto cell = [&still] (size_t row, size_t column) { return still.cell[row / 4][column][row % 4]; };
    double open[kPorts] {}, i[kPorts] {};
    for (size_t p = 0; p < ports_.size(); ++p) for (size_t s = 0; s < sources_.size(); ++s) open[p] += cell (p, capacitors_.size() + s) * sources_[s].volts;
    if (! solvePorts (still, open, i)) return ready_ = false;
    restJunctions_ = junctions_;
    for (size_t k = 0; k < capacitors_.size(); ++k)
    {
        const size_t row = ports_.size() + outputs_.size() + k;
        double v = 0.0;
        for (size_t s = 0; s < sources_.size(); ++s) v += cell (row, capacitors_.size() + s) * sources_[s].volts;
        for (size_t p = 0; p < ports_.size(); ++p) v += cell (row, (size_t) columns_ + p) * i[p];
        rest_[k] = 2.0 * rate_ * capacitors_[k].farads * v;
    }
    for (auto& r : reduced_) r.ohms = -1.0;
    now_ = turns_ = 0; used_.fill (0);
    if (! reduce (reduced_[0], false)) return ready_ = false;
    stats_ = {}; turned_ = false;
    reset();
    return true;
}

void SmallNet::reset() noexcept { x_ = rest_; junctions_ = restJunctions_; y_.fill (0.0); }

void SmallNet::setPot (int id, double position) noexcept
{
    auto& p = pots_[(size_t) id];
    if (p.position == position) return;
    p.position = position;
    turned_ = true;                                          // several pots at once cost one calculation
}

// A JFET switch goes back and forth between two resistances, with one in between on the
// way. The last four answers are kept, so only the one in between is worked out again.
void SmallNet::setVariable (int id, double ohms) noexcept
{
    auto& v = variables_[(size_t) id];
    if (v.ohms == ohms) return;
    v.ohms = ohms;
    if (! ready_) return;
    int found = -1, oldest = 0;
    for (int k = 0; k < (int) reduced_.size(); ++k)
    {
        if (reduced_[(size_t) k].ohms == ohms && variables_.size() == 1) found = k;
        if (used_[(size_t) k] < used_[(size_t) oldest]) oldest = k;
    }
    now_ = found >= 0 ? found : oldest;
    used_[(size_t) now_] = ++turns_;
    if (found < 0) reduce (reduced_[(size_t) now_], false);
}

// Nodal analysis: node voltages, source currents and op-amp output currents as linear
// functions of the capacitors' past, the sources and the port currents.
bool SmallNet::reduce (Reduced& r, bool resting) noexcept
{
    const int n = size_, states = (int) capacitors_.size(), wide = n + columns_ + (int) ports_.size(), nodes = (int) names_.size();
    double* m = work_.data();
    std::fill (work_.begin(), work_.end(), 0.0);
    const auto at = [m, wide] (int row, int column) -> double& { return m[(size_t) (row * wide + column)]; };
    const auto conductance = [&] (int a, int b, double g)
    {
        if (a >= 0) at (a, a) += g;
        if (b >= 0) at (b, b) += g;
        if (a >= 0 && b >= 0) { at (a, b) -= g; at (b, a) -= g; }
    };
    for (int k = 0; k < nodes; ++k) at (k, k) += 1.0e-12;
    for (const auto& p : parts_) conductance (p.a, p.b, p.g);
    for (const auto& v : variables_) conductance (v.a, v.b, 1.0 / v.ohms);
    for (const auto& p : pots_)
    {
        const double share = circuit::taperFraction (p.taper, p.position);
        conductance (p.low, p.wiper, 1.0 / (p.ohms * share + 1.0)); conductance (p.wiper, p.high, 1.0 / (p.ohms * (1.0 - share) + 1.0));
    }
    for (size_t k = 0; k < capacitors_.size(); ++k)
    {
        const auto& c = capacitors_[k];
        if (! resting) conductance (c.a, c.b, 2.0 * rate_ * c.farads);
        if (c.a >= 0) at (c.a, n + (int) k) += 1.0;
        if (c.b >= 0) at (c.b, n + (int) k) -= 1.0;
    }
    int row = nodes;
    for (size_t s = 0; s < sources_.size(); ++s, ++row)
    {
        const auto& v = sources_[s];
        if (v.p >= 0) at (v.p, row) = at (row, v.p) = 1.0;
        if (v.n >= 0) at (v.n, row) = at (row, v.n) = -1.0;
        at (row, n + states + (int) s) = 1.0;
    }
    for (const auto& a : amps_)
    {
        if (a.plus >= 0) at (row, a.plus) += 1.0;
        if (a.minus >= 0) at (row, a.minus) -= 1.0;
        at (row, a.out) -= a.inverseGain;
        at (a.out, row) += 1.0;
        ++row;
    }
    for (size_t p = 0; p < ports_.size(); ++p)
    {
        if (ports_[p].a >= 0) at (ports_[p].a, n + columns_ + (int) p) -= 1.0;
        if (ports_[p].b >= 0) at (ports_[p].b, n + columns_ + (int) p) += 1.0;
    }

    for (int c = 0; c < n; ++c)
    {
        int best = c;
        for (int k = c + 1; k < n; ++k) if (std::abs (at (k, c)) > std::abs (at (best, c))) best = k;
        if (std::abs (at (best, c)) < 1.0e-18) return false;
        if (best != c) for (int k = c; k < wide; ++k) std::swap (at (c, k), at (best, k));
        const double pivot = 1.0 / at (c, c);
        for (int k = c; k < wide; ++k) at (c, k) *= pivot;
        for (int q = 0; q < n; ++q)
        {
            const double f = at (q, c);
            if (q == c || f == 0.0) continue;
            for (int k = c; k < wide; ++k) at (q, k) -= f * at (c, k);
        }
    }

    // What is needed of it: voltages between two nodes.
    const auto between = [&] (int a, int b, int column) { return (a >= 0 ? at (a, n + column) : 0.0) - (b >= 0 ? at (b, n + column) : 0.0); };
    for (int column = 0; column < columns_ + (int) ports_.size(); ++column)
    {
        int line = 0;
        const auto put = [&] (double v) { r.cell[line / 4][column][line % 4] = v; ++line; };
        for (const auto& p : ports_) put (between (p.a, p.b, column));
        for (const auto& o : outputs_) put (between (o.p, o.n, column));
        for (int k = 0; k < states; ++k)
        {
            const auto& c = capacitors_[(size_t) k];
            const double v = between (c.a, c.b, column);
            // The next past current is twice the conductance times the voltage, less the last one.
            put (resting ? v : 4.0 * rate_ * c.farads * v - (column == k ? 1.0 : 0.0));
        }
    }
    for (size_t p = 0; p < ports_.size(); ++p)
    {
        for (size_t q = 0; q < ports_.size(); ++q) r.back[p][q] = r.cell[0][(size_t) columns_ + q][p];
        r.scale[p] = std::log (-r.back[p][p] * ports_[p].is / ports_[p].vt);
    }
    r.ohms = variables_.empty() ? 0.0 : variables_[0].ohms;
    return true;
}

// Current of one junction behind `ohms` with `open` volts at its end.
double SmallNet::current (const Port& p, Junction& last, double open, double ohms, double scale) noexcept
{
    const auto solve = [&] (double volts) { const double x = volts / p.vt + scale; last.w = omega (x, last.x, last.w); last.x = x; return p.vt * last.w / ohms; };
    if (! p.rails) return solve (open + ohms * p.is) - p.is;
    if (open > p.high) return solve (open - p.high);
    if (open < p.low)  return -solve (p.low - open);
    return 0.0;                                              // less than the 10 fA at the knee
}

bool SmallNet::solvePorts (const Reduced& r, const double* open, double* i) noexcept
{
    const size_t count = ports_.size();
    if (count == 0) return true;
    if (count == 1) { i[0] = current (ports_[0], junctions_[0], open[0], -r.back[0][0], r.scale[0]); return true; }

    // Two junctions that load each other: Newton steps from where the last two answers
    // point, but not from above the knee, where the way back is long.
    double v[2];
    for (size_t p = 0; p < 2; ++p) v[p] = std::min (2.0 * junctions_[p].volts - junctions_[p].older, std::max (junctions_[p].volts, ports_[p].knee));
    const auto keep = [&] { for (size_t p = 0; p < 2; ++p) { junctions_[p].older = junctions_[p].volts; junctions_[p].volts = v[p]; } };
    const auto junction = [this] (size_t p, double volts, double& amps, double& slope)
    {
        const Port& d = ports_[p];
        const double e = d.is * std::exp (std::min (volts / d.vt, 60.0));
        amps = e - d.is; slope = e / d.vt + 1.0e-12;
    };
    double g[2];
    for (int pass = 0; pass < 60; ++pass)
    {
        for (size_t p = 0; p < 2; ++p) junction (p, v[p], i[p], g[p]);
        const double e0 = v[0] - open[0] - r.back[0][0] * i[0] - r.back[0][1] * i[1], e1 = v[1] - open[1] - r.back[1][0] * i[0] - r.back[1][1] * i[1];
        const double a = 1.0 - r.back[0][0] * g[0], b = -r.back[0][1] * g[1], c = -r.back[1][0] * g[0], d = 1.0 - r.back[1][1] * g[1], det = a * d - b * c;
        const double step[2] { (d * e0 - b * e1) / det, (a * e1 - c * e0) / det };
        ++stats_.iterations;
        // After a step this small what is left is its square over twice the thermal voltage.
        if (std::abs (step[0]) + std::abs (step[1]) < 1.0e-5)
        {
            for (size_t p = 0; p < 2; ++p) { v[p] -= step[p]; i[p] -= g[p] * step[p]; }
            keep();
            return true;
        }
        for (size_t p = 0; p < 2; ++p)
        {
            // Above the knee the exponential runs away: no more than two thermal voltages up at a time.
            const double next = v[p] - step[p];
            v[p] = next > ports_[p].knee ? std::min (next, std::max (v[p], ports_[p].knee) + 2.0 * ports_[p].vt) : next;
        }
    }
    keep();
    return false;
}

void SmallNet::processMulti (const double* in) noexcept
{
    if (! ready_) { y_.fill (0.0); return; }
    if (turned_)
    {
        turned_ = false;
        for (auto& r : reduced_) r.ohms = -1.0;
        reduce (reduced_[(size_t) now_], false);
    }
    ++stats_.samples;
    switch (groups_)
    {
        case 1:  step<1> (in); break;
        case 2:  step<2> (in); break;
        case 3:  step<3> (in); break;
        default: step<4> (in); break;
    }
    if (! std::isfinite (y_[0])) { ++stats_.nonFinite; reset(); }
}

// The rows go in fours, each in a register of its own.
template <int Groups>
void SmallNet::step (const double* in) noexcept
{
    const Reduced& r = reduced_[(size_t) now_];
    const auto& cell = r.cell;
    Four a, b, c, d;
    const auto add = [&] (int column, double by)
    {
        const auto v = Four::all (by);
        a.add (cell[0][column], v);
        if constexpr (Groups > 1) b.add (cell[1][column], v);
        if constexpr (Groups > 2) c.add (cell[2][column], v);
        if constexpr (Groups > 3) d.add (cell[3][column], v);
    };
    for (int k = 0; k < states_; ++k) add (k, x_[(size_t) k]);
    for (int s = 0; s < columns_ - states_; ++s) add (states_ + s, feed_[(size_t) s] < 0 ? volts_[(size_t) s] : in[feed_[(size_t) s]]);

    alignas (32) double sum[kRows];
    if (numPorts_ > 0)
    {
        double i[kPorts] {};
        a.store (sum);
        if (! solvePorts (r, sum, i)) ++stats_.failures;
        for (int p = 0; p < numPorts_; ++p) add (columns_ + p, i[p]);
    }
    a.store (sum);
    if constexpr (Groups > 1) b.store (sum + 4);
    if constexpr (Groups > 2) c.store (sum + 8);
    if constexpr (Groups > 3) d.store (sum + 12);
    const double* row = sum + numPorts_;
    for (int k = 0; k < numOutputs_; ++k) y_[(size_t) k] = *row++;
    for (int k = 0; k < states_; ++k) x_[(size_t) k] = *row++;
}
} // namespace mr::pitch
