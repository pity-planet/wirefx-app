#pragma once
// A piece of a pedal between two bends: resistors, capacitors, pots and amplifiers of any size as one matrix,
// worked out again only when a pot moves. One device that bends may hang in it; what it takes is given back as a
// current, so that the piece and the device are solved together:
//
//   step = net.open (state, volts);  i = the device, from what it senses and how far that falls per ampere;  net.close (state, step, i)
//
// The capacitors take the trapezoidal rule. Nothing in here allocates.

#include "Four.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>

namespace mr::drive
{
class Linear
{
public:
    static constexpr int kCaps = 16, kSenses = 8, kRows = kCaps + kSenses, kCols = kCaps + 3, kSize = 40, kInside = 31;
    struct State { alignas (32) double h[kCaps] {}; };
    struct Step  { alignas (32) double y[kRows]; };

    // --- parts. Node 0 is ground; the others are numbers from 1 to 27 that the caller chooses.
    void start() noexcept { *this = Linear(); }
    int  r (int a, int b, double ohms) noexcept     { see (a, b); parts_[(size_t) numParts_] = { a, b, 1.0 / ohms }; return numParts_++; }
    int  c (int a, int b, double farads) noexcept   { see (a, b); caps_[(size_t) numCaps_] = { a, b, farads }; return numCaps_++; }
    void ideal (int plus, int minus, int out) noexcept { see (plus, minus); see (out, 0); ideals_[(size_t) numIdeals_++] = { plus, minus, out }; }
    // An amplifier with a gain of `dc` that falls to one at `gbw`. 
    void amp (int plus, int minus, int out, double gbw, double dc = 1.0e5) noexcept
    {
        constexpr double farads = 1.0e-9; const int inside = kInside - numAmps_, unused = c (inside, 0, farads); (void) unused; const double slope = 2.0 * 3.14159265358979 * gbw * farads;
        amps_[(size_t) numAmps_++] = { plus, minus, inside, slope }; r (inside, 0, dc / slope); ideal (inside, out, out);
    }
    void source (int at) noexcept                   { see (at, 0); sources_[(size_t) numSources_++] = at; }
    int  sense (int a, int b = 0) noexcept          { see (a, b); senses_[(size_t) numSenses_] = { a, b }; return numSenses_++; }
    void device (int from, int to) noexcept         { see (from, to); from_ = from; to_ = to; }  // its current leaves the piece at `from` and comes back at `to`
    void set (int part, double ohms) noexcept       { auto& p = parts_[(size_t) part]; const double g = 1.0 / ohms; if (g != p.value) { p.value = g; stale_ = true; } }
    void setCap (int cap, double farads) noexcept   { auto& p = caps_[(size_t) cap]; if (farads != p.value) { p.value = farads; stale_ = true; } }
    // A pot: `share` of the track lies between low and wiper. The two parts have to follow each other.
    int  pot (int low, int wiper, int high, double ohms) noexcept { const int at = r (low, wiper, 0.5 * ohms); r (wiper, high, 0.5 * ohms); return at; }
    void turn (int pot, double ohms, double share) noexcept { set (pot, 1.0 + ohms * share); set (pot + 1, 1.0 + ohms * (1.0 - share)); }

    // --- running
    void at (double sampleRate) noexcept            { rate_ = sampleRate; stale_ = true; }
    void work() noexcept                            { if (stale_) { stale_ = false; solve (m_, 2.0 * rate_); } }
    double sensed (const Step& s, int sense) const noexcept { return s.y[numCaps_ + sense]; }
    double follows (int sense) const noexcept       { return m_[(size_t) numCaps_].y[numCaps_ + sense]; }                   // volts per volt of the first source
    double falls (int sense) const noexcept         { return -m_[(size_t) (numCaps_ + numSources_)].y[numCaps_ + sense]; }   // volts per ampere of the device

    Step open (const State& s, double u, double v = 0.0) const noexcept
    {
        Step r; const double in[2] { u, v };
        for (int i = 0; i < numCaps_ + numSenses_; i += 4)
        {
            Four sum = Four::all (0.0); for (int j = 0; j < numCaps_; ++j) sum = sum.plus (Four::load (m_[(size_t) j].y + i), Four::all (s.h[j]));
            for (int j = 0; j < numSources_; ++j) sum = sum.plus (Four::load (m_[(size_t) (numCaps_ + j)].y + i), Four::all (in[j])); sum.store (r.y + i);
        }
        return r;
    }
    void close (State& s, Step& r, double amperes = 0.0) const noexcept
    {
        if (amperes != 0.0) { const double* const col = m_[(size_t) (numCaps_ + numSources_)].y; for (int i = 0; i < numCaps_ + numSenses_; i += 4) Four::load (r.y + i).plus (Four::load (col + i), Four::all (amperes)).store (r.y + i); }
        for (int i = 0; i < numCaps_; i += 4) Four::load (r.y + i).store (s.h + i);
    }
    double run (State& s, double u, double v = 0.0) const noexcept { Step r = open (s, u, v); close (s, r); return sensed (r, 0); }

    // An amplifier that has reached its supply: the current that keeps the voltage at `sense` between the two, with the device at the capacitor that amp() made
    // (carrier() for the first one). `amperes` is what flows there anyway.
    double kept (const Step& s, int sense, double low, double high, double amperes = 0.0) const noexcept
    {
        const double open = sensed (s, sense), by = falls (sense), v = open - by * amperes; return v > high ? (open - high) / by : v < low ? (open - low) / by : amperes;
    }
    static constexpr int carrier() noexcept { return kInside; }

    // The state of rest with fixed voltages at the sources. `law` as in run: takes the step and this net's falls through `at`.
    template <class Law> void rest (State& s, double u, double v, Law&& law) const noexcept
    {
        Matrix dc {}; solve (dc, 0.0); const double in[2] { u, v }; double y[kRows] {}, falling[kSenses] {};
        for (int j = 0; j < numSources_; ++j) for (int i = 0; i < numCaps_ + numSenses_; ++i) y[i] += dc[(size_t) (numCaps_ + j)].y[i] * in[j];
        const auto& own = dc[(size_t) (numCaps_ + numSources_)];
        for (int i = 0; i < numSenses_; ++i) falling[i] = -own.y[numCaps_ + i];
        const double amperes = law (y + numCaps_, falling);
        for (int i = 0; i < numCaps_; ++i) s.h[i] = 2.0 * rate_ * caps_[(size_t) i].value * (y[i] + own.y[i] * amperes);
    }

private:
    struct Part { int a = 0, b = 0; double value = 0.0; }; struct Ideal { int plus = 0, minus = 0, out = 0; }; struct Slope { int plus = 0, minus = 0, to = 0; double value = 0.0; };
    using Matrix = std::array<Step, kCols>;
    void see (int a, int b) noexcept { used_[(size_t) a] = used_[(size_t) b] = true; }

    // Columns: capacitors, sources, the device. Rows: capacitors (what they keep for the next step; at rest their voltage), then what is sensed.
    void solve (Matrix& out, double twice) const noexcept
    {
        double m[kSize][kSize + kCols] {}; int place[kInside + 1] {}; int n = 0; for (int i = 1; i <= kInside; ++i) if (used_[(size_t) i]) place[i] = n++; else place[i] = -1; place[0] = -1;
        const int nodes = n; n += numSources_ + numIdeals_; const int cols = numCaps_ + numSources_ + 1;
        const auto add = [&] (int a, int b, double g) { const int i = place[a], j = place[b]; if (i >= 0) m[i][i] += g; if (j >= 0) m[j][j] += g; if (i >= 0 && j >= 0) { m[i][j] -= g; m[j][i] -= g; } };
        for (int i = 0; i < nodes; ++i) m[i][i] = 1.0e-12;
        for (int i = 0; i < numParts_; ++i) add (parts_[(size_t) i].a, parts_[(size_t) i].b, parts_[(size_t) i].value);
        for (int i = 0; i < numCaps_; ++i) { const auto& q = caps_[(size_t) i]; add (q.a, q.b, twice * q.value); if (place[q.a] >= 0) m[place[q.a]][n + i] += 1.0; if (place[q.b] >= 0) m[place[q.b]][n + i] -= 1.0; }
        for (int i = 0; i < numAmps_; ++i) { const auto& q = amps_[(size_t) i]; const int to = place[q.to]; if (place[q.plus] >= 0) m[to][place[q.plus]] -= q.value; if (place[q.minus] >= 0) m[to][place[q.minus]] += q.value; }
        for (int i = 0; i < numSources_; ++i) { const int at = place[sources_[(size_t) i]], row = nodes + i; m[at][row] = 1.0; m[row][at] = 1.0; m[row][n + numCaps_ + i] = 1.0; }
        for (int i = 0; i < numIdeals_; ++i) { const auto& q = ideals_[(size_t) i]; const int row = nodes + numSources_ + i; m[place[q.out]][row] = 1.0; if (place[q.plus] >= 0) m[row][place[q.plus]] += 1.0; if (place[q.minus] >= 0) m[row][place[q.minus]] -= 1.0; }
        const int last = n + numCaps_ + numSources_; if (place[from_] >= 0) m[place[from_]][last] -= 1.0; if (place[to_] >= 0) m[place[to_]][last] += 1.0;
        for (int i = 0; i < n; ++i)
        {
            int best = i; for (int j = i + 1; j < n; ++j) if (std::abs (m[j][i]) > std::abs (m[best][i])) best = j;
            if (best != i) for (int k = i; k < n + cols; ++k) std::swap (m[i][k], m[best][k]);
            const double over = m[i][i] != 0.0 ? 1.0 / m[i][i] : 0.0; for (int k = i; k < n + cols; ++k) m[i][k] *= over;
            for (int j = i + 1; j < n; ++j) if (const double f = m[j][i]; f != 0.0) for (int k = i; k < n + cols; ++k) m[j][k] -= f * m[i][k];
        }
        for (int i = n - 1; i > 0; --i) for (int j = 0; j < i; ++j) if (const double f = m[j][i]; f != 0.0) for (int k = n; k < n + cols; ++k) m[j][k] -= f * m[i][k];
        const auto volts = [&] (int a, int b, int col) { return (place[a] >= 0 ? m[place[a]][n + col] : 0.0) - (place[b] >= 0 ? m[place[b]][n + col] : 0.0); };
        for (int k = 0; k < cols; ++k)
        {
            for (int i = 0; i < numCaps_; ++i) { const auto& q = caps_[(size_t) i]; const double v = volts (q.a, q.b, k); out[(size_t) k].y[i] = twice > 0.0 ? 2.0 * twice * q.value * v - (i == k ? 1.0 : 0.0) : v; }
            for (int i = 0; i < numSenses_; ++i) out[(size_t) k].y[numCaps_ + i] = volts (senses_[(size_t) i].first, senses_[(size_t) i].second, k);
        }
    }

    std::array<Part, 40> parts_ {}; std::array<Part, kCaps> caps_ {}; std::array<Ideal, 8> ideals_ {}; std::array<Slope, 4> amps_ {}; std::array<int, 2> sources_ {}; std::array<std::pair<int, int>, kSenses> senses_ {};
    std::array<bool, kInside + 1> used_ {};
    int numParts_ = 0, numCaps_ = 0, numIdeals_ = 0, numAmps_ = 0, numSources_ = 0, numSenses_ = 0, from_ = 0, to_ = 0;
    double rate_ = 192000.0; bool stale_ = true;
    Matrix m_ {};
};

// --- devices, each solved with the piece it hangs in: `open` volts across it without its current, `falls` volts less per ampere ---------------

// e to the x, good to eight digits.
inline double quickExp (double x) noexcept
{
    // Adding 1.5 times 2 to the 52nd rounds to a whole number and leaves it in the last bits.
    constexpr double whole = 6755399441055744.0; x = x > -600.0 ? (x < 600.0 ? x : 600.0) : -600.0; const double shifted = x * 1.4426950408889634 + whole, k = shifted - whole, r = x - k * 0.6931471805599453;
    const double e = 1.0 + r * (1.0 + r * (0.5 + r * (1.0 / 6.0 + r * (1.0 / 24.0 + r * (1.0 / 120.0 + r * (1.0 / 720.0 + r * (1.0 / 5040.0)))))));
    return e * std::bit_cast<double> ((std::bit_cast<std::int64_t> (shifted) + 1023) << 52);
}
// The natural logarithm to three digits: a place to begin from.
inline double roughLog (double x) noexcept
{
    const auto bits = std::bit_cast<std::int64_t> (x); const double m = std::bit_cast<double> ((bits & 0x000fffffffffffffLL) | 0x3ff0000000000000LL), z = (m - 1.0) / (m + 1.0), zz = z * z;
    return (double) ((bits >> 52) - 1023) * 0.6931471805599453 + 2.0 * z * (1.0 + zz * (1.0 / 3.0 + 0.2 * zz));
}
// Diodes to one side and to the other: a pair, or two different strings back to back.
struct Diodes { double isUp = 2.52e-9, slopeUp = 1.752 * 0.02585, isDown = 2.52e-9, slopeDown = 1.752 * 0.02585; };
// Such diodes in a piece. The voltage across them follows from the open voltage in closed form but for w + ln w = x, which takes two steps of Newton.
class Clipper
{
public:
    struct Memory { double open = 0.0, area = 0.0; int fit = 0; };
    // Again whenever the piece was worked out anew. `falls`: volts per ampere.
    void fit (double falls, const Diodes& d) noexcept
    {
        if (falls == falls_ && d.isDown == lost_[1] / std::max (falls, 1.0e-30)) return;
        falls_ = falls; ++fit_; lost_[0] = falls * d.isUp; lost_[1] = falls * d.isDown; slope_[0] = d.slopeUp; slope_[1] = d.slopeDown; for (int i = 0; i < 2; ++i) { from_[i] = std::log (lost_[i] / slope_[i]); over_[i] = 1.0 / slope_[i]; }
    }
    double amps (double open) const noexcept { double v = 0.0; (void) area (open, v); return (open - v) / falls_; }
    // The mean over the step and not its end: much less of a sharp bend folds back. The integral of the voltage over the open voltage has a closed form.
    // `open` as it stands at the end of the step, `middle` with the source of the piece at its mean over the step: everything behind then hears means alike.
    double mean (Memory& m, double open, double middle) const noexcept
    {
        double v = 0.0; if (m.fit != fit_) { m.fit = fit_; m.area = area (m.open, v); }
        const double now = area (open, v), way = open - m.open, mean = std::abs (way) > 1.0e-6 ? (now - m.area) / way : v; m.open = open; m.area = now; return (middle - mean) / falls_;
    }
private:
    double area (double open, double& across) const noexcept
    {
        const int side = open >= 0.0 ? 0 : 1; const double p = std::abs (open), a = slope_[side], lost = lost_[side], x = from_[side] + (p + lost) * over_[side];
        double w = x < -3.3 ? quickExp (x) : x < 8.0 ? 0.63136 + x * (0.36319 + x * (0.047755 - 0.0013143 * x)) : x - roughLog (x);
        // One step is enough where the beginning is near: the area below stands still at the solution, so what is left counts squared.
        for (int k = x > -3.3 && x < 8.0 ? 0 : 1; k < 2; ++k) { const double e = quickExp (x - w); w -= (w - e) / (1.0 + e); }
        const double v = p + lost - a * w; across = side == 0 ? v : -v; return v * p - 0.5 * v * v - (a * (a * w - lost) - lost * v);
    }
    double falls_ = 0.0, lost_[2] { 1.0, 1.0 }, slope_[2] { 1.0, 1.0 }, from_[2] {}, over_[2] { 1.0, 1.0 }; int fit_ = 0;
};

// A small MOSFET (BS170, 2N7000: k = 0.2 A/V2, threshold 2.1 V) between drain and source. Square law above the knee and below it: both have a
// root in closed form, so that nothing is iterated.
inline double mosAmps (double gate, double drain, double gateFalls, double drainFalls) noexcept
{
    constexpr double k = 0.2, threshold = 2.1; const double a = gate - threshold;
    if (a <= 0.0 || drain <= 0.0) return 0.0;
    const double x = gateFalls > 1.0e-6 ? (std::sqrt (1.0 + 2.0 * k * gateFalls * a) - 1.0) / (k * gateFalls) : a, i = 0.5 * k * x * x;
    if (drain - drainFalls * i >= x) return i;
    const double share = gateFalls / drainFalls, b = k * (a - share * drain) + 1.0 / drainFalls, c = drain / drainFalls;
    const double d = 2.0 * c / (b + std::sqrt (std::max (0.0, b * b + 4.0 * k * (share - 0.5) * c)));
    return (drain - d) / drainFalls;
}

// The same as a mean over the step: three places on the way, or eight where it bends.
struct MosMemory { double gate = 0.0, drain = 0.0, amps = 0.0; };
inline double mosMean (MosMemory& m, double gate, double drain, double gateFalls, double drainFalls) noexcept
{
    const double g = gate - m.gate, d = drain - m.drain, now = mosAmps (gate, drain, gateFalls, drainFalls), middle = mosAmps (m.gate + 0.5 * g, m.drain + 0.5 * d, gateFalls, drainFalls);
    double mean = (m.amps + 4.0 * middle + now) / 6.0;
    if (std::abs (m.amps + now - 2.0 * middle) * drainFalls > 0.02) { mean = 0.0; for (int k = 0; k < 8; ++k) { const double t = 0.125 * (k + 0.5); mean += 0.125 * mosAmps (m.gate + t * g, m.drain + t * d, gateFalls, drainFalls); } }
    m = { gate, drain, now }; return mean;
}
} // namespace mr::drive
