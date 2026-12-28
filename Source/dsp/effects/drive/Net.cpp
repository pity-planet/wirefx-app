#include "Net.h"

#include "Four.h"
#include "Parts.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>

namespace mr::drive
{
namespace
{
using circuit::kVt;
constexpr double kGmin = 1.0e-12;                 // from every node to ground
constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kNothing = 1.0e-12;              // amperes: a device below this is left out
constexpr double kRailVt = 0.02;                  // how softly an op-amp meets its rail
constexpr double kSlewQuiet = 0.03;               // input pair counts as linear below this share of its range
constexpr double kPotEnd = 1.0;                   // ohms left at the end of a track
constexpr double kSharp = 1.2679491924311227;     // 3 - sqrt (3): twice this filter undoes the loss of a triangle over two steps
constexpr int kMostLost = 4;                      // samples in a row without a solution
constexpr int kMaxRows = 128, kMaxOn = 31, kMaxPorts = 64, kMaxColumns = 64, kMaxBranches = 64;

inline int pad (int n) noexcept { return (n + 3) & ~3; }

// Relative error below 6e-9; continued as a straight line above 50.
DRIVE_ALWAYS_INLINE double fastExp (double x) noexcept
{
    double extra = 1.0;
    if (x < -300.0) x = -300.0;
    if (x > 50.0) { extra = 1.0 + (x - 50.0); x = 50.0; }
    const double k = std::floor (fused (x, 1.4426950408889634, 0.5));
    const double r = fused (k, -1.42860682030941723212e-6, fused (k, -0.693145751953125, x)), r2 = r * r;
    const double low = fused (r2, fused (r, 1.0 / 6.0, 0.5), 1.0 + r), high = fused (r2, fused (r, 1.0 / 5040.0, 1.0 / 720.0), fused (r, 1.0 / 120.0, 1.0 / 24.0));
    const double p = fused (r2 * r2, high, low);
    return extra * p * std::bit_cast<double> ((uint64_t) ((int64_t) k + 1023) << 52);
}

// The same for four numbers at once.
DRIVE_ALWAYS_INLINE void fourExp (Four from, double* to) noexcept
{
   #if defined (__AVX2__)
    const __m256d top = _mm256_set1_pd (50.0), one = _mm256_set1_pd (1.0), given = _mm256_max_pd (from.v, _mm256_set1_pd (-300.0));
    const __m256d x = _mm256_min_pd (given, top), extra = _mm256_add_pd (one, _mm256_sub_pd (given, x));
    const __m256d k = _mm256_floor_pd (_mm256_fmadd_pd (x, _mm256_set1_pd (1.4426950408889634), _mm256_set1_pd (0.5)));
    const __m256d r = _mm256_fmadd_pd (k, _mm256_set1_pd (-1.42860682030941723212e-6), _mm256_fmadd_pd (k, _mm256_set1_pd (-0.693145751953125), x)), r2 = _mm256_mul_pd (r, r);
    const __m256d low = _mm256_fmadd_pd (r2, _mm256_fmadd_pd (r, _mm256_set1_pd (1.0 / 6.0), _mm256_set1_pd (0.5)), _mm256_add_pd (one, r));
    const __m256d high = _mm256_fmadd_pd (r2, _mm256_fmadd_pd (r, _mm256_set1_pd (1.0 / 5040.0), _mm256_set1_pd (1.0 / 720.0)), _mm256_fmadd_pd (r, _mm256_set1_pd (1.0 / 120.0), _mm256_set1_pd (1.0 / 24.0)));
    const __m256d p = _mm256_fmadd_pd (_mm256_mul_pd (r2, r2), high, low);
    const __m256i power = _mm256_slli_epi64 (_mm256_add_epi64 (_mm256_cvtepi32_epi64 (_mm256_cvtpd_epi32 (k)), _mm256_set1_epi64x (1023)), 52);
    _mm256_storeu_pd (to, _mm256_mul_pd (_mm256_mul_pd (extra, p), _mm256_castsi256_pd (power)));
   #else
    from.store (to);
    for (int i = 0; i < 4; ++i) to[i] = fastExp (to[i]);
   #endif
}

// rows = constant + columns * weights, `Vectors` times four rows. The columns go in turn to two
// sets of sums, which stay in registers: in one set each column would wait for the last one.
template <int Vectors>
DRIVE_ALWAYS_INLINE void sumColumnsOf (double* rows, const double* constant, const double* c, int stride, const double* weight, int columns) noexcept
{
    Four s[Vectors], t[Vectors];
    for (int k = 0; k < Vectors; ++k) { s[k] = Four::load (constant + 4 * k); t[k] = Four::all (0.0); }
    for (; columns >= 2; columns -= 2, c += 2 * stride, weight += 2)
    {
        const Four a = Four::all (weight[0]), b = Four::all (weight[1]);
        for (int k = 0; k < Vectors; ++k) { s[k] = s[k].plus (Four::load (c + 4 * k), a); t[k] = t[k].plus (Four::load (c + stride + 4 * k), b); }
    }
    if (columns > 0)
    {
        const Four a = Four::all (weight[0]);
        for (int k = 0; k < Vectors; ++k) s[k] = s[k].plus (Four::load (c + 4 * k), a);
    }
    for (int k = 0; k < Vectors; ++k) s[k].sum (t[k]).store (rows + 4 * k);
}

// The same for any number of rows. Rows and stride are multiples of four.
DRIVE_ALWAYS_INLINE void sumColumns (double* rows, const double* constant, const double* c, int stride, const double* weight, int columns) noexcept
{
    int left = stride / 4;
    for (; left > 5; left -= 4, rows += 16, constant += 16, c += 16) sumColumnsOf<4> (rows, constant, c, stride, weight, columns);
    switch (left)
    {
        case 5: sumColumnsOf<5> (rows, constant, c, stride, weight, columns); break;
        case 4: sumColumnsOf<4> (rows, constant, c, stride, weight, columns); break;
        case 3: sumColumnsOf<3> (rows, constant, c, stride, weight, columns); break;
        case 2: sumColumnsOf<2> (rows, constant, c, stride, weight, columns); break;
        case 1: sumColumnsOf<1> (rows, constant, c, stride, weight, columns); break;
        default: break;
    }
}

// Two diodes back to back. p: current and 1 / voltage of each.
inline void pair (const double* p, double v, double& current, double* slope) noexcept
{
    const double e = p[0] * fastExp (v * p[1]), f = p[2] * fastExp (-v * p[3]);
    current = e - f; slope[0] = e * p[1] + f * p[3];
}

// Square law of a FET between its two ends, seen from the gate. p: factor, threshold, lambda.
inline void channel (const double* p, double vgs, double vgd, double& current, double* slope) noexcept
{
    const double s = std::max (vgs - p[1], 0.0), g = std::max (vgd - p[1], 0.0);
    const double vds = vgs - vgd, sign = vds < 0.0 ? -1.0 : 1.0;
    const double q = p[0] * (s * s - g * g), m = 1.0 + p[2] * std::abs (vds), tilt = q * p[2] * sign;
    current = q * m;
    slope[0] = 2.0 * p[0] * s * m + tilt;
    slope[1] = -2.0 * p[0] * g * m - tilt;
}

// Natural logarithm of a normal, positive number; relative error below 3e-10.
DRIVE_ALWAYS_INLINE double fastLog (double x) noexcept
{
    const uint64_t bits = std::bit_cast<uint64_t> (x), offset = bits - 0x3FE6A09E667F3BCDull; // mantissa from 0.7071 to 1.4142
    const double k = (double) ((int64_t) offset >> 52), m = std::bit_cast<double> (bits - (offset & 0xFFF0000000000000ull));
    const double z = (m - 1.0) / (m + 1.0), z2 = z * z;
    const double p = fused (z2, fused (z2, fused (z2, fused (z2, fused (z2, 2.0 / 11.0, 2.0 / 9.0), 2.0 / 7.0), 2.0 / 5.0), 2.0 / 3.0), 2.0);
    return fused (z, p, k * 0.6931471805599453);
}

// log (1 + exp (a)) and its slope, from one exponential.
DRIVE_ALWAYS_INLINE void softplus (double a, double& value, double& slope) noexcept
{
    const double e = fastExp (-std::abs (a)), one = 1.0 + e;
    value = (e > 1.0e-4 ? fastLog (one) : e * (1.0 - 0.5 * e)) + std::max (a, 0.0);
    slope = (a > 0.0 ? 1.0 : e) / one;
}

inline double softplus (double a) noexcept { return a > 40.0 ? a : std::log1p (std::exp (a)); }

// Where a junction law bends fastest: beyond it steps go by current, not by voltage.
double criticalVoltage (double is, double vt) noexcept { return vt * std::log (vt / (std::sqrt (2.0) * is)); }

inline double limitJunction (double next, double old, double vt, double critical) noexcept
{
    if (next <= critical || std::abs (next - old) <= 2.0 * vt) return next;
    if (old > 0.0)
    {
        const double arg = 1.0 + (next - old) / vt;
        return arg > 0.0 ? old + vt * std::log (arg) : critical;
    }
    return vt * std::log (std::max (next / vt, 1.0e-12));
}

// 4.7k, 100n, 1M, 470
bool readValue (const std::string& text, double& value)
{
    size_t used = 0;
    try { value = std::stod (text, &used); } catch (...) { return false; }
    if (used == text.size()) return true;
    if (used + 1 != text.size()) return false;
    switch (text[used])
    {
        case 'p': value *= 1.0e-12; return true;
        case 'n': value *= 1.0e-9;  return true;
        case 'u': value *= 1.0e-6;  return true;
        case 'k': value *= 1.0e3;   return true;
        case 'M': value *= 1.0e6;   return true;
        default:  return false;
    }
}

// Share of the track between pin 1 and the wiper. S and W are the symmetric curves
// of the same makers: slow at both ends, half the resistance at the centre.
double trackShare (char taper, double position) noexcept
{
    using circuit::Taper; using circuit::taperFraction;
    const double x = std::clamp (position, 0.0, 1.0);
    switch (taper)
    {
        case 'A': return taperFraction (Taper::audio, x);
        case 'C': return taperFraction (Taper::reverseAudio, x);
        case 'S': case 'W': return x < 0.5 ? 0.5 * taperFraction (Taper::audio, 2.0 * x) : 1.0 - 0.5 * taperFraction (Taper::audio, 2.0 * (1.0 - x));
        default:  return x;
    }
}
} // namespace

// --- text --------------------------------------------------------------------------

int Net::node (const std::string& name)
{
    if (name == "0") return -1;
    const auto [it, fresh] = names_.try_emplace (name, (int) kind_.size());
    if (fresh) { kind_.push_back (free_); uses_.push_back (0); volts_.push_back (0.0); }
    ++uses_[(size_t) it->second];
    return it->second;
}

bool Net::fail (const std::string& why) { if (error_.empty()) error_ = why; return false; }

int Net::pot (const std::string& name) const
{
    for (size_t i = 0; i < pots_.size(); ++i) if (pots_[i].name == name) return (int) i;
    return -1;
}

int Net::selector (const std::string& name) const
{
    for (size_t i = 0; i < selectors_.size(); ++i) if (selectors_[i].name == name) return (int) i;
    return -1;
}

int Net::addPort (int a, int b, Limit limit)
{
    ports_.push_back ({ a, b, limit, -1 });
    return (int) ports_.size() - 1;
}

Net::Branch& Net::addBranch (Law law, std::vector<int> ports, std::vector<Inject> into, Condition when)
{
    Branch b;
    b.live.law = law;
    b.live.numPorts = (int) ports.size();
    for (size_t i = 0; i < ports.size(); ++i) { b.live.port[i] = ports[i]; b.live.lo[i] = -kInfinity; b.live.hi[i] = kInfinity; }
    b.into = std::move (into);
    b.offset = 0.0;
    b.when = when;
    branches_.push_back (std::move (b));
    return branches_.back();
}

// i = is exp (v / (n Vt)), and the constant -is on top.
void Net::addJunction (int a, int b, double is, double n, std::vector<Inject> into, Condition when)
{
    const double vt = n * kVt;
    auto& x = addBranch (Law::junction, { addPort (a, b, { Law::junction, 0.01 * vt, vt, criticalVoltage (is, vt), 0.0, 0.0 }) }, std::move (into), when);
    x.live.p[0] = is; x.live.p[1] = 1.0 / vt;
    x.live.hi[0] = vt * std::log (kNothing / is);
    x.offset = -is;
}

// Antiparallel diodes: the first conducts from a to b, the second back.
void Net::addPair (int a, int b, double is1, double n1, double is2, double n2, Condition when)
{
    const double v1 = n1 * kVt, v2 = n2 * kVt, vt = std::min (v1, v2);
    auto& x = addBranch (Law::pair, { addPort (a, b, { Law::pair, 0.01 * vt, vt, std::min (criticalVoltage (is1, v1), criticalVoltage (is2, v2)), 0.0, 0.0 }) }, { { a, -1.0 }, { b, 1.0 } }, when);
    x.live.p[0] = is1; x.live.p[1] = 1.0 / v1; x.live.p[2] = is2; x.live.p[3] = 1.0 / v2; x.live.p[4] = -x.live.p[3];
    x.live.hi[0] = -kInfinity;                    // never quiet
    x.live.diode = true;
    x.offset = is2 - is1;
}

// Ebers-Moll as two junctions, each of which also moves its share between the other
// terminals. With the collector junction blocked only one of them is an unknown.
void Net::addTransistor (int c, int b, int e, double is, double bf, double br, bool pnp, double leakage, Condition when)
{
    const double s = pnp ? -1.0 : 1.0;
    const auto junction = [&] (int far, double beta, int other)
    {
        addJunction (pnp ? far : b, pnp ? b : far, is, 1.0, { { other, -s }, { b, -s / beta }, { far, s * (1.0 + 1.0 / beta) } }, when);
    };
    junction (e, bf, c);
    junction (c, br, e);
    if (leakage > 0.0)
    {
        // Collector leakage of germanium: constant once the junction is reversed, gone when it conducts.
        auto& x = addBranch (Law::leak, { addPort (pnp ? c : b, pnp ? b : c, { Law::leak, 1.0e-3, kVt, kInfinity, 0.0, 0.0 }) }, { { b, -s }, { c, s } }, when);
        x.live.p[0] = leakage; x.live.p[1] = 1.0 / kVt;
        x.live.hi[0] = -14.0 * kVt;
        x.offset = -leakage;
    }
}

// Square law, the same seen from drain and source. Covers JFETs, MOSFETs and both
// halves of a CMOS inverter; the gate only senses.
void Net::addChannel (int d, int g, int s, double beta, double threshold, double lambda, Condition when)
{
    const bool p = beta < 0.0;                    // p-channel: all voltages and the current turned round
    const Limit limit { Law::channel, 5.0e-4, 0.0, kInfinity, 0.0, 0.0 };
    const auto sense = [&] (int terminal) { return p ? addPort (terminal, g, limit) : addPort (g, terminal, limit); };
    const double sign = p ? -1.0 : 1.0;
    const int gs = sense (s), gd = sense (d);
    auto& x = addBranch (Law::channel, { gs, gd }, { { d, -sign }, { s, sign } }, when);
    x.live.p[0] = std::abs (beta); x.live.p[1] = threshold; x.live.p[2] = lambda;
    x.live.hi[0] = x.live.hi[1] = threshold;
}

bool Net::readPart (const std::vector<std::string>& w, Condition when, bool whole)
{
    using parts::find;
    std::string kind = w[0];
    if (whole && (kind == "R>" || kind == "QB" || kind == "QC" || kind == "QN" || kind == "QL" || kind == "JB" || kind == "JL")) kind.pop_back();
    const auto need = [&] (size_t n) { return w.size() == n || fail ("wrong number of words at " + kind + " " + (w.size() > 1 ? w[1] : "")); };
    const auto unknown = [&] (const std::string& model) { return fail ("unknown part " + model); };
    double value = 0.0;

    if (kind == "IN")  { if (! need (2)) return false; input_ = node (w[1]); return true; }
    if (kind == "OUT") { if (! need (2)) return false; output_ = node (w[1]); return true; }
    if (kind == "V")
    {
        if (! need (5) || w[3] != "0") return fail ("a supply has to be against ground");
        if (! readValue (w[4], value)) return fail ("not a number: " + w[4]);
        const int n = node (w[2]);
        kind_[(size_t) n] = supply_; volts_[(size_t) n] = value;
        return true;
    }
    if (kind == "R" || kind == "C" || kind == "R>") // R>: the first node is so much stiffer that it may feel the current late
    {
        if (! need (5)) return false;
        if (! readValue (w[4], value) || value <= 0.0) return fail ("not a value: " + w[4]);
        const int a = node (w[2]), b = node (w[3]);
        if (kind == "C") reactive_.push_back ({ a, b, value, false, when, 0.0, -1 });
        else             resistors_.push_back ({ a, b, 1.0 / value, when, kind == "R>" });
        if (kind == "R>") late_.push_back ({ a, -1.0, (int) resistors_.size() - 1, -1, -1 });
        return true;
    }
    if (kind == "L")                              // a coil, without its resistance
    {
        if (! need (5)) return false;
        if (! readValue (w[4], value) || value <= 0.0) return fail ("not a value: " + w[4]);
        reactive_.push_back ({ node (w[2]), node (w[3]), value, true, when, 0.0, -1 });
        return true;
    }
    if (kind == "P")
    {
        if (! need (7)) return false;
        if (! readValue (w[5], value) || value <= 0.0) return fail ("not a value: " + w[5]);
        if (w[6].size() != 1 || w[6].find_first_of ("ABCSW") != 0) return fail ("unknown taper " + w[6]);
        const int low = node (w[2]), wiper = node (w[3]), high = node (w[4]);
        pots_.push_back ({ w[1], low, wiper, high, value, w[6][0], 0.5, when, { -1, -1 } });
        return true;
    }
    if (kind == "D" || kind == "Z")
    {
        if (! need (5)) return false;
        const auto* m = kind == "D" ? find (parts::kDiodes, w[4]) : find (parts::kZeners, w[4]);
        if (m == nullptr) return unknown (w[4]);
        const int a = node (w[2]), b = node (w[3]);
        if (kind == "Z") { addPair (a, b, m->is, m->n, m->is, m->n, when); return true; }
        for (int n : { a, b }) if (n >= 0) --uses_[(size_t) n]; // counted again in joinDiodes()
        diodes_.push_back ({ a, b, m->is, m->n, when });
        return true;
    }
    if (kind == "QL")                             // its tangent at the operating point; the collector junction stays blocked
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kBipolars, w[5]);
        if (m == nullptr || m->darlington) return unknown (w[5]);
        const int c = node (w[2]), b = node (w[3]), e = node (w[4]);
        const double s = m->pnp ? -1.0 : 1.0;
        addJunction (m->pnp ? e : b, m->pnp ? b : e, m->is, 1.0, { { c, -s }, { b, -s / m->bf }, { e, s * (1.0 + 1.0 / m->bf) } }, when);
        branches_.back().straight = true;
        return true;
    }
    // Transistors that never saturate: no collector junction, and the base current comes late.
    // QB: emitter follower on a supply. QC: on a filtered one, whose large capacitor may feel
    // the collector current late as well. QN: any other.
    if (kind == "QB" || kind == "QC" || kind == "QN")
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kBipolars, w[5]);
        if (m == nullptr || m->leakage > 0.0) return unknown (w[5]);
        const int c = node (w[2]), b = node (w[3]), e = node (w[4]);
        const bool supplied = c >= 0 && kind_[(size_t) c] == supply_;
        if (kind == "QB" && ! supplied) return fail ("QB needs its collector on a supply: " + w[1]);
        const double s = m->pnp ? -1.0 : 1.0;
        const auto stage = [&] (int base, int emitter, bool late)
        {
            std::vector<Inject> into { { emitter, s * (1.0 + 1.0 / m->bf) } };
            if (! late) into.push_back ({ base, -s / m->bf });
            if (kind == "QN") into.push_back ({ c, -s });
            addJunction (m->pnp ? emitter : base, m->pnp ? base : emitter, m->is, 1.0, std::move (into), when);
            if (late) late_.push_back ({ base, -s / m->bf, -1, (int) branches_.size() - 1, -1 });
            if (kind == "QC" && ! supplied) late_.push_back ({ c, -s, -1, (int) branches_.size() - 1, -1 });
        };
        if (! m->darlington) { stage (b, e, true); return true; }
        const int middle = node (w[1] + "_middle");
        resistors_.push_back ({ middle, e, 1.0 / parts::kDarlingtonLeak, when, false });
        stage (b, middle, true);
        stage (middle, e, false);
        return true;
    }
    if (kind == "Q")
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kBipolars, w[5]);
        if (m == nullptr) return unknown (w[5]);
        const int c = node (w[2]), b = node (w[3]), e = node (w[4]);
        if (m->darlington)
        {
            const int middle = node (w[1] + "_middle");
            resistors_.push_back ({ middle, e, 1.0 / parts::kDarlingtonLeak, when, false });
            addTransistor (c, b, middle, m->is, m->bf, m->br, m->pnp, 0.0, when);
            addTransistor (c, middle, e, m->is, m->bf, m->br, m->pnp, 0.0, when);
        }
        else addTransistor (c, b, e, m->is, m->bf, m->br, m->pnp, m->leakage, when);
        return true;
    }
    if (kind == "J" || kind == "JB" || kind == "JL") // JB: its gate never conducts; JL: its tangent besides
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kJfets, w[5]);
        if (m == nullptr) return unknown (w[5]);
        const int d = node (w[2]), g = node (w[3]), s = node (w[4]);
        addChannel (d, g, s, m->idss / (m->vp * m->vp), m->vp, m->lambda, when);
        branches_.back().straight = kind == "JL";
        if (kind == "J") for (int far : { s, d }) addJunction (g, far, 1.0e-14, 1.0, { { g, -1.0 }, { far, 1.0 } }, when);
        return true;
    }
    if (kind == "M")
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kMosfets, w[5]);
        if (m == nullptr) return unknown (w[5]);
        const int d = node (w[2]), g = node (w[3]), s = node (w[4]);
        addChannel (d, g, s, 0.5 * m->k, m->vt, m->lambda, when);
        addJunction (s, d, m->bodyIs, m->bodyN, { { s, -1.0 }, { d, 1.0 } }, when);
        return true;
    }
    if (kind == "I")
    {
        if (! need (7)) return false;
        const auto* m = find (parts::kInverters, w[6]);
        if (m == nullptr) return unknown (w[6]);
        const int in = node (w[2]), out = node (w[3]), vdd = node (w[4]), vss = node (w[5]);
        addChannel (out, in, vss, 0.5 * m->kn, m->vtn, m->lambda, when);
        addChannel (out, in, vdd, -0.5 * m->kp, m->vtp, m->lambda, when);
        return true;
    }
    if (kind == "T")
    {
        if (! need (6)) return false;
        const auto* m = find (parts::kTriodes, w[5]);
        if (m == nullptr) return unknown (w[5]);
        const int p = node (w[2]), g = node (w[3]), k = node (w[4]);
        const int gk = addPort (g, k, { Law::grid, 1.0e-4, 0.0, kInfinity, 0.0, 0.0 }), pk = addPort (p, k, { Law::plate, 1.0e-3, 0.0, kInfinity, 0.0, 0.0 });
        auto& plate = addBranch (Law::plate, { gk, pk }, { { p, -1.0 }, { k, 1.0 } }, when);
        plate.live.p[0] = 1.0 / m->mu; plate.live.p[1] = m->ex; plate.live.p[2] = 2.0 / m->kg1; plate.live.p[3] = m->kp; plate.live.p[4] = m->kvb;
        plate.live.hi[0] = -kInfinity;
        auto& grid = addBranch (Law::grid, { gk }, { { g, -1.0 }, { k, 1.0 } }, when);
        grid.live.p[0] = m->grid;
        grid.live.hi[0] = -1.5;
        return true;
    }
    if (kind == "U" || kind == "UF")              // UF: a follower inside a filter whose own small lag counts
    {
        if (! need (8)) return false;
        const auto* m = find (parts::kOpAmps, w[5]);
        if (m == nullptr) return unknown (w[5]);
        double hi = 0.0, lo = 0.0;
        if (! readValue (w[6], hi) || ! readValue (w[7], lo) || hi <= lo) return fail ("rails of " + w[1]);
        if (when.selector >= 0) return fail ("an op-amp cannot be switched: " + w[1]);
        const int plus = node (w[2]), minus = node (w[3]), out = node (w[4]);
        if (kind == "UF" && minus != out) return fail ("UF is a follower: " + w[1]);
        if (out < 0 || kind_[(size_t) out] != free_) return fail ("output of " + w[1] + " is driven twice");
        kind_[(size_t) out] = driven_;
        // Input pair, compensation capacitor and buffer. The capacitor's size is
        // free: it only sets the scale of the currents inside.
        constexpr double cc = 1.0e-9;
        const double gm = 2.0 * 3.14159265358979323846 * m->gbw * cc, most = m->slew * cc;
        opamps_.push_back ({ plus, minus, out, gm, gm / m->dcGain, cc, hi, lo, minus == out && kind == "U", 0.0, -1 });
        if (minus == out) return true;
        const double range = most / gm;
        auto& pair = addBranch (Law::slew, { addPort (plus, minus, { Law::slew, 0.01 * range, range, 0.0, 0.0, 0.0 }) }, { { out, 1.0 } }, when);
        pair.live.p[0] = most; pair.live.p[1] = 1.0 / range; pair.live.p[2] = gm;
        pair.live.lo[0] = -kSlewQuiet * range; pair.live.hi[0] = kSlewQuiet * range;
        auto& rails = addBranch (Law::rails, { addPort (out, -1, { Law::rails, 0.01 * kRailVt, kRailVt, criticalVoltage (most, kRailVt), hi, lo }) }, { { out, -1.0 } }, when);
        rails.live.p[0] = most; rails.live.p[1] = 1.0 / kRailVt; rails.live.p[2] = hi; rails.live.p[3] = lo;
        rails.live.lo[0] = lo + 14.0 * kRailVt; rails.live.hi[0] = hi - 14.0 * kRailVt;
        return true;
    }
    if (kind == "X")
    {
        if (! need (8)) return false;
        const auto* m = find (parts::kCoils, w[7]);
        if (m == nullptr) return unknown (w[7]);
        const int p1 = node (w[2]), tap = node (w[3]), p2 = node (w[4]), s1 = node (w[5]), s2 = node (w[6]), inside = node (w[1] + "_core");
        resistors_.push_back ({ s1, inside, 1.0 / m->rSecondary, when, false });
        reactive_.push_back ({ inside, s2, m->lSecondary, true, when, 0.0, -1 });
        coils_.push_back ({ p1, tap, p2, inside, s2, m->ratioHalf, m->rHalf });
        return true;
    }
    return fail ("unknown kind of part: " + kind);
}

bool Net::readLine (const std::string& line, bool whole)
{
    std::istringstream in (line);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back (w);
    if (words.empty()) return true;

    Condition when;
    if (words[0].front() == '[')                  // [name=choice] or [name=one|other]
    {
        const std::string c = words[0];
        const size_t equals = c.find ('=');
        if (equals == std::string::npos || c.back() != ']') return fail ("cannot read " + c);
        when.selector = selector (c.substr (1, equals - 1));
        if (when.selector < 0) return fail ("no such selector: " + c);
        const auto& choices = selectors_[(size_t) when.selector].choices;
        std::istringstream list (c.substr (equals + 1, c.size() - equals - 2));
        for (std::string name; std::getline (list, name, '|');)
        {
            const auto it = std::find (choices.begin(), choices.end(), name);
            if (it == choices.end()) return fail ("no such choice: " + c);
            when.choices |= 1u << (it - choices.begin());
        }
        words.erase (words.begin());
        if (words.empty()) return fail ("nothing after " + c);
    }
    return readPart (words, when, whole);
}

// Diodes in series share one current and antiparallel ones one voltage: both become
// a single device, which is exact.
void Net::joinDiodes()
{
    const auto same = [] (const Condition& a, const Condition& b) { return a.selector == b.selector && a.choices == b.choices; };
    const auto apart = [] (const Condition& a, const Condition& b) { return a.selector >= 0 && a.selector == b.selector && (a.choices & b.choices) == 0; };

    for (bool again = true; again;)
    {
        again = false;
        for (size_t i = 0; i < diodes_.size() && ! again; ++i) for (size_t j = 0; j < diodes_.size() && ! again; ++j)
        {
            const int middle = diodes_[i].b;
            if (i == j || middle < 0 || diodes_[j].a != middle || uses_[(size_t) middle] != 0 || diodes_[i].is != diodes_[j].is || ! same (diodes_[i].when, diodes_[j].when)) continue;
            bool alone = true;
            for (size_t k = 0; k < diodes_.size(); ++k)
                if (k != i && k != j && (diodes_[k].a == middle || diodes_[k].b == middle)) alone = alone && apart (diodes_[k].when, diodes_[i].when);
            if (! alone) continue;
            diodes_[i].b = diodes_[j].b;
            diodes_[i].n += diodes_[j].n;
            diodes_.erase (diodes_.begin() + (std::ptrdiff_t) j);
            again = true;
        }
    }
    std::vector<bool> done (diodes_.size(), false);
    for (size_t i = 0; i < diodes_.size(); ++i)
    {
        if (done[i]) continue;
        const auto& d = diodes_[i];
        for (int n : { d.a, d.b }) if (n >= 0) ++uses_[(size_t) n];
        size_t j = i + 1;
        while (j < diodes_.size() && (done[j] || diodes_[j].a != d.b || diodes_[j].b != d.a || ! same (diodes_[j].when, d.when))) ++j;
        if (j < diodes_.size()) { done[j] = true; addPair (d.a, d.b, d.is, d.n, diodes_[j].is, diodes_[j].n, d.when); }
        else { addJunction (d.a, d.b, d.is, d.n, { { d.a, -1.0 }, { d.b, 1.0 } }, d.when); branches_.back().live.diode = true; }
    }
}

bool Net::compile (const std::string& text, const std::vector<Selector>& selectors, bool whole)
{
    const double bend = bend_;
    const int parts = parts_;
    std::vector<std::string> observed = std::move (observed_);
    *this = Net();
    observed_ = std::move (observed);
    bend_ = bend;
    parts_ = parts;
    selectors_ = selectors;
    choice_.assign (selectors.size(), 0);
    std::string line;
    bool comment = false;
    for (char c : text + "\n")
    {
        if (c == '\n') comment = false; else if (c == '#') comment = true;
        if (comment) continue;
        if (c != '\n' && c != ';') { line += c; continue; }
        if (! readLine (line, whole)) { error_ += " in: " + line; return false; }
        line.clear();
    }
    if (input_ < 0 || output_ < 0) return fail ("IN or OUT is missing");
    kind_[(size_t) input_] = inputNode_;
    joinDiodes();
    return cut();
}

// Whether a device's current moves the voltage of a node. What flows into the output
// of an op-amp is swallowed by it; only the op-amp's own parts work behind its buffer.
bool Net::drives (const Branch& b, int n) const noexcept
{
    if (n < 0) return false;
    const int kind = kind_[(size_t) n];
    return kind == free_ || (kind == driven_ && (b.live.law == Law::slew || b.live.law == Law::rails));
}

// --- pieces --------------------------------------------------------------------------

int Net::root (int n) noexcept { while (parent_[(size_t) n] != n) n = parent_[(size_t) n] = parent_[(size_t) parent_[(size_t) n]]; return n; }

// Nodes joined by a part that carries current belong together. An op-amp's output
// depends on its inputs but not the other way round. What depends on each other in a
// ring becomes one piece; the pieces come out in the order in which they are solved.
bool Net::cut()
{
    const size_t count = kind_.size();
    parent_.resize (count);
    for (size_t i = 0; i < count; ++i) parent_[i] = (int) i;

    const auto isFree = [&] (int n) { return n >= 0 && kind_[(size_t) n] == free_; };
    const auto solved = [&] (int n) { return n >= 0 && (kind_[(size_t) n] == free_ || kind_[(size_t) n] == driven_); };
    const auto join = [&] (int a, int b) { if (isFree (a) && isFree (b)) parent_[(size_t) root (a)] = root (b); };

    // The current through a cut would be the difference of two means that belong to different moments.
    if (bend_ > 0.0) for (const auto& r : resistors_) if (r.oneWay) return fail ("fineSteps() and R> do not go together");
    for (const auto& r : resistors_) if (! r.oneWay) join (r.a, r.b);
    for (const auto& c : reactive_)  join (c.a, c.b);
    for (const auto& p : pots_)      { join (p.low, p.wiper); join (p.wiper, p.high); }
    for (const auto& c : coils_)     { join (c.p1, c.tap); join (c.tap, c.p2); join (c.p2, c.s1); join (c.s1, c.s2); join (c.p1, c.s1); }

    std::vector<std::vector<int>> needs (count);
    const auto depend = [&] (int who, int what) { if (solved (who) && solved (what) && root (who) != root (what)) needs[(size_t) root (who)].push_back (root (what)); };
    const auto touch = [&] (int a, int b) { if (isFree (a)) depend (a, b); if (isFree (b)) depend (b, a); };
    for (const auto& r : resistors_) if (r.oneWay) { if (! isFree (r.b)) return fail ("nothing to cut behind an R>"); depend (r.b, r.a); } else touch (r.a, r.b);
    for (const auto& c : reactive_)  touch (c.a, c.b);
    for (const auto& p : pots_)      { touch (p.low, p.wiper); touch (p.wiper, p.high); }
    for (const auto& c : coils_)     { const int all[] { c.p1, c.tap, c.p2, c.s1, c.s2 }; for (int a : all) for (int b : all) touch (a, b); }
    for (const auto& u : opamps_)    { depend (u.out, u.plus); if (! u.follower) depend (u.out, u.minus); }
    for (const auto& b : branches_)               // what a device feeds has to lie in one piece
        for (const auto& i : b.into) for (const auto& j : b.into) if (drives (b, i.node) && drives (b, j.node)) depend (i.node, j.node);
    for (const auto& b : branches_)
        for (const auto& i : b.into)
            for (int k = 0; k < b.live.numPorts && drives (b, i.node); ++k) { const auto& p = ports_[(size_t) b.live.port[k]]; depend (i.node, p.a); depend (i.node, p.b); }

    // Rings by depth-first search; each comes out after everything it needs.
    std::vector<int> index (count, -1), low (count, 0), stack, ringOf (count, -1);
    std::vector<bool> onStack (count, false);
    struct Frame { int node; size_t next; };
    int counter = 0, rings = 0;
    if (! solved (output_)) return fail ("the output is a supply or the input");
    std::vector<Frame> frames { { root (output_), 0 } };
    index[(size_t) frames[0].node] = low[(size_t) frames[0].node] = counter++;
    stack.push_back (frames[0].node); onStack[(size_t) frames[0].node] = true;
    while (! frames.empty())
    {
        const auto n = (size_t) frames.back().node;
        if (frames.back().next < needs[n].size())
        {
            const auto m = (size_t) needs[n][frames.back().next++];
            if (index[m] < 0)
            {
                index[m] = low[m] = counter++;
                stack.push_back ((int) m); onStack[m] = true;
                frames.push_back ({ (int) m, 0 });
            }
            else if (onStack[m]) low[n] = std::min (low[n], index[m]);
            continue;
        }
        if (low[n] == index[n])
        {
            for (int m = -1; m != (int) n;) { m = stack.back(); stack.pop_back(); onStack[(size_t) m] = false; ringOf[(size_t) m] = rings; }
            ++rings;
        }
        frames.pop_back();
        if (! frames.empty()) { const auto above = (size_t) frames.back().node; low[above] = std::min (low[above], low[n]); }
    }

    // A piece costs time by itself, however small it is: join a linear one with a
    // neighbour where the larger matrix is the smaller evil.
    if (! arrange (ringOf)) return false;
    double best = cost();
    for (bool again = true; again;)
    {
        again = false;
        const int n = (int) pieces_.size();
        for (int i = 0; i < n && ! again; ++i) for (int j = 0; j < n && ! again; ++j)
        {
            if (i == j || pieces_[(size_t) i].clip >= 0 || pieces_[(size_t) j].clip >= 0 || (pieces_[(size_t) i].branches.size() > 0 && pieces_[(size_t) j].branches.size() > 0)) continue;
            std::vector<int> joined = ringOf;
            for (auto& r : joined) if (r == i) r = j;
            if (! sortRings (joined, needs)) continue;
            if (! arrange (joined)) { error_.clear(); continue; } // only this attempt was too large
            if (const double c = cost(); c < best - 1.0) { best = c; ringOf = joined; again = true; }
        }
    }
    return arrange (ringOf);
}

// Numbers the rings in an order in which each finds what it needs already solved.
// False when there is none, because two rings need each other.
bool Net::sortRings (std::vector<int>& ringOf, const std::vector<std::vector<int>>& needs) const
{
    const int most = 1 + *std::max_element (ringOf.begin(), ringOf.end());
    std::vector<int> place ((size_t) most, -1);
    std::vector<bool> used ((size_t) most, false);
    for (int r : ringOf) if (r >= 0) used[(size_t) r] = true;
    int next = 0;
    for (bool moved = true; moved;)
    {
        moved = false;
        for (int r = 0; r < most; ++r)
        {
            if (! used[(size_t) r] || place[(size_t) r] >= 0) continue;
            bool ready = true;
            for (size_t n = 0; n < ringOf.size() && ready; ++n)
                if (ringOf[n] == r) for (int m : needs[n]) ready = ready && (ringOf[(size_t) m] == r || place[(size_t) ringOf[(size_t) m]] >= 0);
            if (ready) { place[(size_t) r] = next++; moved = true; }
        }
    }
    for (int r = 0; r < most; ++r) if (used[(size_t) r] && place[(size_t) r] < 0) return false;
    for (auto& r : ringOf) if (r >= 0) r = place[(size_t) r];
    return true;
}

// Measured roughly, in clock ticks: what a piece takes before it does anything, and
// what every column costs per four rows.
double Net::cost() const noexcept
{
    double sum = 0.0;
    for (const auto& p : pieces_)
        sum += p.clip >= 0 ? 15.0 : (p.live.empty() ? 40.0 : 60.0) + 0.25 * p.stride * (1.0 + p.states + (double) p.outer.size() + 0.7 * (double) p.branches.size());
    return sum;
}

// Hands nodes and parts to the pieces and lays out their matrices.
bool Net::arrange (const std::vector<int>& ringOf)
{
    const size_t count = kind_.size();
    const auto isFree = [&] (int n) { return n >= 0 && kind_[(size_t) n] == free_; };
    const auto solved = [&] (int n) { return n >= 0 && (kind_[(size_t) n] == free_ || kind_[(size_t) n] == driven_); };
    pieceOf_.assign (count, -1);
    localOf_.assign (count, -1);
    for (auto& l : late_) l.slot = -1;
    int rings = 0;
    for (int r : ringOf) rings = std::max (rings, r + 1);
    pieces_.assign ((size_t) rings, {});
    for (size_t n = 0; n < count; ++n)
    {
        if (! solved ((int) n) || uses_[n] == 0) continue;
        const int ring = ringOf[(size_t) root ((int) n)];
        if (ring < 0) continue;                   // the output does not depend on it
        pieceOf_[n] = ring;
        localOf_[n] = (int) pieces_[(size_t) ring].nodes.size();
        pieces_[(size_t) ring].nodes.push_back ((int) n);
    }

    const auto owner = [&] (int a, int b) { return isFree (a) && pieceOf_[(size_t) a] >= 0 ? pieceOf_[(size_t) a] : (isFree (b) ? pieceOf_[(size_t) b] : -1); };
    for (size_t i = 0; i < resistors_.size(); ++i)
    {
        const auto& r = resistors_[i];
        if (const int p = r.oneWay ? pieceOf_[(size_t) r.b] : owner (r.a, r.b); p >= 0) pieces_[(size_t) p].resistors.push_back ((int) i);
    }
    for (size_t i = 0; i < reactive_.size(); ++i)  if (const int p = owner (reactive_[i].a, reactive_[i].b); p >= 0)   pieces_[(size_t) p].reactive.push_back ((int) i);
    for (size_t i = 0; i < pots_.size(); ++i)       // with an op-amp at the wiper the halves part ways
    {
        auto& q = pots_[i];
        q.piece[0] = q.low == q.wiper ? -1 : owner (q.low, q.wiper);
        q.piece[1] = q.wiper == q.high ? -1 : owner (q.wiper, q.high);
        for (int half : { 0, 1 }) if (q.piece[half] >= 0) pieces_[(size_t) q.piece[half]].tracks.push_back (2 * (int) i + half);
    }
    for (size_t i = 0; i < opamps_.size(); ++i) if (const int p = pieceOf_[(size_t) opamps_[i].out]; p >= 0) pieces_[(size_t) p].opamps.push_back ((int) i);
    for (size_t i = 0; i < coils_.size(); ++i)  if (const int p = owner (coils_[i].s1, coils_[i].p1); p >= 0) pieces_[(size_t) p].coils.push_back ((int) i);
    for (size_t i = 0; i < branches_.size(); ++i)
    {
        int p = -1;
        for (const auto& into : branches_[i].into)
        {
            if (! drives (branches_[i], into.node)) continue;
            const int q = pieceOf_[(size_t) into.node];
            if (p >= 0 && q != p) return fail ("a device lies in two pieces");
            p = q;
        }
        if (p < 0) continue;
        pieces_[(size_t) p].branches.push_back ((int) i);
        for (int k = 0; k < branches_[i].live.numPorts; ++k)
        {
            auto& list = pieces_[(size_t) p].ports;
            const int port = branches_[i].live.port[k];
            if (std::find (list.begin(), list.end(), port) == list.end()) list.push_back (port);
        }
    }

    // Which voltages cross from one piece to another.
    for (size_t i = 0; i < pieces_.size(); ++i)
    {
        auto& p = pieces_[i];
        const auto want = [&] (int n)
        {
            if (n < 0 || kind_[(size_t) n] == supply_ || (solved (n) && pieceOf_[(size_t) n] == (int) i)) return;
            if (std::find (p.outer.begin(), p.outer.end(), n) == p.outer.end()) p.outer.push_back (n);
        };
        if (p.nodes.size() == 1 && p.opamps.size() == 1 && opamps_[(size_t) p.opamps[0]].follower) p.clip = p.opamps[0];
        for (int r : p.resistors) { want (resistors_[(size_t) r].a); want (resistors_[(size_t) r].b); }
        for (int c : p.reactive)  { want (reactive_[(size_t) c].a); want (reactive_[(size_t) c].b); }
        for (int t : p.tracks)    { const auto& q = pots_[(size_t) t / 2]; want (q.wiper); want (t % 2 == 0 ? q.low : q.high); }
        for (int u : p.opamps)    { want (opamps_[(size_t) u].plus); want (opamps_[(size_t) u].minus); }
        for (int c : p.coils)     { const auto& x = coils_[(size_t) c]; for (int n : { x.p1, x.tap, x.p2, x.s1, x.s2 }) want (n); }
        for (int q : p.ports)     { want (ports_[(size_t) q].a); want (ports_[(size_t) q].b); }
    }
    int slots = (int) count;
    for (auto& l : late_)
    {
        if (! isFree (l.target) || pieceOf_[(size_t) l.target] < 0) continue;
        if (l.branch >= 0)
        {
            // Which piece has the device, and as which one of its own?
            for (auto& p : pieces_) for (size_t j = 0; j < p.branches.size(); ++j) if (p.branches[j] == l.branch) { l.slot = slots; p.late.push_back ({ (int) j, slots }); }
        }
        else if (pieceOf_[(size_t) resistors_[(size_t) l.resistor].b] >= 0) l.slot = slots;
        if (l.slot < 0) continue;                 // it flows where the output does not look
        pieces_[(size_t) pieceOf_[(size_t) l.target]].outer.push_back (l.slot);
        ++slots;
    }
    slots_ = slots;
    const auto keep = [&] (int n)
    {
        if (n < 0 || n >= (int) count || kind_[(size_t) n] == inputNode_ || kind_[(size_t) n] == supply_) return;
        auto& list = pieces_[(size_t) pieceOf_[(size_t) n]].outputs;
        if (std::find (list.begin(), list.end(), n) == list.end()) list.push_back (n);
    };
    for (size_t i = 0; i < pieces_.size(); ++i) for (int n : pieces_[i].outer) keep (n);
    for (const auto& l : late_) if (l.slot >= 0 && l.resistor >= 0) { keep (resistors_[(size_t) l.resistor].a); keep (resistors_[(size_t) l.resistor].b); }
    keep (output_);
    for (const auto& name : observed_) if (const auto it = names_.find (name); it != names_.end() && pieceOf_[(size_t) it->second] >= 0) keep (it->second);

    // Sizes, and where each piece keeps its part of the State.
    int x = 0, v = 0, on = 0, near = 0, path = 0, outer = 0;
    size_t largest = 0;
    for (auto& p : pieces_)
    {
        p.size = (int) p.nodes.size() + 2 * (int) p.coils.size();
        int at = 0;
        for (int c : p.reactive) reactive_[(size_t) c].at = at++;
        for (int u : p.opamps) if (! opamps_[(size_t) u].follower) opamps_[(size_t) u].at = at++;
        p.states = at;
        for (size_t i = 0; i < p.ports.size(); ++i) { ports_[(size_t) p.ports[i]].at = (int) i; p.limits.push_back (ports_[(size_t) p.ports[i]].limit); }
        for (int b : p.branches)
        {
            Live live = branches_[(size_t) b].live;
            for (int k = 0; k < live.numPorts; ++k) live.port[k] = ports_[(size_t) live.port[k]].at;
            p.live.push_back (live);
        }
        p.stateRow = (int) p.ports.size();
        p.outputRow = p.stateRow + p.states;
        p.stride = pad (p.outputRow + (int) p.outputs.size());
        if (p.stride > kMaxRows || (int) p.ports.size() > kMaxPorts || p.states + (int) p.outer.size() > kMaxColumns || (int) p.branches.size() > kMaxBranches) return fail ("a piece is too large");
        p.columns.assign ((size_t) p.stride * (size_t) (p.states + (int) p.outer.size()), 0.0);
        p.currents.assign ((size_t) p.stride * p.branches.size(), 0.0);
        p.weight.assign (p.branches.size(), 0.0);
        p.constant.assign ((size_t) p.stride, 0.0);
        p.xAt = x; p.vAt = v; p.onAt = on;
        x += p.states; v += pad ((int) p.ports.size()); on += (int) p.branches.size();
        p.pathAt = path;
        path += 3 + 4 * (int) p.outputs.size();
        p.nearAt = near;
        near += 2 * (int) p.branches.size() * pad ((int) p.branches.size());
        p.listAt = p.onAt;
        p.outerAt = outer;
        outer += (int) p.outer.size();
        p.change.assign ((size_t) p.states, {});
        p.index = (int) (&p - pieces_.data());
        largest = std::max (largest, (size_t) p.size * (size_t) (p.size + p.states + (int) p.outer.size() + (int) p.branches.size() + 1));
    }
    work_.assign (largest, 0.0);
    // The small steps have matrices and lists of their own; everything else is shared.
    small_.clear();
    if (bend_ > 0.0)
    {
        small_ = pieces_;
        for (auto& p : small_) { p.index += (int) pieces_.size(); p.nearAt += near; p.listAt += on; }
    }
    return true;
}

std::string Net::describe() const
{
    std::ostringstream s;
    for (const auto& p : pieces_)
    {
        s << (p.clip >= 0 ? "buffer:" : "piece:");
        for (int n : p.nodes) for (const auto& [name, i] : names_) if (i == n) s << ' ' << name;
        s << " | " << p.states << " states, " << p.branches.size() << " devices, " << p.ports.size() << " ports, " << p.outer.size() << " in\n";
    }
    return s.str();
}

bool Net::enabled (const Condition& c) const noexcept { return c.selector < 0 || ((c.choices >> choice_[(size_t) c.selector]) & 1u) != 0; }

Net::Ref Net::refer (int piece, int n) const noexcept
{
    Ref r;
    if (n < 0) return r;
    if (kind_[(size_t) n] == supply_) { r.volts = volts_[(size_t) n]; return r; }
    if (kind_[(size_t) n] != inputNode_ && pieceOf_[(size_t) n] == piece) { r.local = localOf_[(size_t) n]; return r; }
    r.outer = outerIndex (piece, n);
    return r;
}

int Net::outerIndex (int piece, int n) const noexcept
{
    const auto& outer = pieces_[(size_t) piece].outer;
    for (size_t i = 0; i < outer.size(); ++i) if (outer[i] == n) return (int) i;
    return -1;
}

// Writes down the nodal equations of one piece for the present controls and solves
// them for everything the inner loop needs. With `dc` the capacitors are open, the
// coils shorted, and only the device voltages are filled in.
// `small` does it for the small steps.
bool Net::build (int index, bool dc, bool small) noexcept
{
    Piece& p = (small ? small_ : pieces_)[(size_t) index];
    const double fs = small ? fs_ * parts_ : fs_;
    if (p.clip >= 0) return true;
    ++p.version;
    const int n = p.size, nx = p.states, nu = (int) p.outer.size(), nb = (int) p.branches.size(), width = n + nx + nu + nb + 1;
    const int colX = n, colU = n + nx, colB = colU + nu, colC = colB + nb;
    std::fill (work_.begin(), work_.begin() + (std::ptrdiff_t) n * width, 0.0);
    const auto at = [&] (int row, int col) -> double& { return work_[(size_t) row * (size_t) width + (size_t) col]; };
    const auto carries = [&] (const Ref& r) { return r.local >= 0 && r.local < (int) p.nodes.size() && kind_[(size_t) p.nodes[(size_t) r.local]] == free_; };
    // Adds `g` times a voltage to the left side of a node's equation.
    const auto takes = [&] (int row, const Ref& r, double g)
    {
        if (r.local >= 0) at (row, r.local) += g; else if (r.outer >= 0) at (row, colU + r.outer) -= g; else at (row, colC) -= g * r.volts;
    };
    const auto conductance = [&] (int a, int b, double g, bool oneWay = false)
    {
        const Ref ra = refer (index, a), rb = refer (index, b);
        if (! oneWay && carries (ra)) { takes (ra.local, ra, g); takes (ra.local, rb, -g); }
        if (carries (rb)) { takes (rb.local, rb, g); takes (rb.local, ra, -g); }
    };

    for (size_t i = 0; i < p.nodes.size(); ++i) if (kind_[(size_t) p.nodes[i]] == free_) at ((int) i, (int) i) += kGmin;
    for (int i : p.resistors) { const auto& r = resistors_[(size_t) i]; if (enabled (r.when)) conductance (r.a, r.b, r.g, r.oneWay); }
    for (const auto& l : late_)
        if (l.slot >= 0 && pieceOf_[(size_t) l.target] == index) at (localOf_[(size_t) l.target], colU + outerIndex (index, l.slot)) += l.share;
    for (int t : p.tracks)
    {
        const auto& q = pots_[(size_t) t / 2];
        if (! enabled (q.when)) continue;
        const double f = trackShare (q.taper, q.position);
        if (t % 2 == 0) conductance (q.low, q.wiper, 1.0 / (q.ohms * f + kPotEnd));
        else            conductance (q.wiper, q.high, 1.0 / (q.ohms * (1.0 - f) + kPotEnd));
    }
    // Trapezoidal rule, which bends the frequency axis: 2 fs, turned a little so that
    // 7 kHz stays where it is.
    const double bend = 3.14159265358979323846 * std::min (7000.0, 0.2 * fs), rate = 2.0 * bend / std::tan (bend / fs);
    for (int i : p.reactive)
    {
        auto& c = reactive_[(size_t) i];
        const bool here = enabled (c.when);
        // A coil at rest is nearly a wire. 1 mohm is what the 5.3 H transformer has always had, and it keeps its bits; behind a stage that
        // draws 70 mA that would leave 70 uV over, which die away for a quarter of a second after every start: 10 uohm for the smaller ones.
        if (dc) c.g = here && c.coil ? (c.value < 5.0 ? 1.0e5 : 1.0e3) : 0.0;
        else    c.g = ! here ? 0.0 : (c.coil ? 1.0 / (rate * c.value) : rate * c.value);
        conductance (c.a, c.b, c.g);
        if (dc) continue;
        const Ref ra = refer (index, c.a), rb = refer (index, c.b);
        if (carries (ra)) at (ra.local, colX + c.at) += 1.0;
        if (carries (rb)) at (rb.local, colX + c.at) -= 1.0;
    }
    // The compensation capacitor of an op-amp is integrated with a little loss: its
    // pole lies far above the band and would otherwise ring at half the rate.
    constexpr double keep = 0.85;
    for (int i : p.opamps)
    {
        auto& u = opamps_[(size_t) i];
        const Ref out = refer (index, u.out), plus = refer (index, u.plus), minus = refer (index, u.minus);
        const int row = out.local;
        if (u.follower) { at (row, row) += 1.0; takes (row, plus, -1.0); continue; }
        u.gc = dc ? 0.0 : u.cc * fs * (1.0 + keep);
        at (row, row) += u.gc + u.g0;
        takes (row, plus, -u.gm);
        takes (row, minus, u.gm);
        if (! dc) at (row, colX + u.at) += 1.0;
    }
    for (size_t i = 0; i < p.coils.size(); ++i)
    {
        const auto& c = coils_[(size_t) p.coils[i]];
        const int first = (int) p.nodes.size() + 2 * (int) i;
        const Ref p1 = refer (index, c.p1), tap = refer (index, c.tap), p2 = refer (index, c.p2), s1 = refer (index, c.s1), s2 = refer (index, c.s2);
        const auto flows = [&] (const Ref& r, int current, double share) { if (carries (r)) at (r.local, current) += share; };
        const auto half = [&] (const Ref& from, const Ref& to, int current)
        {
            flows (from, current, 1.0); flows (to, current, -1.0);
            flows (s1, current, -c.ratio); flows (s2, current, c.ratio);
            takes (current, from, 1.0); takes (current, to, -1.0);
            takes (current, s1, -c.ratio); takes (current, s2, c.ratio);
            at (current, current) -= c.winding;
        };
        half (p1, tap, first); half (tap, p2, first + 1);
    }
    for (int j = 0; j < nb; ++j)
    {
        const auto& b = branches_[(size_t) p.branches[(size_t) j]];
        const bool here = enabled (b.when);
        p.live[(size_t) j].enabled = here && (dc || ! b.straight);
        if (! here) continue;
        if (b.straight && ! dc)
        {
            double rest = b.current + b.offset;
            for (int k = 0; k < b.live.numPorts; ++k) rest -= b.slope[k] * b.at[k];
            for (const auto& i : b.into)
            {
                if (! drives (b, i.node)) continue;
                const int row = refer (index, i.node).local;
                at (row, colC) += i.share * rest;
                for (int k = 0; k < b.live.numPorts; ++k)
                {
                    const auto& q = ports_[(size_t) b.live.port[k]];
                    takes (row, refer (index, q.a), -i.share * b.slope[k]);
                    takes (row, refer (index, q.b), i.share * b.slope[k]);
                }
            }
            continue;
        }
        for (const auto& i : b.into)
        {
            if (! drives (b, i.node)) continue;
            const Ref r = refer (index, i.node);
            at (r.local, colB + j) += i.share;
            at (r.local, colC) += i.share * b.offset;
        }
    }

    p.clipper = -1;
    int able = 0;
    for (int j = 0; j < nb; ++j)
    {
        const Live& d = p.live[(size_t) j];
        if (! d.enabled) continue;
        p.clipper = ++able == 1 && d.diode ? j : -1;
    }

    // Gauss-Jordan with partial pivoting: the right-hand block becomes the solution.
    for (int c = 0; c < n; ++c)
    {
        int best = c;
        for (int r = c + 1; r < n; ++r) if (std::abs (at (r, c)) > std::abs (at (best, c))) best = r;
        if (! (std::abs (at (best, c)) > 1.0e-18)) return false;
        if (best != c) for (int q = c; q < width; ++q) std::swap (at (best, q), at (c, q));
        const double inverse = 1.0 / at (c, c);
        double* pivot = &at (c, 0);
        for (int q = c; q < width; ++q) pivot[q] *= inverse;
        for (int r = 0; r < n; ++r)
        {
            if (r == c) continue;
            double* row = &at (r, 0);
            const double f = row[c];
            if (f != 0.0) for (int q = c; q < width; ++q) row[q] -= f * pivot[q];
        }
    }

    // One row of the reduced system: scale * (voltage a - voltage b).
    const int stride = p.stride;
    std::fill (p.columns.begin(), p.columns.end(), 0.0);
    std::fill (p.currents.begin(), p.currents.end(), 0.0);
    std::fill (p.constant.begin(), p.constant.end(), 0.0);
    const auto addRow = [&] (int row, const Ref& r, double scale)
    {
        const auto to = (size_t) row;
        if (r.local >= 0)
        {
            const double* from = &at (r.local, 0);
            for (int j = 0; j < nx + nu; ++j) p.columns[(size_t) (j * stride) + to] += scale * from[colX + j];
            for (int j = 0; j < nb; ++j)      p.currents[(size_t) (j * stride) + to] += scale * from[colB + j];
            p.constant[to] += scale * from[colC];
        }
        else if (r.outer >= 0) p.columns[(size_t) ((nx + r.outer) * stride) + to] += scale;
        else p.constant[to] += scale * r.volts;
    };
    for (size_t i = 0; i < p.ports.size(); ++i)
    {
        const auto& q = ports_[(size_t) p.ports[i]];
        if (q.a == q.b) continue;                 // gate tied to the drain
        addRow ((int) i, refer (index, q.a), 1.0);
        addRow ((int) i, refer (index, q.b), -1.0);
    }
    if (dc) return true;
    for (int j = 0; j < nb; ++j)
    {
        p.weight[(size_t) j] = 0.0;
        for (int k = 0; k < p.live[(size_t) j].numPorts; ++k) p.weight[(size_t) j] = std::max (p.weight[(size_t) j], std::abs (p.currents[(size_t) (j * stride + p.live[(size_t) j].port[k])]));
    }
    for (int i : p.reactive)
    {
        const auto& c = reactive_[(size_t) i];
        p.change[(size_t) c.at] = {};
        if (c.g == 0.0) continue;                 // switched off: its state stays zero
        const double sign = c.coil ? -1.0 : 1.0;
        p.change[(size_t) c.at] = { sign * 0.5 / c.g, 0.5 / c.g, sign * c.g };
        addRow (p.stateRow + c.at, refer (index, c.a), sign * 2.0 * c.g);
        addRow (p.stateRow + c.at, refer (index, c.b), sign * -2.0 * c.g);
        p.columns[(size_t) (c.at * stride + p.stateRow + c.at)] -= sign;
    }
    for (int i : p.opamps)
    {
        const auto& u = opamps_[(size_t) i];
        if (u.follower) continue;
        p.change[(size_t) u.at] = { 1.0 / ((1.0 + keep) * u.gc), keep / ((1.0 + keep) * u.gc), u.gc };
        addRow (p.stateRow + u.at, refer (index, u.out), (1.0 + keep) * u.gc);
        p.columns[(size_t) (u.at * stride + p.stateRow + u.at)] -= keep;
    }
    for (size_t i = 0; i < p.outputs.size(); ++i) addRow (p.outputRow + (int) i, refer (index, p.outputs[i]), 1.0);
    return true;
}

// --- running -------------------------------------------------------------------------------

void Net::evaluate (const Live& d, const double* v, double& current, double* slope) noexcept
{
    const double* p = d.p;
    switch (d.law)
    {
        case Law::junction:
        {
            const double e = p[0] * fastExp (v[d.port[0]] * p[1]);
            current = e; slope[0] = e * p[1];
            return;
        }
        case Law::pair: pair (p, v[d.port[0]], current, slope); return;
        case Law::channel: channel (p, v[d.port[0]], v[d.port[1]], current, slope); return;
        case Law::plate:
        {
            const double vg = v[d.port[0]], vp = v[d.port[1]];
            current = 1.0e-9 * vp; slope[0] = 0.0; slope[1] = 1.0e-9;
            if (vp <= 0.0) return;
            const double root = std::sqrt (p[4] + vp * vp), arg = p[3] * (p[0] + vg / root);
            double soft, part;
            softplus (arg, soft, part);
            const double e = vp / p[3] * soft;
            if (e < 1.0e-12) return;
            const double i = p[2] * fastExp (p[1] * fastLog (e)), di = p[1] * i / e;
            current += i;
            slope[0] = di * vp * part / root;
            slope[1] += di * (soft / p[3] - vp * vp * vg * part / (root * root * root));
            return;
        }
        case Law::grid:
        {
            constexpr double knee = 12.0;
            double g, part;
            softplus (knee * v[d.port[0]], g, part);
            g /= knee;
            const double root = std::sqrt (g);
            current = p[0] * g * root;
            slope[0] = 1.5 * p[0] * root * part;
            return;
        }
        case Law::slew:                           // what the input pair falls short of its straight line
        {
            const double x = v[d.port[0]], t = 1.0 - 2.0 / (1.0 + fastExp (2.0 * x * p[1])); // tanh
            current = p[0] * t - p[2] * x; slope[0] = -p[2] * t * t;
            return;
        }
        case Law::rails:
        {
            const double x = v[d.port[0]], sign = x + x > p[2] + p[3] ? 1.0 : -1.0; // only the nearer rail counts
            const double e = p[0] * fastExp ((sign > 0.0 ? x - p[2] : p[3] - x) * p[1]);
            current = sign * e; slope[0] = e * p[1];
            return;
        }
        case Law::leak:
        {
            const double x = v[d.port[0]];
            current = x < 0.0 ? p[0] * fastExp (x * p[1]) : p[0]; slope[0] = x < 0.0 ? current * p[1] : 0.0;
            return;
        }
    }
}

double Net::limited (const Limit& l, double next, double old) noexcept
{
    switch (l.law)
    {
        case Law::junction: return limitJunction (next, old, l.vt, l.critical);
        case Law::pair:     return next >= 0.0 ? limitJunction (next, old, l.vt, l.critical) : -limitJunction (-next, -old, l.vt, l.critical);
        case Law::rails:
            if (next > l.hi) return l.hi + limitJunction (next - l.hi, old - l.hi, l.vt, l.critical);
            if (next < l.lo) return l.lo - limitJunction (l.lo - next, l.lo - old, l.vt, l.critical);
            return next;
        case Law::slew:     return next * old < 0.0 && std::abs (old) > 0.5 * l.vt ? 0.0 : next; // from the flat part begin again in the middle
        case Law::channel: case Law::plate: case Law::grid: case Law::leak: break;
    }
    return next;
}

// Remembers when a resting device has to be looked at again.
void Net::watch (const Piece& p, const Slice& s) noexcept
{
    for (int q = 0; q < pad ((int) p.ports.size()); ++q) { s.lo[q] = -kInfinity; s.hi[q] = kInfinity; s.reach[q] = kInfinity; }
    for (size_t b = 0; b < p.live.size(); ++b)
    {
        const Live& d = p.live[b];
        if (s.on[b]) for (int q = 0; q < d.numPorts; ++q) s.reach[d.port[q]] = std::min (s.reach[d.port[q]], p.limits[(size_t) d.port[0]].tolerance);
        if (s.on[b] || ! d.enabled) continue;
        for (int q = 0; q < d.numPorts; ++q)
        {
            s.lo[d.port[q]] = std::max (s.lo[d.port[q]], d.lo[q]);
            s.hi[d.port[q]] = std::min (s.hi[d.port[q]], d.hi[q]);
        }
    }
}

// Lists the devices that conduct and copies the part of the matrix that couples them.
void Net::gather (const Piece& p, const Slice& s) noexcept
{
    int count = 0;
    for (int b = 0; b < (int) p.live.size(); ++b) if (s.on[b]) s.list[count++] = b;
    *s.awake = count;
    *s.version = p.version;
    const int wide = pad ((int) p.live.size());
    for (int m = 0; m < count; ++m)
    {
        const Live& d = p.live[(size_t) s.list[m]];
        double *first = s.near + 2 * m * wide, *second = first + wide;
        for (int q = 0; q < wide; ++q)
        {
            const double* column = p.currents.data() + (q < count ? s.list[q] : 0) * p.stride;
            first[q]  = q < count ? column[d.port[0]] : 0.0;
            second[q] = q < count && d.numPorts == 2 ? column[d.port[1]] : 0.0;
        }
    }
}

// The same as solve() for a small, known number of conducting devices. Returns 0 when it
// is not that simple after all (another device wakes up, a pivot is small, no arrival in
// a few steps); nothing has changed then.
template <int N>
DRIVE_ALWAYS_INLINE int Net::solveHere (const Piece& p, double* base, const Slice& s, double* node) noexcept
{
    constexpr int W = (N + 3) & ~3;
    const int stride = p.stride, rows = pad (p.stateRow), wide = pad ((int) p.live.size());
    const Limit* const limits = p.limits.data();
    const Live* const live = p.live.data();
    const int* const list = s.list;
    const double *const currents = p.currents.data(), *const mutual = s.near, *const lo = s.lo, *const hi = s.hi, *const reach = s.reach;
    double* const v = s.v;
    const Live* device[N];
    const double* column[N];
    alignas (32) double a[N][W], rhs[W], solved[W], next[kMaxPorts], moved[kMaxPorts], power[2 * W + 4];
    for (int m = 0; m < N; ++m) { device[m] = live + list[m]; column[m] = currents + list[m] * stride; }

    const double* now = v;                        // where the devices are looked at
    int it = 1;
    for (;; ++it)
    {
        // The exponentials of all junctions together.
        constexpr bool together = N > 3;
        if constexpr (together)
        {
            int count = 0;
            const double *where[2 * W + 4], *factor[2 * W + 4];
            static constexpr double nothing = 0.0;
            for (int m = 0; m < N; ++m)
            {
                const Live& d = *device[m];
                if (d.law != Law::junction && d.law != Law::pair) continue;
                where[count] = now + d.port[0]; factor[count++] = d.p + 1;
                if (d.law == Law::pair) { where[count] = now + d.port[0]; factor[count++] = d.p + 4; } // the same with its sign turned
            }
            for (int q = count; q < pad (count); ++q) where[q] = factor[q] = &nothing;
            for (int q = 0; q < count; q += 4)
                fourExp (Four::of (*where[q], *where[q + 1], *where[q + 2], *where[q + 3]).times (Four::of (*factor[q], *factor[q + 1], *factor[q + 2], *factor[q + 3])), power + q);
        }
        const double* e = power;
        for (int m = 0; m < N; ++m)
        {
            const Live& d = *device[m];
            const int p0 = d.port[0], p1 = d.port[1]; // port[1] of a device with one port is unused: its slope stays zero
            const double x = now[p0], y = now[p1];
            double i, slope[2] { 0.0, 0.0 };
            if (d.law == Law::junction) { i = d.p[0] * (together ? *e++ : fastExp (x * d.p[1])); slope[0] = i * d.p[1]; }
            else if (d.law == Law::channel) channel (d.p, x, y, i, slope);
            else if (d.law == Law::pair)
            {
                const double f = d.p[0] * (together ? e[0] : fastExp (x * d.p[1])), g = d.p[2] * (together ? e[1] : fastExp (-x * d.p[3]));
                e += 2;
                i = f - g; slope[0] = f * d.p[1] + g * d.p[3];
            }
            else evaluate (d, now, i, slope);
            const double one = slope[0], two = slope[1];
            const double *near = mutual + 2 * m * wide, *far = near + wide;
            if constexpr (N < 4)
            {
                for (int q = 0; q < N; ++q) a[m][q] = -(one * near[q] + two * far[q]);
                a[m][m] += 1.0;
            }
            else
            {
                static constexpr double unit[8] { 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0 };
                const Four f = Four::all (one), g = Four::all (two), none = Four::all (0.0);
                for (int q = 0; q < W; q += 4) (q == (m & ~3) ? Four::load (unit + 4 - (m & 3)) : none).minus (Four::load (near + q), f).minus (Four::load (far + q), g).store (a[m] + q);
            }
            rhs[m] = i + one * (base[p0] - x) + two * (base[p1] - y);
        }

        if constexpr (N == 1)
        {
            if (! (a[0][0] > 1.0e-3)) return 0;
            solved[0] = rhs[0] / a[0][0];
        }
        else if constexpr (N == 2)
        {
            const double determinant = a[0][0] * a[1][1] - a[0][1] * a[1][0];
            if (! (std::abs (determinant) > 1.0e-3)) return 0;
            const double inverse = 1.0 / determinant;
            solved[0] = (rhs[0] * a[1][1] - a[0][1] * rhs[1]) * inverse;
            solved[1] = (a[0][0] * rhs[1] - rhs[0] * a[1][0]) * inverse;
        }
        else if constexpr (N == 3)
        {
            const double c0 = a[1][1] * a[2][2] - a[1][2] * a[2][1], c1 = a[1][2] * a[2][0] - a[1][0] * a[2][2], c2 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
            const double determinant = a[0][0] * c0 + a[0][1] * c1 + a[0][2] * c2;
            if (! (std::abs (determinant) > 1.0e-3)) return 0;
            const double inverse = 1.0 / determinant;
            const double r01 = rhs[1] * a[2][2] - a[1][2] * rhs[2], r02 = a[1][1] * rhs[2] - rhs[1] * a[2][1], r12 = a[1][0] * rhs[2] - rhs[1] * a[2][0];
            solved[0] = (rhs[0] * c0 - a[0][1] * r01 - a[0][2] * r02) * inverse;
            solved[1] = (a[0][0] * r01 + rhs[0] * c1 + a[0][2] * r12) * inverse;
            solved[2] = (a[0][0] * r02 - a[0][1] * r12 + rhs[0] * c2) * inverse;
        }
        else
        {
            // Whole vectors: what stands left of the pivot is not needed any more.
            double inverse[N];
            for (int c = 0; c < N; ++c)
            {
                if (! (std::abs (a[c][c]) > 1.0e-2)) return 0;
                const double over = inverse[c] = 1.0 / a[c][c], top = rhs[c];
                const double* const pivot = a[c];
                for (int r = c + 1; r < N; ++r)
                {
                    double* const row = a[r];
                    const double f = row[c] * over;
                    const Four g = Four::all (f);
                    rhs[r] -= f * top;
                    for (int q = (c + 1) & ~3; q < W; q += 4) Four::load (row + q).minus (Four::load (pivot + q), g).store (row + q);
                }
            }
            for (int r = N - 1; r >= 0; --r)      // the newest number last: nothing else waits for it
            {
                double sum = rhs[r];
                for (int q = N - 1; q > r; --q) sum = fused (-a[r][q], solved[q], sum);
                solved[r] = sum * inverse[r];
            }
        }

        bool woken = false, there = true;
        for (int r = 0; r < rows; r += 4)
        {
            Four sum = Four::load (base + r);
            for (int m = N - 1; m >= 0; --m) sum = sum.plus (Four::load (column[m] + r), Four::all (solved[m]));
            sum.store (next + r);
            woken |= sum.anyOutside (Four::load (lo + r), Four::load (hi + r));
            there &= ! sum.anyFurther (Four::load (now + r), Four::load (reach + r));
        }
        if (woken) return 0;
        if (there) break;
        if (it >= 12) return 0;
        if (now == v) for (int r = 0; r < rows; r += 4) Four::load (v + r).store (moved + r);
        for (int m = 0; m < N; ++m)
            for (int q = 0; q < device[m]->numPorts; ++q) { const int port = device[m]->port[q]; moved[port] = limited (limits[port], next[port], now[port]); }
        now = moved;
    }

    for (int r = 0; r < rows; r += 4) Four::load (next + r).store (v + r);
    for (int r = p.stateRow & ~3; r < stride; r += 4)
    {
        Four sum = Four::load (base + r);
        for (int m = N - 1; m >= 0; --m) sum = sum.plus (Four::load (column[m] + r), Four::all (solved[m]));
        sum.store (base + r);
    }
    for (const auto& [which, slot] : p.late)
    {
        node[slot] = 0.0;
        for (int m = 0; m < N; ++m) if (list[m] == which) node[slot] = solved[m];
    }
    if (s.flow != nullptr) for (int m = 0; m < N; ++m) s.flow[list[m]] = solved[m];
    bool asleep = false;                          // does one of them carry nothing any more?
    for (int m = 0; m < N; ++m)
    {
        const Live& d = *device[m];
        const double x = next[d.port[0]], y = next[d.port[1]];
        const bool quiet = (x < d.hi[0]) & (x > d.lo[0]) & ((d.numPorts == 1) | ((y < d.hi[1]) & (y > d.lo[1])));
        if (quiet) { s.on[list[m]] = 0; asleep = true; }
    }
    if (asleep) { watch (p, s); gather (p, s); }
    return it;
}

template <int N>
int Net::solveFew (const Piece& p, double* rows, const Slice& s, double* node) noexcept { return solveHere<N> (p, rows, s, node); }

DRIVE_ALWAYS_INLINE int Net::solveAwake (const Piece& p, double* rows, const Slice& s, double* node) noexcept
{
    int steps = 0;
    switch (*s.awake)
    {
        case 1: steps = solveHere<1> (p, rows, s, node); break;
        case 2: steps = solveHere<2> (p, rows, s, node); break;
        case 3: steps = solveFew<3> (p, rows, s, node); break;
        case 4: steps = solveFew<4> (p, rows, s, node); break;
        case 5: steps = solveFew<5> (p, rows, s, node); break;
        case 6: steps = solveFew<6> (p, rows, s, node); break;
        case 7: steps = solveFew<7> (p, rows, s, node); break;
        case 8: steps = solveFew<8> (p, rows, s, node); break;
        case 9: steps = solveFew<9> (p, rows, s, node); break;
        case 10: steps = solveFew<10> (p, rows, s, node); break;
        case 11: steps = solveFew<11> (p, rows, s, node); break;
        case 12: steps = solveFew<12> (p, rows, s, node); break;
        case 13: steps = solveFew<13> (p, rows, s, node); break;
        case kMostFew: steps = solveFew<kMostFew> (p, rows, s, node); break;
        default: break;
    }
    return steps != 0 ? steps : solve (p, rows, s, 60, node, nullptr);
}

// A clipper that is driven hard crosses from one side to the other within a fraction of a
// step, and the instants in between fold down into the audio band. Its mean current over
// the step is known exactly, though: with the open voltage p = v - K i moving in a
// straight line it is the difference of  F = integral of i dp = integral of i dv - K i^2 / 2
// divided by the distance. So the piece hands on means over the step instead of instants,
// and its capacitors receive the charge that really flowed.
void Net::average (const Piece& p, double* rows, const Slice& s, double* path) noexcept
{
    const Live& d = p.live[(size_t) p.clipper];
    const double* column = p.currents.data() + p.clipper * p.stride;
    const double k = column[d.port[0]], v = s.v[d.port[0]];
    double e = 0.0, f = 0.0, energy;
    if (d.law == Law::pair) { e = d.p[0] * fastExp (v * d.p[1]); f = d.p[2] * fastExp (-v * d.p[3]); energy = e / d.p[1] + f / d.p[3]; }
    else                    { e = d.p[0] * fastExp (v * d.p[1]); energy = e / d.p[1]; }
    const double i = e - f, open = v - k * i, integral = energy - 0.5 * k * i * i, way = open - path[0];
    const double extra = std::abs (way) > 1.0e-3 ? (integral - path[2]) / way - 0.5 * (i + path[1]) : 0.0;
    path[0] = open; path[1] = i; path[2] = integral;
    for (int r = p.stateRow; r < p.outputRow; ++r) rows[r] += column[r] * extra;
    for (int q = 0, n = (int) p.outputs.size(); q < n; ++q)
    {
        // The recursion makes up for what taking means costs at the top of the band.
        double *last = path + 3 + 2 * q, &y = rows[p.outputRow + q];
        const double mean = 0.5 * (y + last[0]) + column[p.outputRow + q] * extra;
        last[0] = y;
        y = last[1] = 1.5 * mean - 0.5 * last[1];
    }
}

// Newton's method on the devices that conduct. Each step replaces every device by its
// tangent and solves for the currents, so the last solution fits the linear circuit
// exactly and is off by the square of the last step only.
// `s.v` goes in as a first guess and comes out as the solution. Returns the number of
// steps, negative when it did not arrive.
// The currents are then added to the rows behind the device voltages, or handed out in
// `currents` when that is given.
int Net::solve (const Piece& p, double* base, const Slice& s, int maxIterations, double* node, double* currents) noexcept
{
    const int devices = (int) p.live.size(), ports = p.stateRow, stride = p.stride, rows = pad (ports), wide = pad (devices);
    const Live* live = p.live.data();
    const Limit* limits = p.limits.data();
    const double* k = p.currents.data();
    const int* list = s.list;
    double* v = s.v;
    double next[kMaxPorts], solved[kMaxOn], rhs[kMaxOn];
    auto* a = reinterpret_cast<double (*)[kMaxOn + 1]> (s.scratch);

    if (*s.version != p.version) gather (p, s);
    int count = *s.awake;
    for (int it = 1;; ++it)
    {
        bool woken = false;
        for (int m = 0; m < count; ++m)
        {
            const Live& d = live[list[m]];
            double i, slope[2];
            const int p0 = d.port[0];
            if (d.law == Law::junction) { i = d.p[0] * fastExp (v[p0] * d.p[1]); slope[0] = i * d.p[1]; }
            else if (d.law == Law::channel) channel (d.p, v[p0], v[d.port[1]], i, slope);
            else evaluate (d, v, i, slope);
            const double* near = s.near + 2 * m * wide;
            double sum = i + slope[0] * (base[p0] - v[p0]);
            if (d.numPorts == 1) for (int q = 0; q < count; ++q) a[m][q] = -slope[0] * near[q];
            else
            {
                sum += slope[1] * (base[d.port[1]] - v[d.port[1]]);
                for (int q = 0; q < count; ++q) a[m][q] = -(slope[0] * near[q] + slope[1] * near[wide + q]);
            }
            rhs[m] = sum;
            a[m][m] += 1.0;
        }

        for (int c = 0; c < count; ++c)
        {
            if (! (std::abs (a[c][c]) > 1.0e-2)) // seldom: look for something better to divide by
            {
                int best = c;
                for (int r = c + 1; r < count; ++r) if (std::abs (a[r][c]) > std::abs (a[best][c])) best = r;
                if (! (std::abs (a[best][c]) > 1.0e-30)) return -it;
                if (best != c) { std::swap (rhs[best], rhs[c]); for (int q = c; q < count; ++q) std::swap (a[best][q], a[c][q]); }
            }
            const double inverse = 1.0 / a[c][c];
            a[c][c] = inverse;
            for (int r = c + 1; r < count; ++r)
            {
                const double f = a[r][c] * inverse;
                rhs[r] -= f * rhs[c];
                for (int q = c + 1; q < count; ++q) a[r][q] -= f * a[c][q];
            }
        }
        for (int r = count - 1; r >= 0; --r)
        {
            double sum = rhs[r];
            for (int q = r + 1; q < count; ++q) sum -= a[r][q] * solved[q];
            solved[r] = sum * a[r][r];
        }

        for (int r = 0; r < rows; r += 4)
        {
            Four sum = Four::load (base + r);
            for (int m = 0; m < count; ++m) sum = sum.plus (Four::load (k + list[m] * stride + r), Four::all (solved[m]));
            sum.store (next + r);
            woken = woken || sum.anyOutside (Four::load (s.lo + r), Four::load (s.hi + r));
        }

        bool there = true;
        for (int m = 0; m < count; ++m)
        {
            const Live& d = live[list[m]];
            for (int q = 0; q < d.numPorts; ++q) there = there && std::abs (next[d.port[q]] - v[d.port[q]]) <= limits[d.port[q]].tolerance;
        }
        if (woken)
        {
            for (int b = 0; b < devices; ++b)
            {
                const Live& d = live[b];
                if (s.on[b] || ! d.enabled) continue;
                bool quiet = true;
                for (int q = 0; q < d.numPorts; ++q) { const double x = next[d.port[q]]; quiet = quiet && x <= d.hi[q] && x >= d.lo[q]; }
                if (quiet) continue;
                if (++count > kMaxOn) return -it;
                s.on[b] = 1;
            }
            watch (p, s);
            gather (p, s);
        }
        else if (there)
        {
            for (int q = 0; q < rows; q += 4) Four::load (next + q).store (v + q);
            if (currents != nullptr)
            {
                for (int b = 0; b < devices; ++b) currents[b] = 0.0;
                for (int m = 0; m < count; ++m) currents[list[m]] = solved[m];
            }
            else for (int r = ports & ~3; r < stride; r += 4)
            {
                Four sum = Four::load (base + r);
                for (int m = 0; m < count; ++m) sum = sum.plus (Four::load (k + list[m] * stride + r), Four::all (solved[m]));
                sum.store (base + r);
            }
            if (node != nullptr) for (const auto& [device, slot] : p.late)
            {
                node[slot] = 0.0;
                for (int m = 0; m < count; ++m) if (list[m] == device) node[slot] = solved[m];
            }
            if (currents == nullptr && s.flow != nullptr) for (int m = 0; m < count; ++m) s.flow[list[m]] = solved[m];
            int asleep = 0;
            for (int m = 0; m < count; ++m)
            {
                const Live& d = live[list[m]];
                bool quiet = true;                // carries nothing any more
                for (int q = 0; q < d.numPorts; ++q) { const double x = v[d.port[q]]; quiet = quiet && x < d.hi[q] && x > d.lo[q]; }
                if (quiet) { s.on[list[m]] = 0; ++asleep; }
            }
            if (asleep > 0) { watch (p, s); gather (p, s); }
            return it;
        }
        else if (count > 0 && ! std::isfinite (solved[0])) return -it;
        if (it >= maxIterations) return -it;
        const double pace = it > 25 ? 0.5 : 1.0;  // for the rare case that goes round in circles
        for (int q = 0; q < ports; ++q) v[q] += pace * (limited (limits[q], next[q], v[q]) - v[q]);
    }
}

namespace
{
// A buffer passes its input until it meets the rails.
inline double buffered (double x, double hi, double lo) noexcept
{
    if (x > hi - 0.3) return x - kRailVt * softplus ((x - hi) / kRailVt);
    if (x < lo + 0.3) return x + kRailVt * softplus ((lo - x) / kRailVt);
    return x;
}

// The mean over the last two steps, weighted with a triangle, from the value now, its integral
// over the step, and the integral of value times time. The filter behind it, twice, takes
// back the triangle's loss at the top of the band.
inline double triangle (double* path, double now, double whole, double late) noexcept
{
    const double soft = path[1] + whole - late;
    path[0] = now; path[1] = late;
    path[2] = kSharp * soft + (1.0 - kSharp) * path[2];
    return path[3] = kSharp * path[2] + (1.0 - kSharp) * path[3];
}

// With fineSteps(): what a buffer cuts off, weighted in the same way.
double excess (double x, double hi, double lo, double* path) noexcept
{
    const double from = path[0];
    double whole = 0.0, late = 0.0;
    if (std::max (x, from) > hi - 0.3 || std::min (x, from) < lo + 0.3)
    {
        constexpr int parts = 16;
        for (int k = 0; k <= parts; ++k)
        {
            const double t = (double) k / parts, v = from + t * (x - from), w = (k == 0 || k == parts ? 0.5 : 1.0) / parts, e = w * (v - buffered (v, hi, lo));
            whole += e; late += t * e;
        }
    }
    return triangle (path, x, whole, late);
}
} // namespace

bool Net::settle (int index, State& s, bool warm) noexcept
{
    Piece& p = pieces_[(size_t) index];
    if (p.clip >= 0)
    {
        const auto& u = opamps_[(size_t) p.clip];
        const double x = u.plus < 0 ? 0.0 : s.node[(size_t) u.plus];
        s.node[(size_t) u.out] = buffered (x, u.hi, u.lo);
        double* path = s.path.data() + p.pathAt;
        path[0] = x; path[1] = 0.5 * (x - s.node[(size_t) u.out]); path[2] = path[3] = 2.0 * path[1];
        return true;
    }
    if (! build (index, true)) return false;

    double full[kMaxRows] {}, base[kMaxRows] {}, currents[kMaxBranches] {};
    const Slice part = slice (p, s);
    const int rows = pad ((int) p.ports.size());
    for (int r = 0; r < rows; ++r)
    {
        full[r] = p.constant[(size_t) r];
        for (size_t j = 0; j < p.outer.size(); ++j) full[r] += p.columns[((size_t) p.states + j) * (size_t) p.stride + (size_t) r] * s.node[(size_t) p.outer[j]];
    }
    const auto clear = [&]
    {
        std::fill (part.v, part.v + rows, 0.0);
        std::fill (part.on, part.on + p.branches.size(), (unsigned char) 0);
        watch (p, part);
        gather (p, part);
    };
    watch (p, part);                              // here the devices with a tangent take part as well
    bool ok = p.live.empty() || (warm && solve (p, full, part, 120, s.node.data(), currents) > 0);
    if (! ok)
    {
        // Raise the supplies in steps, so that every solve starts close to its answer.
        constexpr int steps = 24;
        clear();
        for (int i = 1; i <= steps; ++i)
        {
            for (int r = 0; r < rows; ++r) base[r] = full[r] * i / steps;
            ok = solve (p, base, part, 120, s.node.data(), currents) > 0;
            if (! ok) clear();
        }
    }
    if (! ok) return false;
    // Once more from there: what the first arrival leaves over is small, but high gain hears it.
    for (int i = 0; i < 2 && ! p.live.empty(); ++i) solve (p, full, part, 120, s.node.data(), currents);

    const int n = p.size, nx = p.states, nu = (int) p.outer.size(), nb = (int) p.branches.size(), width = n + nx + nu + nb + 1;
    for (size_t i = 0; i < p.nodes.size(); ++i)
    {
        const double* row = work_.data() + i * (size_t) width;
        double sum = row[width - 1];
        for (int j = 0; j < nu; ++j) sum += row[n + nx + j] * s.node[(size_t) p.outer[(size_t) j]];
        for (int j = 0; j < nb; ++j) sum += row[n + nx + nu + j] * currents[j];
        s.node[(size_t) p.nodes[i]] = sum;
    }
    // The tangents of the devices that get one.
    for (size_t j = 0; j < p.branches.size(); ++j)
    {
        auto& b = branches_[(size_t) p.branches[j]];
        if (! b.straight || ! p.live[j].enabled) continue;
        evaluate (p.live[j], part.v, b.current, b.slope);
        for (int k = 0; k < b.live.numPorts; ++k) b.at[k] = part.v[p.live[j].port[k]];
        part.on[j] = 0;
    }

    const auto voltage = [&] (int a) { return a < 0 ? 0.0 : s.node[(size_t) a]; };
    double* x = s.x.data() + p.xAt;
    for (int i : p.reactive) { const auto& c = reactive_[(size_t) i]; x[c.at] = c.coil ? -c.g * (voltage (c.a) - voltage (c.b)) : 0.0; }
    if (! build (index, false)) return false;
    for (int i : p.reactive) { const auto& c = reactive_[(size_t) i]; if (! c.coil) x[c.at] = c.g * (voltage (c.a) - voltage (c.b)); }
    for (int i : p.opamps)   { const auto& u = opamps_[(size_t) i]; if (! u.follower) x[u.at] = u.gc * voltage (u.out); }
    std::copy (part.v, part.v + rows, s.before.begin() + p.vAt);
    if (p.clipper >= 0)                           // the last step lay in the same place
    {
        const Live& d = p.live[(size_t) p.clipper];
        double slope[2];
        double* path = s.path.data() + p.pathAt;
        const double v = part.v[d.port[0]], k = p.currents[(size_t) (p.clipper * p.stride + d.port[0])];
        evaluate (d, part.v, path[1], slope);
        path[0] = v - k * path[1];
        path[2] = (d.law == Law::pair ? d.p[0] * fastExp (v * d.p[1]) / d.p[1] + d.p[2] * fastExp (-v * d.p[3]) / d.p[3] : path[1] / d.p[1]) - 0.5 * k * path[1] * path[1];
        for (size_t q = 0; q < p.outputs.size(); ++q) path[3 + 2 * q] = path[4 + 2 * q] = s.node[(size_t) p.outputs[q]];
    }
    if (bend_ > 0.0 && p.clipper < 0)
    {
        if (! build (index, false, true)) return false;
        std::copy (x, x + p.states, s.earlier.begin() + p.xAt);
        for (size_t j = 0; j < p.outer.size(); ++j) s.inputs[(size_t) p.outerAt + j] = s.node[(size_t) p.outer[j]];
        const size_t devices = p.branches.size();
        for (size_t j = 0; j < devices; ++j) part.flow[j] = part.flow[devices + j] = part.flow[2 * devices + j] = p.live[j].enabled ? currents[j] : 0.0;
        for (size_t q = 0; q < p.outputs.size(); ++q)
        {
            double* then = s.path.data() + p.pathAt + 4 * q;
            then[0] = then[2] = then[3] = s.node[(size_t) p.outputs[q]];
            then[1] = 0.5 * then[0];
        }
    }
    watch (p, part);                              // the devices with a tangent are out of it now
    gather (p, part);
    return true;
}

bool Net::settle (State& s) noexcept
{
    std::fill (s.node.begin(), s.node.end(), 0.0);
    for (size_t n = 0; n < kind_.size(); ++n) if (kind_[n] == supply_) s.node[n] = volts_[n];
    std::fill (s.x.begin(), s.x.end(), 0.0);
    bool ok = true;
    // Currents that act late have to arrive at their resting value: go round until they do.
    for (int round = 0; round < 60; ++round)
    {
        ok = true;
        for (size_t i = 0; i < pieces_.size(); ++i) { ok = settle ((int) i, s, round > 0) && ok; pieces_[i].dirty = false; }
        if (! ok || late_.empty()) break;
        double change = 0.0;
        for (const auto& l : late_)
        {
            if (l.slot < 0) continue;
            double& now = s.node[(size_t) l.slot];
            if (l.resistor >= 0)
            {
                const auto& r = resistors_[(size_t) l.resistor];
                now = enabled (r.when) ? r.g * (s.node[(size_t) r.a] - s.node[(size_t) r.b]) : 0.0;
            }
            double& last = s.node[(size_t) (l.slot + (int) late_.size())];
            change = std::max (change, std::abs (now - last) * std::abs (l.share));
            last = now;
        }
        if (change < 1.0e-15) break;
    }
    dirty_ = false;
    return ready_ = ok;
}

bool Net::prepare (double sampleRate, State& s)
{
    if (! error_.empty() || pieces_.empty()) return false;
    fs_ = sampleRate;
    size_t x = 0, v = 0, on = 0, near = 0, path = 0, outer = 0;
    for (const auto& p : pieces_) { outer += p.outer.size(); path += 3 + 4 * p.outputs.size(); x += (size_t) p.states; v += (size_t) pad ((int) p.ports.size()); on += p.branches.size(); near += 2 * p.branches.size() * (size_t) pad ((int) p.branches.size()); }
    s.x.assign (x + 4, 0.0); s.v.assign (v, 0.0); s.before.assign (v, 0.0); s.earlier.assign (x, 0.0); s.inputs.assign (outer, 0.0); s.flow.assign (3 * on, 0.0); s.lo.assign (v, 0.0); s.hi.assign (v, 0.0); s.reach.assign (v, 0.0); s.on.assign (on, 0); s.awake.assign (2 * pieces_.size(), 0); s.version.assign (2 * pieces_.size(), -1); s.list.assign (2 * on, 0); s.near.assign (2 * near, 0.0); s.path.assign (path, 0.0); s.scratch.assign ((size_t) (kMaxOn * (kMaxOn + 1)), 0.0);
    s.node.assign (kind_.size() + 2 * late_.size(), 0.0); // the late currents, and what they were a round earlier
    s.stats = {};
    return settle (s) || fail ("no operating point");
}

void Net::setPot (int id, double position) noexcept
{
    auto& p = pots_[(size_t) id];
    if (p.position == position) return;
    p.position = position;
    for (int piece : p.piece) if (piece >= 0) pieces_[(size_t) piece].dirty = dirty_ = true;
}

void Net::setSelector (int id, int choice) noexcept
{
    choice_[(size_t) id] = std::clamp (choice, 0, (int) selectors_[(size_t) id].choices.size() - 1);
    for (auto& p : pieces_) p.dirty = true;
    dirty_ = true;
}

double Net::voltage (const State& s, const std::string& name) const
{
    const auto it = names_.find (name);
    return it == names_.end() ? std::numeric_limits<double>::quiet_NaN() : s.node[(size_t) it->second];
}

// The last resort when a step is too large for Newton's method: moves the voltages the devices
// would see without currents from where they were to where they are now, a little at a time.
int Net::creep (const Piece& p, double* rows, const Slice& s, double* node) noexcept
{
    const int ports = pad (p.stateRow), devices = (int) p.live.size();
    double from[kMaxPorts], between[kMaxPorts], currents[kMaxBranches];
    std::copy (s.before, s.before + ports, s.v);
    std::copy (s.v, s.v + ports, from);
    for (int d = 0; d < devices; ++d)
    {
        if (! p.live[(size_t) d].enabled) continue;
        double i, slope[2];
        evaluate (p.live[(size_t) d], s.before, i, slope);
        for (int q = 0; q < p.stateRow; ++q) from[q] -= i * p.currents[(size_t) (d * p.stride + q)];
    }
    constexpr int places = 16;
    for (int k = 1; k < places; ++k)
    {
        for (int q = 0; q < ports; ++q) between[q] = from[q] + (rows[q] - from[q]) * k / places;
        if (solve (p, between, s, 100, nullptr, currents) < 0) return -1;
    }
    return solve (p, rows, s, 200, node, nullptr);
}

// One step of one piece: capacitors and outer voltages come in `weight`, everything it
// changes goes out in `rows`. False when it cannot be solved.
bool Net::step (const Piece& p, double* rows, const double* weight, const Slice& s, double* node, circuit::SolverStats& stats) noexcept { return stepHere (p, rows, weight, s, node, stats); }

// In the place where it is called: a call would save and fetch ten vectors for nothing.
DRIVE_ALWAYS_INLINE bool Net::stepHere (const Piece& p, double* rows, const double* weight, const Slice& s, double* node, circuit::SolverStats& stats) noexcept
{
    const int stride = p.stride;
    sumColumns (rows, p.constant.data(), p.columns.data(), stride, weight, p.states + (int) p.outer.size());
    if (p.live.empty()) return true;
    if (s.flow != nullptr) std::fill_n (s.flow, p.live.size(), 0.0);

    const int ports = pad (p.stateRow);
    bool still = *s.awake == 0;                   // no device conducts: then the rows are the answer
    for (int r = 0; r < ports && still; r += 4) still = ! Four::load (rows + r).anyOutside (Four::load (s.lo + r), Four::load (s.hi + r));
    if (still)
    {
        for (int r = 0; r < ports; r += 4) { Four::load (s.v + r).store (s.before + r); Four::load (rows + r).store (s.v + r); }
        for (const auto& [device, slot] : p.late) node[slot] = 0.0;
        return true;
    }
    // Go on in the direction of the last step: that is usually one iteration less.
    const Four one = Four::all (1.0);
    for (int r = 0; r < ports; r += 4)
    {
        const Four now = Four::load (s.v + r);
        now.plus (now, one).minus (Four::load (s.before + r), one).store (s.v + r);
        now.store (s.before + r);
    }
    if (*s.version != p.version) gather (p, s);
    const int steps = solveAwake (p, rows, s, node);
    stats.iterations += std::abs (steps);
    if (steps < 0) return rescue (p, rows, s, node, stats);
    stats.maxIterations = std::max (stats.maxIterations, steps);
    return true;
}

// Again, slowly, from where the last sample ended.
bool Net::rescue (const Piece& p, double* rows, const Slice& s, double* node, circuit::SolverStats& stats) noexcept
{
    const int ports = pad (p.stateRow);
    std::copy (s.before, s.before + ports, s.v);
    int steps = solve (p, rows, s, 200, node, nullptr);
    if (steps < 0) steps = creep (p, rows, s, node);
    if (steps < 0) { std::copy (s.before, s.before + ports, s.v); return false; }
    stats.maxIterations = std::max (stats.maxIterations, steps);
    return true;
}

// Takes the last step of a piece again in small ones, from where it began: `on` are the
// devices that conducted then. The outer voltages move in a straight line. Brings back the
// integral of each output over the step, and that of the output times the time.
bool Net::again (int index, double* rows, const double* weight, const unsigned char* on, State& st, double* whole, double* late) const noexcept
{
    const Piece &p = pieces_[(size_t) index], &q = small_[(size_t) index];
    const Slice a = slice (p, st), b = slice (q, st);
    const int devices = (int) p.live.size(), ports = pad (p.stateRow), states = p.states, inputs = (int) p.outer.size(), outputs = (int) p.outputs.size();
    const double* from = st.inputs.data() + p.outerAt;
    double* earlier = st.earlier.data() + p.xAt;
    double endV[kMaxPorts], endFlow[kMaxBranches], x[kMaxColumns], then[kMaxColumns], w[kMaxColumns], small[kMaxRows], last[kMaxRows];
    unsigned char endOn[kMaxBranches];
    std::copy (a.v, a.v + ports, endV);
    std::copy (a.on, a.on + devices, endOn);
    std::copy (a.flow, a.flow + devices, endFlow);

    std::copy (a.before, a.before + ports, a.v);
    std::copy (on, on + devices, a.on);
    watch (q, b);
    gather (q, b);
    for (int j = 0; j < states; ++j)
    {
        const Change &large = p.change[(size_t) j], &little = q.change[(size_t) j];
        x[j] = then[j] = weight[j] + (little.g - large.g) * (large.now * weight[j] + large.then * earlier[j]);
    }
    for (int i = 0; i < outputs; ++i) { last[i] = st.path[(size_t) (p.pathAt + 4 * i)]; whole[i] = late[i] = 0.0; }

    const double h = 1.0 / parts_;
    for (int k = 1; k <= parts_; ++k)
    {
        for (int j = 0; j < states; ++j) w[j] = x[j];
        for (int j = 0; j < inputs; ++j) w[states + j] = from[j] + h * k * (weight[states + j] - from[j]);
        if (! step (q, small, w, b, st.node.data(), st.stats))
        {
            std::copy (endV, endV + ports, a.v);
            std::copy (endOn, endOn + devices, a.on);
            std::copy (endFlow, endFlow + devices, a.flow);
            for (const auto& [device, slot] : p.late) st.node[(size_t) slot] = endFlow[device];
            watch (p, a);
            gather (p, a);
            return false;
        }
        for (int j = 0; j < states; ++j) { then[j] = x[j]; x[j] = small[q.stateRow + j]; }
        for (int i = 0; i < outputs; ++i)
        {
            const double y = small[q.outputRow + i], part = 0.5 * h * (last[i] + y);
            whole[i] += part;
            late[i] += h * (k - 1) * part + h * h * (last[i] / 6.0 + y / 3.0);
            last[i] = y;
        }
    }
    if (! std::equal (endOn, endOn + devices, a.on)) gather (p, a);
    for (int j = 0; j < states; ++j)
    {
        const Change &large = p.change[(size_t) j], &little = q.change[(size_t) j];
        const double volts = little.now * x[j] + little.then * then[j], end = x[j] + (large.g - little.g) * volts;
        rows[p.stateRow + j] = end;
        earlier[j] = large.then != 0.0 ? (volts - large.now * end) / large.then : 0.0;
    }
    for (int i = 0; i < outputs; ++i) rows[p.outputRow + i] = last[i];
    return true;
}

double Net::process (State& s, double volts) noexcept
{
    if (! ready_) return 0.0;
    const bool careful = bend_ > 0.0;
    if (dirty_)
    {
        dirty_ = false;
        for (size_t i = 0; i < pieces_.size(); ++i)
        {
            if (! pieces_[i].dirty) continue;
            pieces_[i].dirty = false;
            build ((int) i, false);
            if (careful) build ((int) i, false, true);
        }
    }

    double* node = s.node.data();
    node[input_] = volts;
    s.stats.samples++;
    const long long failures = s.stats.failures;
    for (const Piece& p : pieces_)
    {
        if (p.clip >= 0)
        {
            const auto& u = opamps_[(size_t) p.clip];
            const double x = node[u.plus];
            node[u.out] = careful ? x - excess (x, u.hi, u.lo, s.path.data() + p.pathAt) : buffered (x, u.hi, u.lo);
            continue;
        }

        const int states = p.states, inputs = (int) p.outer.size(), devices = (int) p.live.size();
        const bool means = careful && devices > 0 && p.clipper < 0;
        const Slice part = slice (p, s);
        double* x = s.x.data() + p.xAt;
        double weight[kMaxColumns], rows[kMaxRows];
        unsigned char on[kMaxBranches];
        for (int j = 0; j < states; j += 4) Four::load (x + j).store (weight + j); // x has room behind it
        for (int j = 0; j < inputs; ++j) weight[states + j] = node[p.outer[(size_t) j]];
        if (means) std::copy (part.on, part.on + devices, on);
        if (! stepHere (p, rows, weight, part, node, s.stats)) { s.stats.failures++; continue; } // hold this piece for one step
        if (p.clipper >= 0) average (p, rows, part, s.path.data() + p.pathAt);

        const int* outputs = p.outputs.data();
        const int count = (int) p.outputs.size();
        if (means)
        {
            double *now = part.flow, *last = now + devices, *older = last + devices, *path = s.path.data() + p.pathAt;
            double whole[kMaxRows], late[kMaxRows], bend = 0.0;
            for (int d = 0; d < devices; ++d) bend = std::max (bend, std::abs (now[d] - 2.0 * last[d] + older[d]) * p.weight[(size_t) d]);
            const bool fine = bend > bend_ && again (p.index, rows, weight, on, s, whole, late);
            if (! fine) std::copy (weight, weight + states, s.earlier.begin() + p.xAt);
            std::copy (weight + states, weight + states + inputs, s.inputs.begin() + p.outerAt);
            std::copy (last, last + devices, older);
            std::copy (now, now + devices, last);
            // What the piece hands on is weighted with a triangle over two steps, which leaves the
            // square of what a plain mean would leave of everything near the sampling rate.
            for (int q = 0; q < count; ++q, path += 4)
            {
                double& y = rows[p.outputRow + q];
                if (! fine) { whole[q] = 0.5 * (path[0] + y); late[q] = path[0] / 6.0 + y / 3.0; }
                y = triangle (path, y, whole[q], late[q]);
            }
        }
        for (int q = 0; q < states; ++q) x[q] = rows[p.stateRow + q];
        for (int q = 0; q < count; ++q) node[outputs[q]] = rows[p.outputRow + q];
    }
    for (const auto& l : late_)
        if (l.slot >= 0 && l.resistor >= 0)
        {
            const auto& r = resistors_[(size_t) l.resistor];
            node[l.slot] = enabled (r.when) ? r.g * (node[r.a] - node[r.b]) : 0.0;
        }

    // A circuit that has run away finds no solution any more, and to look for one takes thousands of
    // steps in every sample. After a few of them it begins again at rest, as after what is not a number.
    s.lost = s.stats.failures != failures ? s.lost + 1 : 0;
    const double y = node[output_];
    if (std::isfinite (y) && s.lost < kMostLost) return y;
    s.stats.nonFinite++;
    s.lost = 0;
    settle (s);
    return 0.0;
}
} // namespace mr::drive
