#pragma once
// Measuring filters that move: impulses at a steady distance show where the centre is,
// and a second signal keeps the detector busy at the same time.

#include "FilterTestTools.h"

namespace filtertest
{
inline Signal clicks (int n, int apart, double amp, int first = 0) { Signal s ((size_t) n, 0.0f); for (int i = first; i < n; i += apart) s[(size_t) i] = (float) amp; return s; }

// Frequency of the highest point of a short piece, between lo and hi.
inline double centreOf (const Signal& s, double fs, int from, int n, double lo, double hi)
{
    constexpr double step = 0.02;
    const auto level = [&] (double t) { return db (std::abs (transform (s, fs, std::exp (t), from, n))); };
    double best = -1.0e9, x = std::log (lo);
    for (double t = std::log (lo); t < std::log (hi); t += step) { const double v = level (t); if (v > best) { best = v; x = t; } }
    const double a = level (x - step), b = level (x), c = level (x + step);
    return std::exp (x + 0.5 * step * (a - c) / (a - 2.0 * b + c));
}

// The block plays `pilot` once alone and once with small impulses on top. What is left
// of the difference is the filter's answer to the impulses while the pilot moves it.
// Returns the centre for every impulse, in octaves above 1 Hz.
struct Path { double lo = 100.0, hi = 8000.0; int apart = 480; double amp = 1.0e-4; bool right = false; };
inline std::vector<double> trace (Subject& u, const Signal& pilot, const Path& p)
{
    Signal both = pilot;
    for (size_t i = 0; i < both.size(); i += (size_t) p.apart) both[i] += (float) p.amp;
    const Pair alone = u.settle().run (pilot), probed = u.settle().run (both);
    Signal rest (pilot.size());
    for (size_t i = 0; i < rest.size(); ++i) rest[i] = p.right ? probed.r[i] - alone.r[i] : probed.l[i] - alone.l[i];
    std::vector<double> path;
    for (int at = 0; at + p.apart <= (int) rest.size(); at += p.apart) path.push_back (std::log2 (centreOf (rest, u.fs(), at, p.apart, p.lo, p.hi)));
    return path;
}

// First index at which a path passes a value, with the part in between; -1 when never.
inline double crossing (const std::vector<double>& path, double value, size_t from = 0)
{
    for (size_t i = from + 1; i < path.size(); ++i)
    {
        const double a = path[i - 1] - value, b = path[i] - value;
        if (a == 0.0) return (double) (i - 1);
        if (a * b <= 0.0) return (double) (i - 1) + a / (a - b);
    }
    return -1.0;
}

// Second-order section on paper: numerator low w0^2 + band (w0 / q) s + high s^2.
inline Complex section (double hz, double centre, double q, double low, double band, double high)
{
    const Complex s (0.0, hz / centre);
    return (low + band / q * s + high * s * s) / (1.0 + s / q + s * s);
}
} // namespace filtertest
