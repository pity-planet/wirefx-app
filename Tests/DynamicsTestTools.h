#pragma once
// Signals, measurements and check lines shared by the DynamicsTest programs.
#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/dynamics/register.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

namespace dyntest
{
using namespace mr;
using dsp::dbToGain;
using dsp::kPi;
using Cx = std::complex<double>;
using Samples = std::vector<float>;
constexpr double kFs = 48000.0;

inline int failed = 0, total = 0;
inline double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-12)); }
inline void section (const char* name) { std::printf ("\n%s\n", name); }
inline void within (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-66s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
inline void close (const std::string& name, double got, double want, double tolerance)
{
    const bool ok = std::isfinite (got) && std::abs (got - want) <= tolerance;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-66s %-11.5g want %.5g +- %.3g\n", ok ? "ok  " : "FAIL", name.c_str(), got, want, tolerance);
}
inline void share (const std::string& name, double got, double want, double fraction) { close (name, got, want, std::abs (want) * fraction); }
inline void yes (const std::string& name, bool condition)
{
    ++total; if (! condition) ++failed;
    std::printf ("%s  %s\n", condition ? "ok  " : "FAIL", name.c_str());
}
inline int finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

// --- signals ------------------------------------------------------------------------
inline size_t at (double seconds) { return (size_t) std::lround (seconds * kFs); }
inline Samples silence (double seconds) { return Samples (at (seconds), 0.0f); }
inline Samples sine (double hz, double amplitude, double seconds, double phase = 0.0)
{
    Samples x (at (seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amplitude * std::sin (2.0 * kPi * hz * (double) i / kFs + phase));
    return x;
}
// A tone whose amplitude jumps: pairs of { amplitude, seconds }.
inline Samples steps (double hz, std::vector<std::pair<double, double>> list)
{
    Samples x; double t = 0.0;
    for (const auto& [a, s] : list) for (size_t i = 0, n = at (s); i < n; ++i, t += 1.0 / kFs) x.push_back ((float) (a * std::sin (2.0 * kPi * hz * t)));
    return x;
}
inline Samples sum (Samples a, const Samples& b) { for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) a[i] += b[i]; return a; }

// --- measurements -----------------------------------------------------------------------
// Amplitude of one frequency between two times, through a Hann window.
inline Cx line (const Samples& x, double hz, double from, double to)
{
    const size_t a = at (from), n = std::min (at (to), x.size()) - a;
    // Two turning pointers: the window's and the tone's.
    const double pw = 2.0 * kPi / (double) n, pt = 2.0 * kPi * hz / kFs, start = std::fmod (hz * (double) a / kFs, 1.0) * 2.0 * kPi;
    double wc = std::cos (0.5 * pw), ws = std::sin (0.5 * pw), c = std::cos (start), s = -std::sin (start), re = 0.0, im = 0.0, w = 0.0;
    const double dwc = std::cos (pw), dws = std::sin (pw), dc = std::cos (pt), ds = -std::sin (pt);
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * wc, v = h * x[a + i];
        re += v * c; im += v * s; w += h;
        double t = wc * dwc - ws * dws; ws = wc * dws + ws * dwc; wc = t;
        t = c * dc - s * ds; s = c * ds + s * dc; c = t;
    }
    return 2.0 * Cx (re, im) / w;
}
inline double level (const Samples& x, double hz, double from, double to) { return std::abs (line (x, hz, from, to)); }
inline double rms (const Samples& x, double from, double to)
{
    double s = 0.0; const size_t a = at (from), b = std::min (at (to), x.size());
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (b - a));
}
inline double peak (const Samples& x, double from = 0.0, double to = 1.0e9)
{
    double p = 0.0; const size_t b = to > 1.0e8 ? x.size() : std::min (at (to), x.size());
    for (size_t i = at (from); i < b; ++i) p = std::max (p, (double) std::abs (x[i]));
    return p;
}
// Strength of the harmonics 2 .. 10 against the fundamental.
inline double thd (const Samples& x, double hz, double from, double to)
{
    double s = 0.0;
    for (int k = 2; k <= 10 && k * hz < 0.45 * kFs; ++k) s += std::norm (line (x, k * hz, from, to));
    return std::sqrt (s) / level (x, hz, from, to);
}

// --- an effect under test --------------------------------------------------------------------
inline Registry& registry() { static Registry r; if (r.all().empty()) registerDynamics (r); return r; }

class Rig
{
public:
    explicit Rig (const std::string& id, double fs = kFs) : info (find (id).info), fx (find (id).create())
    {
        for (const auto& p : info.params) values.push_back (p.def);
        fx->prepare (fs, 512);
        fx->reset();
    }
    // Settings take effect at once: the unit is reset.
    Rig& set (const std::string& param, double value)
    {
        for (size_t i = 0; i < info.params.size(); ++i)
            if (info.params[i].id == param) { values[i] = (float) value; fx->setParameter ((int) i, (float) value); fx->reset(); return *this; }
        std::printf ("no parameter '%s' in %s\n", param.c_str(), info.id.c_str()); std::exit (2);
    }
    // While it runs, without a reset.
    void turn (const std::string& param, double value) { for (size_t i = 0; i < info.params.size(); ++i) if (info.params[i].id == param) fx->setParameter ((int) i, (float) value); }

    struct Out { Samples l, r, shown; double seconds = 0.0; int step = 1; double shownAt (double t) const { return shown[std::min (shown.size() - 1, at (t) / (size_t) step)]; } };
    // `shown` holds the display value after every `step` samples.
    Out run (Samples left, Samples right, const Samples* side = nullptr, int step = 64)
    {
        Out o; o.step = step;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < left.size(); i += (size_t) step)
        {
            Block b;
            b.left = left.data() + i; b.right = right.data() + i;
            b.numSamples = (int) std::min ((size_t) step, left.size() - i);
            b.sidechain = side != nullptr ? side->data() + i : nullptr;
            fx->process (b);
            o.shown.push_back (fx->readout (0));
        }
        o.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        o.l = std::move (left); o.r = std::move (right);
        return o;
    }
    Out run (Samples mono, int step = 64) { Samples r = mono; return run (std::move (mono), std::move (r), nullptr, step); }

    EffectInfo info;
    std::unique_ptr<Effect> fx;
    std::vector<float> values;

private:
    static const EffectDef& find (const std::string& id)
    {
        const auto* d = registry().find (id);
        if (d == nullptr) { std::printf ("no block %s\n", id.c_str()); std::exit (2); }
        return *d;
    }
};

// Time after `from` until the trace has covered `part` of the way to where it is at `to`.
inline double timeTo (const Rig::Out& o, double from, double to, double part)
{
    const size_t a = at (from) / (size_t) o.step, b = std::min (at (to) / (size_t) o.step, o.shown.size() - 1);
    const double y0 = o.shown[a], y1 = o.shown[b], goal = y0 + part * (y1 - y0);
    for (size_t i = a; i <= b; ++i)
        if ((y1 > y0) ? o.shown[i] >= goal : o.shown[i] <= goal)
        {
            const double before = i > a ? o.shown[i - 1] : y0, f = o.shown[i] != before ? (goal - before) / (o.shown[i] - before) : 0.0;
            return ((double) (i - a) - 1.0 + f) * o.step / kFs;
        }
    return -1.0;
}
inline double cpuPercent (const Rig::Out& o) { return 100.0 * o.seconds / ((double) o.l.size() / kFs); }
} // namespace dyntest
