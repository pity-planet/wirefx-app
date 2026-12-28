#pragma once
// A circuit once more on paper: nodes, parts and amplifiers solved at one frequency. And what tells two drives apart.
#include "DriveTestContractCheck.h"
#include "DriveTestFoldingCheck.h"
#include "DriveTestFormulas.h"

#include <functional>

namespace drivetest
{
namespace
{
// Nodes by number, 0 is ground and every fixed voltage, 1 the input with one volt on it.
class Paper
{
public:
    explicit Paper (int nodes) : n_ (nodes) {}
    void z (int a, int b, Cx ohms) { parts_.push_back ({ a, b, 1.0 / ohms }); }
    void r (int a, int b, double ohms) { z (a, b, Cx (ohms)); }
    void c (int a, int b, double farads) { z (a, b, cap (farads)); }
    // pin 1, wiper, pin 3 of a pot whose lower part is `share` of the track
    void p (int low, int wiper, int high, double ohms, double share) { if (low != wiper) r (low, wiper, pot (ohms, share)); if (wiper != high) r (wiper, high, pot (ohms, 1.0 - share)); }
    void amp (int plus, int minus, int out, Cx gain) { amps_.push_back ({ plus, minus, out, gain }); }
    void follow (int in, int out, double gain, double ohms, double base = 1.0e12) { const int inside = n_++; r (in, 0, base); amps_.push_back ({ in, 0, inside, gain * 10.0e3 / (10.0e3 + 75.0) }); r (inside, out, ohms); }
    Cx at (int out) const
    {
        const size_t n = (size_t) (n_ + 1 + (int) amps_.size());           // nodes 1..n_-1, then a current for the input and for every amplifier
        std::vector<std::vector<Cx>> m (n, std::vector<Cx> (n + 1)); m[0][0] = 1.0; m[(size_t) n_][(size_t) n_] = 1.0;
        for (const auto& q : parts_) { if (q.a) m[(size_t) q.a][(size_t) q.a] += q.y; if (q.b) m[(size_t) q.b][(size_t) q.b] += q.y; if (q.a && q.b) { m[(size_t) q.a][(size_t) q.b] -= q.y; m[(size_t) q.b][(size_t) q.a] -= q.y; } }
        const size_t source = (size_t) n_; m[1][source] = 1.0; m[source][source] = 0.0; m[source][1] = 1.0; m[source][n] = 1.0;
        for (size_t k = 0; k < amps_.size(); ++k) { const auto& q = amps_[k]; const size_t row = source + 1 + k; m[(size_t) q.out][row] = 1.0; m[row][(size_t) q.out] = 1.0; if (q.plus) m[row][(size_t) q.plus] -= q.gain; if (q.minus) m[row][(size_t) q.minus] += q.gain; }
        for (size_t i = 0; i < n; ++i)
        {
            size_t best = i; for (size_t j = i + 1; j < n; ++j) if (std::abs (m[j][i]) > std::abs (m[best][i])) best = j;
            std::swap (m[i], m[best]); if (std::abs (m[i][i]) == 0.0) continue;
            for (size_t j = 0; j < n; ++j) if (j != i && m[j][i] != 0.0) { const Cx f = m[j][i] / m[i][i]; for (size_t k = i; k <= n; ++k) m[j][k] -= f * m[i][k]; }
        }
        return m[(size_t) out][n] / m[(size_t) out][(size_t) out];
    }
private:
    struct Part { int a, b; Cx y; }; struct Amp { int plus, minus, out; Cx gain; };
    int n_; std::vector<Part> parts_; std::vector<Amp> amps_;
};

double audioUp (double x) { return audio (x); }
double centred (double x) { return x < 0.5 ? 0.5 * audio (2.0 * x) : 1.0 - 0.5 * audio (2.0 * (1.0 - x)); }
Cx tl() { return open (2.0e5, 3.0e6); }
Cx jrc() { return open (1.0e5, 3.0e6); }

double harmonics (Subject& s, double volts, double hz = 200.0) { Samples x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * (double) i / kFs)); s.reset(); const Samples y = s.run (x); double sum = 0.0; for (int n = 2; n < 12; ++n) sum += std::norm (line (y, n * hz, 9600)); return 100.0 * std::sqrt (sum) / std::abs (line (y, hz, 9600)); }
double harmonic (Subject& s, double volts, int n, double hz = 200.0) { Samples x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * (double) i / kFs)); s.reset(); const Samples y = s.run (x); return db (std::abs (line (y, n * hz, 9600)) / std::abs (line (y, hz, 9600))); }
double loudest (Subject& s, double volts, double hz = 400.0) { Samples x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * (double) i / kFs)); s.reset(); const Samples y = s.run (x); double p = 0.0; for (size_t i = 12000; i < y.size(); ++i) p = std::max (p, (double) std::abs (y[i])); return p * kFullScaleVolts; }
double gain (Subject& s, double hz) { return db (std::abs (gains (s, { hz })[0])); }
// Volts at the input from which a tone is distorted by 5 %.
double onset (Subject& s, double hz = 200.0) { double lo = 1.0e-4, hi = 4.0; for (int k = 0; k < 12; ++k) { const double m = std::sqrt (lo * hi); (harmonics (s, m, hz) > 5.0 ? hi : lo) = m; } return lo; }

// A phrase at two strengths and three settings of the gain, in third octaves, each brought to the same loudness.
std::vector<double> portrait (const EffectDef& def)
{
    static const char* const names[] { "gain", "drive", "distortion", "dist", "boost" };
    Subject s (def.info.id); int knob = -1; for (const char* n : names) for (size_t i = 0; i < def.info.params.size(); ++i) if (knob < 0 && def.info.params[i].id == n) knob = (int) i;
    std::vector<double> all;
    for (int part = 0; part < 3; ++part)
    {
        s.defaults(); if (knob >= 0 && part > 0) { const auto& p = def.info.params[(size_t) knob]; s.fx().setParameter (knob, p.min + (p.max - p.min) * (part == 1 ? 0.5f : 0.9f)); }
        for (double dbfs : { -30.0, -14.0 })
        {
            Samples x (1u << 15); const double notes[] { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 };
            for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; const double t = (double) i / kFs, u = std::fmod (t, 0.34); for (double f : notes) v += std::exp (-3.0 * u) * (std::sin (2.0 * kPi * f * t) + 0.4 * std::sin (4.0 * kPi * f * t)) / 6.0; x[i] = (float) (1.6 * std::pow (10.0, dbfs / 20.0) * v); }
            s.reset(); const Samples y = s.run (x); std::vector<Cx> a (x.size()); for (size_t i = 0; i < a.size(); ++i) a[i] = y[i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) a.size())); transform (a);
            std::vector<double> band; double mean = 0.0; for (double f = 80.0; f < 9000.0; f *= std::pow (2.0, 1.0 / 3.0)) { double e = 0.0; for (size_t b = (size_t) (f / 1.1225 * (double) a.size() / kFs); (double) b * kFs / (double) a.size() < f * 1.1225; ++b) e += std::norm (a[b]); band.push_back (10.0 * std::log10 (e + 1.0e-20)); mean += band.back(); }
            for (double v : band) all.push_back (v - mean / (double) band.size());
        }
    }
    return all;
}
double between (const std::vector<double>& a, const std::vector<double>& b) { double s = 0.0; for (size_t i = 0; i < a.size(); ++i) s += (a[i] - b[i]) * (a[i] - b[i]); return std::sqrt (s / (double) a.size()); }
} // namespace
} // namespace drivetest
