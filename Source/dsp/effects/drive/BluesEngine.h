#pragma once
// The BOSS BD-2 and its relatives, solved four times faster than in Net.
//
// Net solves any circuit; these pedals are always the same one with other values: a source
// follower, two "discrete op-amps" (a pair of JFETs and a PNP transistor), a passive network
// with diodes between them, a passive tone control behind them, and a last op-amp whose
// gyrator lifts the lows. Written out by hand each part has one or two unknowns.
//
// The netlist stays the reference: PedalEffect prepares it, gives the resting voltages, and
// DriveTestBlues compares the two. What is simplified against the complete netlist:
//   - the tone network feels the first stage at once, the first stage feels the network's
//     current one step (2.6 us) late;
//   - both JFETs of a pair have the drain voltage they have at rest (channel-length modulation);
//   - the last op-amp is ideal between its rails, the output follower is a gain of 0.992.
//
// Between two steps the capacitors follow the second-order backward formula (BDF2). It does not
// ring when a stage runs into its supply.

#include "Four.h"
#include "Parts.h"
#include "Pedal.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace mr::drive::blues
{
// --- values ------------------------------------------------------------------------

struct StageParts { double feedback, track, leg, legCap, miller; };              // ohms, farads
struct DiodeParts { double is1, n1, is2, n2; };                                  // k to ground, ground to k; n of the whole string

// One pedal in one position of its switch. Names as in the traced schematic of the BD-2.
struct Values
{
    double supply = 8.4;                                                         // behind the filter transistor; half of it is the reference
    double inputCap = 47e-9, sourceAmps = 0.0;                                   // C14; 0: a 10k resistor at the source of the input JFET, else a current source
    StageParts first { 22e3, 250e3, 1.5e3, 150e-9, 47e-12 }, second { 33e3, 250e3, 2.2e3, 1e-6, 100e-12 };
    double firstCap = 47e-12, secondCap = 100e-12;                               // across the feedback: C23, C25
    double bright = 330e3, brightCap = 220e-12, slope = 100e3, bassCap = 100e-9, midCap = 47e-9, bass = 1e6, mid = 15e3; // R37 C26 R38 C34 C35 R50 R51
    double flat = 0.0, flatCap = 0.0;                                            // the BD-2W's 10k across the bass resistor, with its two capacitors
    DiodeParts diodes { 2.52e-9, 2.0 * 1.752, 2.52e-9, 2.0 * 1.752 };            // D7 to D10
    double couple = 2.2e-9;                                                      // C27
    double pass = 5.6e3, passCap = 6.8e-9, shunt = 5.6e-9, high = 18e-9, low = 18e-9; // R26 C17 C19 C100 C101
    double lift = 1.2e3, liftCap = 56e-9, baseCap = 56e-9;                       // R21 C9 C16: the gyrator
    double railHigh = 7.4, railLow = 1.0;                                        // of the last op-amp: a volt from either supply, as the NJM4558 is specified
    double lastGain = 1.0;                                                       // a discrete one gives a little more than it gets: its tail is a resistor
};

// --- small tools -------------------------------------------------------------------

// exp() to nine digits, without a table or a call. Adding 1.5 * 2^52 rounds and leaves the
// whole number in the last bits.
inline double fastExp (double x) noexcept
{
    if (! (x > -600.0 && x < 600.0)) x = x > 0.0 ? 600.0 : -600.0;
    constexpr double shift = 6755399441055744.0;
    const double t = x * 1.4426950408889634 + shift, r = x - (t - shift) * 0.6931471805599453, r2 = r * r;
    const double high = (r * 2.48015873015873e-5 + 0.0001984126984126984) * r2 + (r * 0.001388888888888889 + 0.008333333333333333);
    const double low = (r * 0.041666666666666664 + 0.16666666666666666) * r2 + (r * 0.5 + 1.0);
    const double p = (r2 * r2 * high + low) * r + 1.0;
    return p * std::bit_cast<double> ((std::bit_cast<long long> (t) + 1023) << 52);
}

// A passive network of resistors and capacitors with at most one driven node and one node
// into which an unknown current flows. step 1: everything the capacitors say; step 2: plus
// the driving voltage and the current, once they are known.
class Passive
{
public:
    static constexpr int kCaps = 5, kRows = 8, kNodes = 6;
    // node numbers from 0; kGround and kDrive are known voltages
    static constexpr int kGround = -1, kDrive = -2;

    void begin (double rate) noexcept { rate_ = 1.5 * rate; caps_ = 0; for (auto& r : g_) r.fill (0.0); bias_.fill (0.0); driveG_ = 0.0; driveNode_.fill (0.0); }
    void resistor (int a, int b, double ohms) noexcept { conduct (a, b, 1.0 / ohms); }
    void capacitor (int a, int b, double farads) noexcept
    {
        const double g = rate_ * farads;
        conduct (a, b, g);
        capA_[(size_t) caps_] = a; capB_[(size_t) caps_] = b; capG_[(size_t) caps_] = g; ++caps_;
    }
    // Rows: the capacitors' voltages first, then the outputs: voltages of nodes, and last the
    // current drawn from the driven node.
    // An unknown current flows into `injected`, a share of it into another node; a known one, `bias`, into the first.
    void finish (int nodes, std::initializer_list<int> outputs, int injected, int injectedToo = kGround, double share = 0.0, double bias = 0.0) noexcept
    {
        // inverse of the node matrix
        double m[kNodes][2 * kNodes] {};
        for (int i = 0; i < nodes; ++i) { for (int j = 0; j < nodes; ++j) m[i][j] = g_[(size_t) i][(size_t) j]; m[i][nodes + i] = 1.0; m[i][i] += 1.0e-12; }
        for (int c = 0; c < nodes; ++c)
        {
            int p = c; for (int r = c + 1; r < nodes; ++r) if (std::abs (m[r][c]) > std::abs (m[p][c])) p = r;
            for (int k = 0; k < 2 * nodes; ++k) std::swap (m[c][k], m[p][k]);
            const double f = 1.0 / m[c][c]; for (int k = 0; k < 2 * nodes; ++k) m[c][k] *= f;
            for (int r = 0; r < nodes; ++r) if (r != c) { const double q = m[r][c]; if (q != 0.0) for (int k = 0; k < 2 * nodes; ++k) m[r][k] -= q * m[c][k]; }
        }
        const auto inv = [&] (int r, int c) { return r < 0 || c < 0 ? 0.0 : m[r][nodes + c]; };
        // node voltage per volt of a source column
        const auto column = [&] (double* out, auto&& currentInto, double drive)
        {
            double v[kNodes] {}, into[kNodes] {};
            for (int i = 0; i < nodes; ++i) into[i] = currentInto (i) + drive * driveNode_[(size_t) i];
            for (int i = 0; i < nodes; ++i) for (int j = 0; j < nodes; ++j) v[i] += inv (i, j) * into[j];
            const auto at = [&] (int n) { return n == kGround ? 0.0 : (n == kDrive ? drive : v[n]); };
            int row = 0;
            for (int c = 0; c < caps_; ++c) out[row++] = at (capA_[(size_t) c]) - at (capB_[(size_t) c]);
            for (int o : outputs) out[row++] = at (o);
            double draw = driveG_ * drive; for (int i = 0; i < nodes; ++i) draw -= driveNode_[(size_t) i] * v[i];
            out[row] = draw;
            for (int r = row + 1; r < kRows; ++r) out[r] = 0.0;
            return row;
        };
        for (int c = 0; c < caps_; ++c)
        {
            const int a = capA_[(size_t) c], b = capB_[(size_t) c]; const double g = capG_[(size_t) c];
            double* to = history_[(size_t) c].data();
            column (to, [&] (int i) { return (i == a ? g : 0.0) - (i == b ? g : 0.0); }, 0.0);
            draw = caps_ + (int) outputs.size();
            to[draw] += (a == kDrive ? -g : 0.0) + (b == kDrive ? g : 0.0); // the capacitor itself hangs on the driven node
        }
        for (int c = caps_; c < kCaps; ++c) history_[(size_t) c].fill (0.0);
        column (drive_.data(), [] (int) { return 0.0; }, 1.0);
        column (inject_.data(), [&] (int i) { return (i == injected ? 1.0 : 0.0) + (i == injectedToo ? share : 0.0); }, 0.0);
        column (bias_.data(), [&] (int i) { return i == injected ? bias : 0.0; }, 0.0);
        first = caps_;
    }

    struct State { std::array<double, kCaps> hist {}, last {}; void rest (int c, double v) noexcept { hist[(size_t) c] = last[(size_t) c] = v; } };
    using Rows = std::array<double, kRows>;

    void open (const State& s, Rows& y) const noexcept
    {
        Four lo = Four::load (bias_.data()), hi = Four::load (bias_.data() + 4);
        for (int c = 0; c < caps_; ++c)
        {
            const Four h = Four::all (s.hist[(size_t) c]); const double* column = history_[(size_t) c].data();
            lo = lo.plus (Four::load (column), h); hi = hi.plus (Four::load (column + 4), h);
        }
        lo.store (y.data()); hi.store (y.data() + 4);
    }
    void addDrive (Rows& y, double v) const noexcept  { more (y, drive_, v); }
    void addInject (Rows& y, double i) const noexcept { more (y, inject_, i); }
    double driveAt (int row) const noexcept { return drive_[(size_t) row]; }
    double injectAt (int row) const noexcept { return inject_[(size_t) row]; }
    void keep (State& s, const Rows& y) const noexcept
    {
        for (int c = 0; c < caps_; ++c) { const double v = y[(size_t) c]; s.hist[(size_t) c] = (4.0 * v - s.last[(size_t) c]) * (1.0 / 3.0); s.last[(size_t) c] = v; }
    }

    int first = 0, draw = 0;                      // rows of the first output and of the current drawn

private:
    static void more (Rows& y, const Rows& column, double x) noexcept
    {
        const Four f = Four::all (x);
        Four::load (y.data()).plus (Four::load (column.data()), f).store (y.data());
        Four::load (y.data() + 4).plus (Four::load (column.data() + 4), f).store (y.data() + 4);
    }
    void conduct (int a, int b, double g) noexcept
    {
        const auto one = [&] (int n, int far)
        {
            if (n < 0) return;
            g_[(size_t) n][(size_t) n] += g;
            if (far >= 0) g_[(size_t) n][(size_t) far] -= g;
            if (far == kDrive) driveNode_[(size_t) n] += g;
        };
        one (a, b); one (b, a);
        if (a == kDrive || b == kDrive) driveG_ += g;
    }
    double rate_ = 1.0, driveG_ = 0.0;
    int caps_ = 0;
    std::array<std::array<double, kNodes>, kNodes> g_ {};
    std::array<double, kNodes> driveNode_ {};
    std::array<int, kCaps> capA_ {}, capB_ {};
    std::array<double, kCaps> capG_ {};
    alignas (32) std::array<Rows, kCaps> history_ {};
    alignas (32) Rows drive_ {}, inject_ {}, bias_ {};
};

// --- a discrete op-amp ----------------------------------------------------------------

struct Counters { long long steps = 0, iterations = 0, failures = 0; int most = 0; };

class Stage
{
public:
    struct State { double p = 0.65, i = 4.2, dp = 0.0, di = 0.0, hm = 0.0, lm = 0.0, hf = 0.0, lf = 0.0, hg = 0.0, lg = 0.0; };

    void values (const StageParts& s, double across, double rate, double supply) noexcept
    {
        supply_ = supply; middle_ = 0.5 * supply;
        parts_ = s; gm_ = 1.5 * rate * s.miller; gcf_ = 1.5 * rate * across; gcg_ = 1.5 * rate * s.legCap; gleg_ = 1.0 / (s.leg + 1.0 / gcg_); legShare_ = gleg_ / gcg_;
    }
    void gain (double share) noexcept { gf_ = 1.0 / (parts_.feedback + parts_.track * share + 1.0); tie(); }

    // The gate voltage of the input and the load on the output (a conductance and a current into it).
    double run (double c, double gload, double jload, State& s, Counters& count) const noexcept
    {
        const double h0 = (gleg_ * s.hg - gcf_ * s.hf) * norm_;
        double p = s.p + s.dp, i = s.i + s.di;
        i = std::min (i, std::max (s.i, supply_ + 0.6 - p)); // not beyond the supply: from there the way back is long
        solve (c, share_, h0, gm_, s.hm, gcf_ * s.hf, gl_ + gload, jload, p, i, count);
        s.dp = p - s.p; s.di = i - s.i;
        if (std::abs (s.dp) > 0.004) s.dp = s.di = 0.0; // round a corner the way back is no guide
        s.p = p; s.i = i;
        const double h = share_ * i + h0, vm = i - supply_ + p, vf = i - h, vg = s.hg + legShare_ * (h - s.hg);
        s.hm = (4.0 * vm - s.lm) * (1.0 / 3.0); s.lm = vm;
        s.hf = (4.0 * vf - s.lf) * (1.0 / 3.0); s.lf = vf;
        s.hg = (4.0 * vg - s.lg) * (1.0 / 3.0); s.lg = vg;
        return i;
    }
    // Resting state with 4.2 V at the gate.
    void settle (State& s) const noexcept
    {
        s = {}; Counters c; double p = 0.65, i = middle_;
        for (int k = 0; k < 50; ++k) solve (middle_, 1.0, 0.0, 0.0, 0.0, 0.0, gl_, 0.0, p, i, c);
        s.p = p; s.i = i; s.hm = s.lm = i - supply_ + p; s.hg = s.lg = i;
    }

private:
    void tie() noexcept { norm_ = 1.0 / (gf_ + gcf_ + gleg_); share_ = (gf_ + gcf_) * norm_; }

    void solve (double c, double a, double b, double gm, double hm, double jf, double gl, double jload, double& pInOut, double& iInOut, Counters& count) const noexcept
    {
        double p = pInOut, i = iInOut;
        const double A = c + kPinch, gfb = gf_ + (a < 1.0 ? gcf_ : 0.0);
        double before = 0.0, damp = 1.0;
        int n = 0;
        for (; n < 40; ++n)
        {
            // the tail of the pair: which part of its current the input takes
            const double h = a * i + b, B = h + kPinch;
            double id, slope;                      // of the input JFET; by the voltage at the other gate
            const double root = 0.25 * kTail * (A + B) + 0.0625 * kTail * kTail - 0.25 * (A - B) * (A - B);
            const double f = 0.5 * (A + B) + 0.25 * kTail - std::sqrt (std::max (root, 0.0)), u = A - f, w = B - f;
            if (root > 0.0 && u > 0.0 && w > 0.0) { id = kBeta * u * u; slope = -2.0 * kBeta * u * w / (u + w + 0.5 * kTail); }
            else if (A > B) { const double x = std::max (A, 0.0); id = (x + 0.5 * kTail - std::sqrt (kTail * x + 0.25 * kTail * kTail)) * (1.0 / kTailOhms); slope = 0.0; }
            else { id = 0.0; slope = 0.0; }

            const double q = i - supply_ + p;      // base to collector, forward when the transistor saturates
            const double ef = kIs * fastExp (p * (1.0 / circuit::kVt)), er = q > 0.2 ? kIs * fastExp (q * (1.0 / circuit::kVt)) : 0.0;
            const double gF = ef * (1.0 / circuit::kVt), gR = er * (1.0 / circuit::kVt);
            const double f1 = p * kDrain + ef * (1.0 / kBf) + er * (1.0 / kBr) + gm * (q - hm) - id;
            const double f2 = ef - er * (1.0 + 1.0 / kBr) - gl * i + jload - gfb * (i - h) + jf - gm * (q - hm);
            const double j11 = kDrain + gF * (1.0 / kBf) + gR * (1.0 / kBr) + gm, j12 = gR * (1.0 / kBr) + gm - slope * a;
            const double j21 = gF - gR * (1.0 + 1.0 / kBr) - gm, j22 = -gR * (1.0 + 1.0 / kBr) - gl - gfb * (1.0 - a) - gm;
            const double det = 1.0 / (j11 * j22 - j12 * j21);
            double dp = (f2 * j12 - f1 * j22) * det, di = (f1 * j21 - f2 * j11) * det;
            // an exponential must not be entered by a long step
            constexpr double soft = 2.0 * circuit::kVt;
            if (dp > soft && p + dp > 0.55) { const double t = (p > 0.55 ? circuit::kVt * std::log1p (dp / circuit::kVt) : std::max (0.55 - p, soft)) / dp; dp *= t; di *= t; }
            const double dq = dp + di;
            if (dq > soft && q + dq > 0.5) { const double t = (q > 0.5 ? circuit::kVt * std::log1p (dq / circuit::kVt) : std::max (0.5 - q, soft)) / dq; dp *= t; di *= t; }
            if (n > 3)                             // to and fro between two places where a JFET lets go
            {
                damp = di * before < 0.0 ? 0.5 * damp : std::min (1.0, 1.4 * damp);
                dp *= damp; di *= damp;
            }
            before = di;
            p += dp; i += di;
            if (std::abs (dp) < 2.0e-5 && std::abs (di) < 2.0e-3) { ++n; break; }
        }
        ++count.steps; count.iterations += n;
        if (n >= count.most) { count.most = n; if (n >= 40) ++count.failures; }
        if (! (std::abs (p) < 1.0e3 && std::abs (i) < 1.0e3)) { p = 0.65; i = middle_; ++count.failures; } // NaN as well
        pInOut = p; iInOut = i;
    }

    // 2SK184-GR and 2SA1335/2SA1049 of Parts.h; the drain voltage at rest is in kBeta
    static constexpr double kPinch = 0.6, kBeta = 0.0045 / (0.6 * 0.6) * (1.0 + 0.01 * 3.4), kTailOhms = 4.7e3, kTail = 1.0 / (kBeta * kTailOhms), kDrain = 1.0 / 2.2e3;
    static constexpr double kIs = 1.0e-14, kBf = 300.0, kBr = 3.0;
    static constexpr double gl_ = 1.0 / 2.2e3;
    StageParts parts_ {};
    double supply_ = 8.4, middle_ = 4.2, gm_ = 0.0, gcf_ = 0.0, gcg_ = 1.0, gleg_ = 0.0, legShare_ = 0.0, gf_ = 1.0e-5, norm_ = 1.0, share_ = 0.0;
};

// --- the pedal ------------------------------------------------------------------------

class Engine
{
public:
    struct State
    {
        double in = 0.0, inLast = 0.0, couple = 0.0, k = 0.0, open = 0.0, follows = 1.0, draw = 0.0, v = 0.6, h18 = 0.0, l18 = 0.0, gate = 4.2, z = 0.0;
        Stage::State one, two;
        Passive::State a, b, g;
        Counters count;
    };

    void prepare (double rate) noexcept { rate_ = rate; }
    void values (const Values& v) noexcept
    {
        v_ = v;
        const double g = 1.5 * rate_;
        g1_ = 1.0 / (v.diodes.n1 * circuit::kVt); g2_ = 1.0 / (v.diodes.n2 * circuit::kVt); mostK_ = 1.5 * std::min (v.diodes.n1, v.diodes.n2) * circuit::kVt;
        supply_ = v.supply; middle_ = 0.5 * v.supply;
        one_.values (v.first, v.firstCap, rate_, supply_); two_.values (v.second, v.secondCap, rate_, supply_);
        inK_ = highpass (1.01e6 * v.inputCap); coupleK_ = highpass (220e3 * 100e-9);
        kSource_ = 1.0 / (10e3 * kBeta); drop_ = v.sourceAmps > 0.0 ? std::sqrt (v.sourceAmps / kBeta) : 0.0;
        // between the stages: nodes k1, l, k, m, n
        a_.begin (rate_);
        a_.resistor (Passive::kDrive, 0, v.bright); a_.capacitor (0, 2, v.brightCap); a_.resistor (Passive::kDrive, 1, v.slope); a_.capacitor (1, 2, v.bassCap);
        a_.capacitor (1, 3, v.midCap); a_.resistor (2, 3, v.bass); a_.resistor (3, Passive::kGround, v.mid); a_.capacitor (2, 4, v.couple); a_.resistor (4, Passive::kGround, 1e6);
        if (v.flat > 0.0) { a_.capacitor (2, 5, v.flatCap); a_.resistor (5, 3, v.flat); }
        a_.finish (v.flat > 0.0 ? 6 : 5, { 2, 4 }, 2);
        // the last op-amp's leg: nodes cc, dd, ee; the emitter gives what the base takes, 301 times
        gyr_.begin (rate_);
        gyr_.capacitor (Passive::kDrive, 0, v.liftCap); gyr_.capacitor (0, 1, v.baseCap); gyr_.resistor (0, 2, v.lift); gyr_.resistor (2, Passive::kGround, 10e3); gyr_.resistor (1, Passive::kGround, 470e3);
        gyr_.finish (3, { 1, 2 }, 2, 1, -1.0 / 301.0, -middle_ / 10e3);
        g24_ = 1.0 / 6.8e3; g18_ = g * 2.2e-9; r24_ = 1.0 / (g24_ + g18_);
        tone (tone_, level_);
    }
    void gain (double share) noexcept { one_.gain (share); two_.gain (share); }
    // Shares of the tracks between their low end and the wiper.
    void tone (double t, double l) noexcept
    {
        tone_ = t; level_ = l;
        // behind the second stage: nodes t, u, u1, w, y, z
        b_.begin (rate_);
        b_.resistor (Passive::kDrive, 0, v_.pass); b_.capacitor (Passive::kDrive, 0, v_.passCap); b_.capacitor (0, Passive::kGround, v_.shunt); b_.capacitor (0, 1, v_.high);
        b_.resistor (1, 3, 10e3 * (1.0 - t) + 1.0); b_.resistor (3, 2, 10e3 * t + 1.0); b_.capacitor (2, Passive::kGround, v_.low);
        b_.resistor (3, 4, 100e3 * (1.0 - l) + 1.0); b_.resistor (4, Passive::kGround, 100e3 * l + 1.0); b_.capacitor (4, 5, 47e-9); b_.resistor (5, Passive::kGround, 470e3);
        b_.finish (6, { 5 }, Passive::kGround);
    }

    void settle (State& s) const noexcept
    {
        s = {};
        s.gate = middle_; s.couple = follow (middle_ + kPinch);
        one_.settle (s.one); two_.settle (s.two);
        const double i = s.one.i, r = s.two.i;
        s.a.rest (0, i); s.a.rest (1, i); s.a.rest (2, i); s.a.rest (3, 0.0); s.a.rest (4, 0.0);
        s.b.rest (0, 0.0); s.b.rest (1, r); s.b.rest (2, r); s.b.rest (3, 0.0); s.b.rest (4, 0.0);
        s.draw = -a_.driveAt (a_.draw) * i;
        // everything of the last stage is counted from 4.2 V
        double ie = 3.0e-4;
        for (int n = 0; n < 200; ++n) { const double v = circuit::kVt * std::log (ie / 1.0e-14 + 1.0), e = middle_ - ie / 301.0 * 470e3 - v; ie = 0.5 * ie + 0.5 * std::max (e, 0.01) / 10e3; s.v = v; }
        const double base = -ie / 301.0 * 470e3, emitter = base - s.v;
        s.g.rest (0, -emitter); s.g.rest (1, emitter - base);
        for (int c = 2; c < Passive::kCaps; ++c) s.g.rest (c, 0.0);
    }

    // One step of the raised rate: volts in, volts behind the last op-amp from 4.2 V.
    double run (State& s, double x) const noexcept
    {
        // input: 47n into 1M, then the source follower
        const double a = high (x, s.in, inK_) * (1.0 / 1.01) + middle_ + kPinch;
        const double c = high (follow (a), s.couple, coupleK_) + middle_;

        const double i = one_.run (c, a_.driveAt (a_.draw), -s.draw, s.one, s.count);

        // the network between the stages and its diodes
        alignas (32) Passive::Rows y;
        a_.open (s.a, y); a_.addDrive (y, i);
        const int kRow = a_.first;
        const double open = y[(size_t) kRow], rth = a_.injectAt (kRow);
        double k = s.k + (open - s.open) * s.follows; // as far as it followed last time
        double amps = 0.0;
        for (int n = 0; n < 30; ++n)
        {
            const double e = fastExp (k * g1_), e1 = v_.diodes.is1 * e, e2 = v_.diodes.is2 * (g1_ == g2_ ? 1.0 / e : fastExp (-k * g2_));
            const double slope = e1 * g1_ + e2 * g2_, follows = 1.0 / (1.0 + rth * slope);
            amps = e1 - e2 - v_.diodes.is1 + v_.diodes.is2;
            const double step = (open - rth * amps - k) * follows;
            s.follows = follows;
            if (std::abs (step) < 2.0e-5) { k += step; amps += slope * step; break; }
            k += std::max (-mostK_, std::min (mostK_, step));
        }
        s.k = k; s.open = open;
        a_.addInject (y, -amps); a_.keep (s.a, y);
        s.draw = y[(size_t) a_.draw] - a_.driveAt (a_.draw) * i;

        // The second stage and the last one work on what the part before them gave one step ago:
        // a delay of 5 us, and the processor can do all three at the same time.
        const double n = s.gate; s.gate = y[(size_t) kRow + 1] + middle_;
        alignas (32) Passive::Rows t;
        b_.open (s.b, t);
        const double r = two_.run (n, b_.driveAt (b_.draw), -t[(size_t) b_.draw], s.two, s.count);
        b_.addDrive (t, r); b_.keep (s.b, t);
        const double z = s.z; s.z = t[(size_t) b_.first];
        return last (s, z * v_.lastGain);
    }

private:
    static constexpr double kPinch = 0.6, kBeta = 0.0045 / (0.6 * 0.6) * (1.0 + 0.01 * 4.0);

    // Source of the input JFET, from its gate and pinch-off voltage together.
    double follow (double a) const noexcept
    {
        if (v_.sourceAmps > 0.0) return std::clamp (a - drop_, 0.0, supply_ - 0.2);
        const double u = std::max (a, 0.0);
        return std::min (u + 0.5 * kSource_ - std::sqrt (kSource_ * u + 0.25 * kSource_ * kSource_), supply_ - 0.1);
    }
    double highpass (double seconds) const noexcept { const double g = 0.5 / (rate_ * seconds); return g / (1.0 + g); }
    static double high (double x, double& s, double k) noexcept { const double v = (x - s) * k, y = v + s; s = y + v; return x - y; }

    double last (State& s, double z) const noexcept
    {
        alignas (32) Passive::Rows y;
        gyr_.open (s.g, y);
        const int row = gyr_.first;
        double aa = z, out = 0.0, leg = 0.0;
        const double gd = gyr_.driveAt (row) - gyr_.driveAt (row + 1), gi = gyr_.injectAt (row) - gyr_.injectAt (row + 1), v0 = y[(size_t) row] - y[(size_t) row + 1];
        double v = s.v, amps = 0.0;
        for (int pass = 0; pass < 2; ++pass)
        {
            const double open = v0 + gd * aa;      // base to emitter without a current; gi is negative
            for (int n = 0; n < 30; ++n)
            {
                const double e = 1.0e-14 * fastExp (v * (1.0 / circuit::kVt)), g = e * (1.0 / circuit::kVt);
                double step = (open + gi * (e - 1.0e-14) - v) / (1.0 - gi * g);
                if (step > 2.0 * circuit::kVt && v + step > 0.5) step = v > 0.5 ? circuit::kVt * std::log1p (step / circuit::kVt) : std::max (0.5 - v, 2.0 * circuit::kVt);
                v += step; amps = e + g * step;
                if (std::abs (step) < 2.0e-5) break;
            }
            leg = y[(size_t) gyr_.draw] + gyr_.driveAt (gyr_.draw) * aa + gyr_.injectAt (gyr_.draw) * amps;
            out = aa + (leg + g18_ * s.h18) * r24_;
            const double hi = v_.railHigh - middle_, lo = v_.railLow - middle_;
            if (out <= hi && out >= lo) break;
            // at a rail the op-amp lets go of its other input: it goes where the network pulls it
            out = std::clamp (out, lo, hi);
            if (pass == 0) aa = (out * (g24_ + g18_) - g18_ * s.h18 - (leg - gyr_.driveAt (gyr_.draw) * aa)) / (g24_ + g18_ + gyr_.driveAt (gyr_.draw));
        }
        s.v = v;
        gyr_.addDrive (y, aa); gyr_.addInject (y, amps); gyr_.keep (s.g, y);
        const double v18 = out - aa; s.h18 = (4.0 * v18 - s.l18) * (1.0 / 3.0); s.l18 = v18;
        return out;
    }

    Values v_;
    Stage one_, two_;
    Passive a_, b_, gyr_;
    double supply_ = 8.4, middle_ = 4.2, rate_ = 384000.0, inK_ = 0.0, coupleK_ = 0.0, kSource_ = 0.0, drop_ = 0.0, g24_ = 0.0, g18_ = 0.0, r24_ = 0.0, g1_ = 1.0, g2_ = 1.0, mostK_ = 0.1, tone_ = 0.5, level_ = 0.3;
};

// --- the block ------------------------------------------------------------------------

// A PedalEffect whose sound comes from the engine above. The circuit behind it is prepared as
// well: it holds the resting voltages, and solveByNet() runs it instead, for the tests.
class BluesEffect : public PedalEffect
{
public:
    // Parameters: gain, tone, level, then a switch if there is more than one set of values.
    BluesEffect (std::shared_ptr<const Pedal> pedal, std::vector<Values> values, std::array<float, 4> defaults)
        : PedalEffect (std::move (pedal)), values_ (std::move (values)), value_ (defaults) { wanted_ = position(); setParameter (0, defaults[0]); }

    void solveByNet (bool yes) noexcept { byNet_ = yes; }
    const Counters& counters() const noexcept { return state_[0].count; }

    void prepare (double sampleRate, int maxBlock) override
    {
        PedalEffect::prepare (sampleRate, maxBlock);
        for (auto& o : over_) o.setFactor (oversampling());
        engine_.prepare (sampleRate * oversampling());
        for (auto& c : couple_) for (auto& f : c) f.set (sampleRate, 1.59);
        for (auto& c : couple_) c[2].set (sampleRate, 2.0);
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        restart();
    }
    void reset() noexcept override { PedalEffect::reset(); restart(); }

    void setParameter (int index, float value) noexcept override
    {
        value_[(size_t) index] = value;
        PedalEffect::setParameter (index, index == 0 ? (float) (10.0 * track (share (value / 10.0))) : value);
        if (index < 3) smooth_[(size_t) index].set (value); else wanted_ = position();
    }

    void process (Block& b) noexcept override
    {
        if (byNet_) { PedalEffect::process (b); return; }
        if (! solved()) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { state_[1] = state_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
        stereo_ = ! same;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--look_ <= 0) { look_ = kLook; controls (false); }
            if (wanted_ != now_ || fade_ < 1.0)
            {
                // The switch changes the circuit: fade out, start from the new resting state, fade in.
                if (wanted_ != now_ && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
                else if (wanted_ != now_) { now_ = wanted_; engine_.values (values_[(size_t) now_]); engine_.settle (state_[0]); state_[1] = state_[0]; }
                else fade_ = std::min (1.0, fade_ + fadeIn_);
            }
            const auto channel = [&] (int c, float x)
            {
                auto& s = state_[c];
                double y = over_[c].process (x * kFullScaleVolts, [&] (double v) { return engine_.run (s, v); });
                for (auto& f : couple_[c]) y = f.high (y);
                return (float) (y * fade_ * (0.9919 / kFullScaleVolts));
            };
            const float l = channel (0, b.left[i]), r = stereo_ ? channel (1, b.right[i]) : l;
            b.left[i] = l; b.right[i] = r;
        }
    }

    // The gain pots: 15 % of the track near mid travel and an even rise from there. The curve
    // between the two tracks of a real one is not printed; this is our assumption. A bend at
    // one point, as the netlists have it, made Gain jump by 8 dB between 5 and 6.
    static double share (double x) noexcept { const double over = std::max (0.0, x - 0.4); return 0.3 * x + 0.7 / 0.36 * over * over; }

private:
    static constexpr int kLook = 32;               // samples between two looks at the knobs
    static double track (double s) noexcept { return s < 0.15 ? s / 0.3 : 0.5 + (s - 0.15) / 1.7; } // where the netlist's pot has this share
    static double level (double x) noexcept { return x < 0.5 ? 0.3 * x : 0.15 + 1.7 * (x - 0.5); }
    int position() const noexcept { return std::clamp ((int) std::lround (value_[3]), 0, (int) values_.size() - 1); }

    void controls (bool snap) noexcept
    {
        bool moved[3] {};
        for (size_t i = 0; i < 3; ++i) { auto& s = smooth_[i]; moved[i] = snap || s.moving(); if (snap) s.snap (value_[i]); else if (moved[i]) s.next(); }
        if (moved[0]) engine_.gain (share (smooth_[0].value() / 10.0));
        if (moved[1] || moved[2]) engine_.tone (smooth_[1].value() / 10.0, level (smooth_[2].value() / 10.0));
    }
    void restart() noexcept
    {
        now_ = wanted_ = position();
        controls (true);
        engine_.values (values_[(size_t) now_]); controls (true);
        engine_.settle (state_[0]); state_[1] = state_[0];
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) for (auto& f : c) f.reset();
        fade_ = 1.0; look_ = 0; stereo_ = false;
    }

    std::vector<Values> values_;
    std::array<float, 4> value_ {};
    Engine engine_;
    Engine::State state_[2];
    dsp::Oversampler over_[2];
    std::array<dsp::OnePole, 3> couple_[2];        // two coupling capacitors, and the one of whatever comes next
    dsp::Smoother smooth_[3];
    double fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int look_ = 0, now_ = 0, wanted_ = 0;
    bool stereo_ = false, byNet_ = false;
};

inline void add (Registry& registry, const Pedal& pedal, std::vector<Values> values)
{
    Registry one;
    pedal.addTo (one);
    const EffectInfo info = one.all().front()->info;
    std::array<float, 4> defaults {};
    for (size_t i = 0; i < std::min<size_t> (4, info.params.size()); ++i) defaults[i] = info.params[i].def;
    const auto shared = std::make_shared<const Pedal> (pedal);
    registry.add ({ info, [shared, values, defaults] { return std::make_unique<BluesEffect> (shared, values, defaults); } });
}
} // namespace mr::drive::blues
