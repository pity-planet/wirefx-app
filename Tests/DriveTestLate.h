#pragma once
// For the behavioural types from Broad Distortion on: filters as formulas on paper, tones
// and what they become. The formulas are the analogue ones. A filter that was made with the
// bilinear transform at the rate fs has exactly their gain at a frequency that is moved a
// little, which place() does; nothing here calls the filters of the program.
#include "DriveTestTools.h"

namespace drivetest
{
namespace paper
{
inline Cx place (double hz, double corner, double fs) { return Cx (0.0, std::tan (kPi * hz / fs) / std::tan (kPi * corner / fs)); }
inline Cx low1 (double hz, double corner, double fs = kFs)  { return 1.0 / (1.0 + place (hz, corner, fs)); }
inline Cx high1 (double hz, double corner, double fs = kFs) { const Cx s = place (hz, corner, fs); return s / (1.0 + s); }
inline Cx low2 (double hz, double corner, double fs = kFs, double q = 0.7071)  { const Cx s = place (hz, corner, fs); return 1.0 / (s * s + s / q + 1.0); }
inline Cx high2 (double hz, double corner, double fs = kFs, double q = 0.7071) { const Cx s = place (hz, corner, fs); return s * s / (s * s + s / q + 1.0); }
inline Cx low4 (double hz, double corner, double fs)  { const Cx l = low2 (hz, corner, fs, std::sqrt (0.5)); return l * l; }
inline Cx high4 (double hz, double corner, double fs) { const Cx h = high2 (hz, corner, fs, std::sqrt (0.5)); return h * h; }
inline Cx peak (double hz, double centre, double q, double gainDb, double fs = kFs)
{
    const Cx s = place (hz, centre, fs); const double a = std::pow (10.0, gainDb / 40.0);
    return (s * s + s * a / q + 1.0) / (s * s + s / (a * q) + 1.0);
}
// The half of the gain lies at the corner.
inline Cx lowShelf (double hz, double corner, double q, double gainDb, double fs = kFs)
{
    const Cx s = place (hz, corner, fs); const double a = std::pow (10.0, gainDb / 40.0), r = std::sqrt (a);
    return a * (s * s + s * r / q + a) / (a * s * s + s * r / q + 1.0);
}
inline Cx highShelf (double hz, double corner, double q, double gainDb, double fs = kFs)
{
    const Cx s = place (hz, corner, fs); const double a = std::pow (10.0, gainDb / 40.0), r = std::sqrt (a);
    return a * (a * s * s + s * r / q + 1.0) / (s * s + s * r / q + a);
}
} // namespace paper

// Levels in dBFS are those of the rms, as on a meter: a full-scale sine has -3.
inline Samples tone (double hz, double levelDb, double seconds = 0.8, double fs = kFs)
{
    Samples x ((size_t) (seconds * fs));
    const double a = std::sqrt (2.0) * std::pow (10.0, levelDb / 20.0);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / fs));
    return x;
}
struct Lines { double level = 0.0, h[13] {}, thd = 0.0; }; // dBFS of the fundamental, harmonics in dB below it, percent
inline Lines lines (const Samples& y, double hz, double fs = kFs)
{
    const size_t n = y.size() / 2;
    Lines l; double sum = 0.0;
    const double first = std::abs (line (y, hz, n, fs));
    l.level = db (first / std::sqrt (2.0));
    for (int k = 2; k <= 12 && k * hz < 0.45 * fs; ++k) { const double a = std::abs (line (y, k * hz, n, fs)); l.h[k] = db (a / first); sum += a * a; }
    l.thd = 100.0 * std::sqrt (sum) / first;
    return l;
}
inline Lines play (Subject& s, double hz, double levelDb, double seconds = 0.8) { s.reset(); return lines (s.run (tone (hz, levelDb, seconds)), hz); }
inline double rmsDb (const Samples& x, size_t from, size_t to) { double e = 0.0; for (size_t i = from; i < to; ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / (double) (to - from) + 1.0e-30); }
inline double gainDb (Subject& s, double hz) { return db (std::abs (gains (s, { hz })[0])); }

// The small-signal gain at several frequencies against a formula; the largest error is checked.
template <typename Fn>
void against (const std::string& name, Subject& s, const std::vector<double>& hz, double tolerance, Fn&& want, double volts = 2.0e-5)
{
    const auto g = gains (s, hz, kFs, volts);
    double worst = 0.0, at = 0.0;
    for (size_t i = 0; i < hz.size(); ++i) if (const double off = std::abs (db (std::abs (g[i])) - want (hz[i])); ! (off <= worst)) { worst = off; at = hz[i]; }
    within (name + ", largest error, dB (at " + std::to_string ((int) at) + " Hz)", worst, 0.0, tolerance);
}
// Where a gain curve is highest, by golden section on a logarithmic scale.
template <typename Fn> double summit (double lo, double hi, Fn&& gain)
{
    const double r = 0.5 * (std::sqrt (5.0) - 1.0); double a = std::log (lo), b = std::log (hi);
    double c = b - r * (b - a), d = a + r * (b - a), fc = gain (std::exp (c)), fd = gain (std::exp (d));
    while (b - a > 0.004) { if (fc > fd) { b = d; d = c; fd = fc; c = b - r * (b - a); fc = gain (std::exp (c)); } else { a = c; c = d; fc = fd; d = a + r * (b - a); fd = gain (std::exp (d)); } }
    return std::exp (0.5 * (a + b));
}
// The frequency at which a gain falls through `level` between lo and hi.
template <typename Fn> double crossing (double lo, double hi, double level, Fn&& gain)
{
    const bool up = gain (lo) < level;
    for (int i = 0; i < 14; ++i) { const double m = std::sqrt (lo * hi); if ((gain (m) < level) == up) lo = m; else hi = m; }
    return std::sqrt (lo * hi);
}
} // namespace drivetest
