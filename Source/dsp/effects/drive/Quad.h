#pragma once
// Tools for circuits written out by hand: four numbers at once, an exponential for four
// junctions, a web of resistors and capacitors reduced to a table of numbers, and a curve
// kept as a table. Nothing in here knows a device.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>

#if defined (__AVX2__)
 #include <immintrin.h>
#endif

#if defined (_MSC_VER)
 #define MR_AT_ONCE __forceinline
#else
 #define MR_AT_ONCE inline __attribute__ ((always_inline))
#endif

namespace mr::drive
{
#if defined (__AVX2__)

struct Quad
{
    __m256d v;
    static MR_AT_ONCE Quad all (double x) noexcept                                  { return { _mm256_set1_pd (x) }; }
    static MR_AT_ONCE Quad of (double a, double b, double c, double d) noexcept     { return { _mm256_setr_pd (a, b, c, d) }; }
    static MR_AT_ONCE Quad load (const double* p) noexcept                          { return { _mm256_load_pd (p) }; }
    MR_AT_ONCE void store (double* p) const noexcept                                { _mm256_store_pd (p, v); }
    template <int Lane> MR_AT_ONCE double lane() const noexcept
    {
        const __m128d half = Lane < 2 ? _mm256_castpd256_pd128 (v) : _mm256_extractf128_pd (v, 1);
        return _mm_cvtsd_f64 ((Lane & 1) ? _mm_unpackhi_pd (half, half) : half);
    }
};
MR_AT_ONCE Quad operator+ (Quad a, Quad b) noexcept        { return { _mm256_add_pd (a.v, b.v) }; }
MR_AT_ONCE Quad operator- (Quad a, Quad b) noexcept        { return { _mm256_sub_pd (a.v, b.v) }; }
MR_AT_ONCE Quad operator* (Quad a, Quad b) noexcept        { return { _mm256_mul_pd (a.v, b.v) }; }
MR_AT_ONCE Quad operator/ (Quad a, Quad b) noexcept        { return { _mm256_div_pd (a.v, b.v) }; }
MR_AT_ONCE Quad mulAdd (Quad a, Quad b, Quad c) noexcept   { return { _mm256_fmadd_pd (a.v, b.v, c.v) }; }   // a b + c
MR_AT_ONCE Quad lower (Quad a, Quad b) noexcept            { return { _mm256_min_pd (a.v, b.v) }; }
MR_AT_ONCE Quad higher (Quad a, Quad b) noexcept           { return { _mm256_max_pd (a.v, b.v) }; }
MR_AT_ONCE Quad root (Quad a) noexcept                     { return { _mm256_sqrt_pd (a.v) }; }
MR_AT_ONCE Quad above (Quad a, Quad b) noexcept            { return { _mm256_cmp_pd (a.v, b.v, _CMP_GT_OQ) }; }     // a mask
MR_AT_ONCE Quad both (Quad a, Quad b) noexcept             { return { _mm256_and_pd (a.v, b.v) }; }
MR_AT_ONCE Quad pick (Quad mask, Quad yes, Quad no) noexcept { return { _mm256_blendv_pd (no.v, yes.v, mask.v) }; }
MR_AT_ONCE Quad where (Quad mask, Quad yes) noexcept       { return { _mm256_and_pd (mask.v, yes.v) }; }            // yes or 0
MR_AT_ONCE Quad size (Quad a) noexcept                     { return { _mm256_andnot_pd (_mm256_set1_pd (-0.0), a.v) }; }
MR_AT_ONCE bool every (Quad mask) noexcept                 { return _mm256_movemask_pd (mask.v) == 15; }
// Lanes 0 and 1 of one, 2 and 3 of the other.
MR_AT_ONCE Quad halves (Quad a, Quad b) noexcept           { return { _mm256_blend_pd (a.v, b.v, 0b1100) }; }
// Rows to columns.
MR_AT_ONCE void turn (Quad& a, Quad& b, Quad& c, Quad& d) noexcept
{
    const __m256d ab0 = _mm256_unpacklo_pd (a.v, b.v), ab1 = _mm256_unpackhi_pd (a.v, b.v), cd0 = _mm256_unpacklo_pd (c.v, d.v), cd1 = _mm256_unpackhi_pd (c.v, d.v);
    a.v = _mm256_permute2f128_pd (ab0, cd0, 0x20); b.v = _mm256_permute2f128_pd (ab1, cd1, 0x20); c.v = _mm256_permute2f128_pd (ab0, cd0, 0x31); d.v = _mm256_permute2f128_pd (ab1, cd1, 0x31);
}
// The last lane replaced.
MR_AT_ONCE Quad withLast (Quad a, double x) noexcept       { return { _mm256_blend_pd (a.v, _mm256_set1_pd (x), 0b1000) }; }
MR_AT_ONCE Quad raise (Quad fraction, Quad shifted) noexcept
{
    const __m256i power = _mm256_slli_epi64 (_mm256_add_epi64 (_mm256_castpd_si256 (shifted.v), _mm256_set1_epi64x (1023)), 52);
    return { _mm256_mul_pd (fraction.v, _mm256_castsi256_pd (power)) };
}

#else

struct Quad
{
    double v[4];
    static Quad all (double x) noexcept                              { return { { x, x, x, x } }; }
    static Quad of (double a, double b, double c, double d) noexcept { return { { a, b, c, d } }; }
    static Quad load (const double* p) noexcept                      { return { { p[0], p[1], p[2], p[3] } }; }
    void store (double* p) const noexcept                            { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    template <int Lane> double lane() const noexcept                 { return v[Lane]; }
};
template <typename Fn> inline Quad lanes (Fn&& fn) noexcept          { Quad r; for (int i = 0; i < 4; ++i) r.v[i] = fn (i); return r; }
inline Quad operator+ (Quad a, Quad b) noexcept        { return lanes ([&] (int i) { return a.v[i] + b.v[i]; }); }
inline Quad operator- (Quad a, Quad b) noexcept        { return lanes ([&] (int i) { return a.v[i] - b.v[i]; }); }
inline Quad operator* (Quad a, Quad b) noexcept        { return lanes ([&] (int i) { return a.v[i] * b.v[i]; }); }
inline Quad operator/ (Quad a, Quad b) noexcept        { return lanes ([&] (int i) { return a.v[i] / b.v[i]; }); }
inline Quad mulAdd (Quad a, Quad b, Quad c) noexcept   { return lanes ([&] (int i) { return a.v[i] * b.v[i] + c.v[i]; }); }
inline Quad lower (Quad a, Quad b) noexcept            { return lanes ([&] (int i) { return a.v[i] < b.v[i] ? a.v[i] : b.v[i]; }); }
inline Quad higher (Quad a, Quad b) noexcept           { return lanes ([&] (int i) { return a.v[i] > b.v[i] ? a.v[i] : b.v[i]; }); }
inline Quad root (Quad a) noexcept                     { return lanes ([&] (int i) { return std::sqrt (a.v[i]); }); }
inline Quad above (Quad a, Quad b) noexcept            { return lanes ([&] (int i) { return a.v[i] > b.v[i] ? 1.0 : 0.0; }); }
inline Quad both (Quad a, Quad b) noexcept             { return lanes ([&] (int i) { return a.v[i] * b.v[i]; }); }
inline Quad pick (Quad mask, Quad yes, Quad no) noexcept { return lanes ([&] (int i) { return mask.v[i] != 0.0 ? yes.v[i] : no.v[i]; }); }
inline Quad where (Quad mask, Quad yes) noexcept       { return lanes ([&] (int i) { return mask.v[i] != 0.0 ? yes.v[i] : 0.0; }); }
inline Quad size (Quad a) noexcept                     { return lanes ([&] (int i) { return std::abs (a.v[i]); }); }
inline bool every (Quad mask) noexcept                 { return mask.v[0] != 0.0 && mask.v[1] != 0.0 && mask.v[2] != 0.0 && mask.v[3] != 0.0; }
inline Quad halves (Quad a, Quad b) noexcept           { return { { a.v[0], a.v[1], b.v[2], b.v[3] } }; }
inline void turn (Quad& a, Quad& b, Quad& c, Quad& d) noexcept { Quad* q[] { &a, &b, &c, &d }; for (int i = 0; i < 4; ++i) for (int k = i + 1; k < 4; ++k) std::swap (q[i]->v[k], q[k]->v[i]); }
inline Quad withLast (Quad a, double x) noexcept       { a.v[3] = x; return a; }
inline Quad raise (Quad fraction, Quad shifted) noexcept { return lanes ([&] (int i) { return fraction.v[i] * std::bit_cast<double> ((std::bit_cast<std::int64_t> (shifted.v[i]) + 1023) << 52); }); }

#endif

// exp() to nine digits. Adding 1.5 * 2^52 rounds and leaves the whole number in the last bits.
MR_AT_ONCE Quad expQuad (Quad x) noexcept
{
    const Quad shift = Quad::all (6755399441055744.0);
    x = higher (lower (x, Quad::all (600.0)), Quad::all (-600.0));
    const Quad t = mulAdd (x, Quad::all (1.4426950408889634), shift), r = mulAdd (t - shift, Quad::all (-0.6931471805599453), x), r2 = r * r;
    const Quad a = mulAdd (r, Quad::all (2.48015873015873e-5), Quad::all (0.0001984126984126984)), b = mulAdd (r, Quad::all (0.001388888888888889), Quad::all (0.008333333333333333));
    const Quad c = mulAdd (r, Quad::all (0.041666666666666664), Quad::all (0.16666666666666666)), d = mulAdd (r, Quad::all (0.5), Quad::all (1.0));
    const Quad p = mulAdd (mulAdd (r2 * r2, mulAdd (a, r2, b), mulAdd (c, r2, d)), r, Quad::all (1.0));
    return raise (p, t);
}
inline double expOne (double x) noexcept { return expQuad (Quad::all (x)).template lane<0>(); }

// A web of resistors and capacitors that hangs on one driven node, with one node into which a
// current flows that something else decides. Solved once; per step it is a sum of columns.
// Rows: five capacitor voltages, two taps (each the difference of two nodes), and the current
// drawn from the driven node. Capacitors follow the second-order backward formula.
class RcWeb
{
public:
    static constexpr int ground = -1, driven = -2;
    struct Rows { Quad low, high; double tapA() const noexcept { return high.lane<1>(); } double tapB() const noexcept { return high.lane<2>(); } double draw() const noexcept { return high.lane<3>(); } };
    struct Memory
    {
        alignas (32) double past[8] {}, last[8] {};    // what the formula wants to know of the two steps before; the step before
        void rest (int c, double volts) noexcept { past[c] = last[c] = volts; }
    };

    void begin (double rate) noexcept { rate_ = 1.5 * rate; caps_ = 0; for (auto& r : m_) r.fill (0.0); own_ = 0.0; }
    void ohms (int a, int b, double r) noexcept   { join (a, b, 1.0 / r); }
    void farads (int a, int b, double c) noexcept { ends_[(size_t) caps_++] = { a, b, rate_ * c }; join (a, b, rate_ * c); }

    struct Tap { int a, b = ground; };
    struct Into { int node; int from = ground; double share = 0.0; double constant = 0.0; }; // a share of the current is taken from another node; the constant one always flows
    void finish (int nodes, Tap first, Tap second, Into into) noexcept
    {
        // right-hand sides: five capacitors, the driving voltage (already there), the current, the constant current
        for (int c = 0; c < caps_; ++c) { const auto& e = ends_[(size_t) c]; add (e.a, c, e.g); add (e.b, c, -e.g); }
        add (into.node, kInto, 1.0); add (into.from, kInto, -into.share); add (into.node, kConstant, into.constant);
        for (int p = 0; p < nodes; ++p)                // a web like this is safe without pivoting
        {
            auto& row = m_[(size_t) p]; const double f = 1.0 / row[(size_t) p];
            for (auto& x : row) x *= f;
            for (int r = 0; r < nodes; ++r) if (r != p) { auto& other = m_[(size_t) r]; const double q = other[(size_t) p]; if (q != 0.0) for (size_t k = 0; k < other.size(); ++k) other[k] -= q * row[k]; }
        }
        for (int s = 0; s < kSources; ++s)
        {
            const auto at = [&] (int n) { return n == ground ? 0.0 : n == driven ? (s == kDrive ? 1.0 : 0.0) : m_[(size_t) n][(size_t) (kNodes + s)]; };
            auto& column = column_[(size_t) s]; column.fill (0.0);
            double draw = s == kDrive ? own_ : 0.0;
            for (int n = 0; n < nodes; ++n) draw -= pull_[(size_t) n] * at (n);
            for (int c = 0; c < caps_; ++c)
            {
                const auto& e = ends_[(size_t) c]; column[(size_t) c] = at (e.a) - at (e.b);
                if (s == c) draw += e.a == driven ? -e.g : e.b == driven ? e.g : 0.0;
            }
            column[5] = at (first.a) - at (first.b); column[6] = at (second.a) - at (second.b); column[7] = draw;
        }
        pull_.fill (0.0);
    }

    // What the capacitors say; then the driving voltage and the current are added when they are known.
    MR_AT_ONCE Rows open (const Memory& s) const noexcept
    {
        const auto one = [&] (size_t half)
        {
            const auto col = [&] (int c) { return Quad::load (column_[(size_t) c].data() + half); };
            const Quad a = mulAdd (col (1), Quad::all (s.past[1]), col (0) * Quad::all (s.past[0])), b = mulAdd (col (3), Quad::all (s.past[3]), col (2) * Quad::all (s.past[2]));
            return a + b + mulAdd (col (4), Quad::all (s.past[4]), col (kConstant));
        };
        return { one (0), one (4) };
    }
    MR_AT_ONCE void drive (Rows& y, double volts) const noexcept { more (y, kDrive, volts); }
    MR_AT_ONCE void into (Rows& y, double amps) const noexcept   { more (y, kInto, amps); }
    // Per volt of the driven node, per ampere into the other.
    double tapAPerVolt() const noexcept { return column_[kDrive][5]; }
    double drawPerVolt() const noexcept { return column_[kDrive][7]; }
    double tapAPerAmp() const noexcept  { return column_[kInto][5]; }
    double drawPerAmp() const noexcept  { return column_[kInto][7]; }

    static MR_AT_ONCE void keep (Memory& s, const Rows& y) noexcept
    {
        const Quad four = Quad::all (4.0 / 3.0), third = Quad::all (-1.0 / 3.0);
        mulAdd (y.low, four, Quad::load (s.last) * third).store (s.past);       y.low.store (s.last);
        mulAdd (y.high, four, Quad::load (s.last + 4) * third).store (s.past + 4); y.high.store (s.last + 4);
    }

private:
    static constexpr int kNodes = 6, kDrive = 5, kInto = 6, kConstant = 7, kSources = 8;
    struct End { int a = ground, b = ground; double g = 0.0; };
    MR_AT_ONCE void more (Rows& y, int source, double x) const noexcept
    {
        const auto& c = column_[(size_t) source]; const Quad f = Quad::all (x);
        y.low = mulAdd (Quad::load (c.data()), f, y.low); y.high = mulAdd (Quad::load (c.data() + 4), f, y.high);
    }
    void add (int node, int source, double x) noexcept { if (node >= 0) m_[(size_t) node][(size_t) (kNodes + source)] += x; }
    void join (int a, int b, double g) noexcept
    {
        const auto one = [&] (int n, int far)
        {
            if (n == driven) own_ += g;
            if (n < 0) return;
            m_[(size_t) n][(size_t) n] += g;
            if (far >= 0) m_[(size_t) n][(size_t) far] -= g;
            if (far == driven) { m_[(size_t) n][kNodes + kDrive] += g; pull_[(size_t) n] += g; }
        };
        one (a, b); one (b, a);
    }
    double rate_ = 1.0, own_ = 0.0;
    int caps_ = 0;
    std::array<std::array<double, kNodes + kSources>, kNodes> m_ {};
    std::array<double, kNodes> pull_ {};
    std::array<End, 5> ends_ {};
    alignas (32) std::array<std::array<double, 8>, kSources> column_ {};
};

// A high-pass of a coupling capacitor and the resistor behind it.
struct Coupling
{
    double k = 0.0;
    void set (double rate, double seconds) noexcept { const double g = 0.5 / (rate * seconds); k = g / (1.0 + g); }
    MR_AT_ONCE double high (double x, double& s) const noexcept { const double v = (x - s) * k, y = v + s; s = y + v; return x - y; }
};
} // namespace mr::drive
