#pragma once
// What the elements of a path are made of: curves, filter sections, resampling, smoothing.

#include "Path.h"

#include "../../core/Dsp.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>

namespace mr::amp { struct TubeConstants; }

namespace mr::amp::path
{
// --- curves without memory ------------------------------------------------------------
// A function of one variable as piecewise cubics whose cells grow with the distance from
// zero, 16 to the octave: the same relative accuracy for a whisper and for a drive of 60 dB.
// With its integral, so that a stage can hand on the mean between two samples instead of
// the instants, which keeps most of the folded harmonics out.
class Curve
{
public:
    void build (const std::function<double (double)>& f, double scale); // allocates; scale: about where it bends
    double at (double x) const noexcept
    {
        double t;
        const Cell& c = find (x, t);
        return c.y + t * (c.a + t * (c.b + t * c.c));
    }
    // Value and slope together.
    void at (double x, double& y, double& s) const noexcept
    {
        double t;
        const Cell& c = find (x, t);
        y = c.y + t * (c.a + t * (c.b + t * c.c));
        s = (c.a + t * (2.0 * c.b + 3.0 * t * c.c)) * (x < 0.0 ? -c.steep : c.steep);
    }
    // Integral from 0 to x.
    double area (double x) const noexcept
    {
        double t;
        const Cell& c = find (x, t);
        const double sum = (c.area[0] + t * c.area[1]) + t * t * (c.area[2] + t * (c.area[3] + t * c.area[4]));
        return std::bit_cast<double> (std::bit_cast<uint64_t> (sum) ^ (std::bit_cast<uint64_t> (x) & 0x8000000000000000ull)); // odd
    }
    // Mean between two inputs whose integrals are known.
    double mean (double from, double to, double before, double now) const noexcept
    {
        const double step = to - from;
        if (std::abs (step) < 1.0e-4 * std::max (scale_ * kFirst, std::abs (to))) return at (0.5 * (from + to));
        return (now - before) / step;
    }

private:
    // The last cell of a side stands for everything beyond the table: straight on at the last value.
    static constexpr int kPerOctave = 16, kDown = 10, kOctaves = 24, kInner = 1 + kPerOctave * kOctaves, kCells = kInner + 1;
    static constexpr double kFirst = 1.0 / (1 << kDown), kEnd = 1 << (kOctaves - kDown);
    struct Cell { double y, a, b, c, area[5], steep; };    // the curve, its integral, 1 / width

    // Cell and place in it. No structure to return: this is where a path spends most of its time.
    const Cell& find (double x, double& t) const noexcept
    {
        const double u = std::abs (x) * inverse_;
        const auto bits = std::bit_cast<uint64_t> (u);
        const int index = (int) (bits >> 48) - ((1023 - kDown) << 4);            // cells from kFirst on
        const Cell* const side = cells_.data() + (int) (std::bit_cast<uint64_t> (x) >> 63) * kCells;
        if ((unsigned) index < (unsigned) (kInner - 1)) { t = std::bit_cast<double> (((bits & 0xFFFFFFFFFFFFull) << 4) | 0x3FF0000000000000ull) - 1.0; return side[index + 1]; }
        if (index < 0) { t = u * (1 << kDown); return side[0]; }
        t = u - kEnd; return side[kInner];
    }
    double scale_ = 1.0, inverse_ = 1.0;
    std::vector<Cell> cells_ = std::vector<Cell> (2 * kCells, Cell {}); // positive side, then negative
};

constexpr int kLongest = 128;                                  // samples an element gets at once
inline void small (double& x) noexcept { if (std::abs (x) < 1.0e-30) x = 0.0; }
// A curve as the mean between two samples. The mean costs treble, cos (w / 2); a little of the
// change since the last one gives it back, which leaves 1 - sin (w / 2)^4: 0.06 dB at 20 kHz.
struct Mean
{
    static constexpr double kDelay = 0.29289321881345248;     // samples, at low frequencies
    static constexpr double kLead = 0.20710678118654752;
    double last = 0.0, area = 0.0, out = 0.0;
    double lead (double y) noexcept { const double z = y + kLead * (y - out); out = y; return z; }
    // A stretch of samples in place, table first: twice as fast as one after the other.
    void run (const Curve& curve, double* x, int n) noexcept
    {
        double u[kLongest + 1], a[kLongest + 1], before = out;
        u[0] = last; a[0] = area;
        for (int i = 0; i < n; ++i) { u[i + 1] = x[i]; a[i + 1] = curve.area (x[i]); }
        for (int i = 0; i < n; ++i) { const double y = curve.mean (u[i], u[i + 1], a[i], a[i + 1]); x[i] = y + kLead * (y - before); before = y; }
        last = u[n]; area = a[n]; out = before;
    }
    // The same with samples that come in two halves: point[i] has the values up to the end of
    // sample i, one or two of them.
    void run (const Curve& curve, const double* at, const int* point, double* x, int n) noexcept
    {
        double a[2 * kLongest + 1], before = out, from = last, sum = area;
        const int all = point[n - 1];
        for (int i = 0; i < all; ++i) a[i] = curve.area (at[i]);
        for (int i = 0, k = 0; i < n; ++i)
        {
            const double first = curve.mean (from, at[k], sum, a[k]);
            const bool halves = point[i] - k == 2;
            const double y = halves ? 0.5 * (first + curve.mean (at[k], at[k + 1], a[k], a[k + 1])) : first;
            k = point[i]; from = at[k - 1]; sum = a[k - 1];
            x[i] = y + kLead * (y - before); before = y;
        }
        last = from; area = sum; out = before;
    }
    // Straight up to the limit, the integral in closed form.
    double corner (double u, double limit) noexcept
    {
        const double step = u - last;
        const double size = std::abs (u), a = size < limit ? 0.5 * size * size : limit * (size - 0.5 * limit);
        const double y = std::abs (step) < 1.0e-6 * limit ? std::clamp (0.5 * (u + last), -limit, limit) : (a - area) / step;
        last = u; area = a;
        return lead (y);
    }
    double straight (double u) noexcept { const double y = 0.5 * (u + last); last = u; return lead (y); } // for a clean path beside a curve
    void calm() noexcept { if (std::abs (last) + std::abs (out) < 1.0e-30) *this = {}; }
};

// Slope 1 at rest. `knee`: up to there it is straight, as a part of the limit; `bend` 2, 3 ..:
// a parabola, a cubic .. from there to the limit, which it reaches with slope 0.
double ceilingCurve (double x, double up, double down, double knee, double bend) noexcept;
// Silicon pair across a resistor: `volts` when `at` volts would stand there without it.
double diodeCurve (double x, double volts, double at) noexcept;
// Common-emitter stage: runs out of current at volts / ratio on one side, saturates at `volts` on the other.
double bipolarCurve (double x, double volts, double ratio, double degeneration) noexcept;

// The plate of a 12AX7 against its grid, from the load line of 100k: output positive for a
// positive grid, slope 1 at rest, limits `down` (the grid begins to conduct) and -`up` (no
// current left). Bias in volts as it would be measured.
struct PlateStage
{
    PlateStage (double up, double down, double bias, double feedbackDb = 0.0);
    double curve (double x) const noexcept;
    double clamp() const noexcept { return clamp_; }        // input at which the grid conducts, in the units of x
    double gain() const noexcept { return slope_; }         // of the bare tube
    bool possible() const noexcept { return possible_; }
private:
    double plate (double grid) const noexcept;              // plate volts for grid volts
    double open (double x) const noexcept;                  // without feedback
    const TubeConstants& tube_;
    double bias_, supply_ = 0.0, rest_ = 0.0, top_ = 0.0, offset_ = 0.0, slope_ = 1.0, clamp_ = 0.0, loop_ = 1.0;
    bool possible_ = false;
};

// --- filters -----------------------------------------------------------------------------
// Second-order section as a state-variable filter with free outputs: it may be turned
// while it plays.
struct Section
{
    double g = 1.0, k = 1.0, low = 1.0, band = 1.0, high = 1.0;
};
// The same with everything multiplied out, for as long as nothing moves: state and output
// from the state before and the input.
struct Still
{
    explicit Still (const Section& s) noexcept
    {
        // High-pass and band-pass output by first state, second state and input.
        const double d = 1.0 / (1.0 + s.g * (s.g + s.k)), h1 = -d * (s.g + s.k), h2 = -d, b1 = 1.0 + s.g * h1, b2 = s.g * h2, bi = s.g * d;
        aa = s.g * h1 + b1;       ab = s.g * h2 + b2;             ax = 2.0 * bi;
        ba = 2.0 * s.g * b1;      bb = 1.0 + 2.0 * s.g * b2;      bx = 2.0 * s.g * bi;
        ya = s.high * h1 + s.band * b1 + s.low * s.g * b1;
        yb = s.high * h2 + s.band * b2 + s.low * (1.0 + s.g * b2);
        yx = s.high * d + s.band * bi + s.low * s.g * bi;
    }
    double aa, ab, ax, ba, bb, bx, ya, yb, yx;
};
// The analogue section with the same response: poles where they belong, zeros such that the
// size agrees at DC, near the corner and at 0.65 of half the rate. Within 0.15 dB up to
// 16 kHz at 44.1 kHz, where the bilinear transform is off by decibels.
Section design (Kind kind, double rate, double hz, double q, double db) noexcept;
Section designFirst (bool lowpass, double rate, double hz) noexcept;

class SectionState
{
public:
    void reset() noexcept { a_ = b_ = 0.0; }
    void calm() noexcept { if (std::abs (a_) + std::abs (b_) < 1.0e-30) a_ = b_ = 0.0; }
    double process (double x, const Section& s, double d) noexcept     // d: 1 / (1 + g (g + k))
    {
        const double hp = (x - (s.g + s.k) * a_ - b_) * d, bp = s.g * hp + a_, lp = s.g * bp + b_;
        a_ = s.g * hp + bp; b_ = s.g * bp + lp;
        return s.high * hp + s.band * bp + s.low * lp;
    }
    double process (double x, const Still& s) noexcept
    {
        const double y = (s.yx * x + s.yb * b_) + s.ya * a_, a = (s.ax * x + s.ab * b_) + s.aa * a_, b = (s.bx * x + s.ba * a_) + s.bb * b_;
        a_ = a; b_ = b;
        return y;
    }
    static void run (SectionState& state, double* x, int n, const Still& s) noexcept
    {
        SectionState z = state;
        for (int i = 0; i < n; ++i) x[i] = z.process (x[i], s);
        state = z;
    }
    // Two channels at once: a recursion waits for itself, so the second one costs little.
    static void run (SectionState& left, SectionState& right, double* x, double* y, int n, const Still& s) noexcept
    {
        SectionState a = left, b = right;
        for (int i = 0; i < n; ++i) { x[i] = a.process (x[i], s); y[i] = b.process (y[i], s); }
        left = a; right = b;
    }
private:
    double a_ = 0.0, b_ = 0.0;
};

// --- resampling ---------------------------------------------------------------------------
// The half-band filters of dsp::Oversampler, for stretches of samples: the elements between
// two resamplings then work one after the other.
class Resampler
{
public:
    void setFactor (int factor) noexcept { stages_ = factor >= 8 ? 3 : (factor >= 4 ? 2 : (factor >= 2 ? 1 : 0)); }
    int factor() const noexcept { return 1 << stages_; }
    void reset() noexcept { u1_.reset(); d1_.reset(); u2_.reset(); d2_.reset(); u3_.reset(); d3_.reset(); }
    void up (const double* in, int count, double* out) noexcept;       // the two may be the same
    void down (const double* in, int count, double* out) noexcept;
    static void up (Resampler& a, Resampler& b, double* x, double* y, int count) noexcept;    // two channels in place, side by side
    static void down (Resampler& a, Resampler& b, double* x, double* y, int count) noexcept;
    static double delay (int factor);                                  // of low frequencies, in samples of the host

private:
    void rise (double x, double* out) noexcept
    {
        double a[2], b[4];
        if (stages_ == 0) { out[0] = x; return; }
        u1_.up (x, a[0], a[1]);
        if (stages_ == 1) { out[0] = a[0]; out[1] = a[1]; return; }
        u2_.up (a[0], b[0], b[1]); u2_.up (a[1], b[2], b[3]);
        if (stages_ == 2) { for (int k = 0; k < 4; ++k) out[k] = b[k]; return; }
        for (int k = 0; k < 4; ++k) u3_.up (b[k], out[2 * k], out[2 * k + 1]);
    }
    double fall (const double* x) noexcept
    {
        double a[2], b[4];
        if (stages_ == 0) return x[0];
        if (stages_ == 1) return d1_.down (x[0], x[1]);
        if (stages_ == 2) for (int k = 0; k < 4; ++k) b[k] = x[k];
        else for (int k = 0; k < 4; ++k) b[k] = d3_.down (x[2 * k], x[2 * k + 1]);
        a[0] = d2_.down (b[0], b[1]); a[1] = d2_.down (b[2], b[3]);
        return d1_.down (a[0], a[1]);
    }
    int stages_ = 0;
    dsp::HalfBand<12> u1_ { 0.02 }, d1_ { 0.02 };
    dsp::HalfBand<5>  u2_ { 0.13 }, d2_ { 0.13 };
    dsp::HalfBand<4>  u3_ { 0.18 }, d3_ { 0.18 };
};

// --- smoothing ------------------------------------------------------------------------------
// A quantity that follows its control within about 15 ms, looked at once per control step.
// Two stages, so that it sets out as gently as it arrives ..
class Glide
{
public:
    void prepare (double stepsPerSecond) noexcept { coef_ = 1.0 - std::exp (-1000.0 / (7.0 * stepsPerSecond)); }
    void aim (double target) noexcept { target_ = target; }
    void snap() noexcept { value_ = first_ = target_; }
    bool step() noexcept                                                // false once it has arrived
    {
        if (value_ == target_ && first_ == target_) return false;
        first_ += coef_ * (target_ - first_);
        value_ += coef_ * (first_ - value_);
        if (std::abs (target_ - value_) + std::abs (target_ - first_) < 1.0e-6 * (1.0 + std::abs (target_))) value_ = first_ = target_;
        return true;
    }
    double value() const noexcept { return value_; }
private:
    double coef_ = 1.0, first_ = 0.0, value_ = 0.0, target_ = 0.0;
};
// .. and a coefficient that walks in a straight line from one step to the next. Every channel
// takes the same walk: it starts from `now` and leaves in `end` where the next stretch starts.
struct Walk
{
    double now = 0.0, step = 0.0, end = 0.0, goal = 0.0;
    void to (double target, double part) noexcept { now = end = goal; goal = target; step = (goal - now) * part; }
    void snap (double target) noexcept { now = end = goal = target; step = 0.0; }
    void commit() noexcept { now = end; }
};
} // namespace mr::amp::path
