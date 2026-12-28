#pragma once
// Signals, measurements and check lines shared by the DriveTest programs.
#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/drive/Pedal.h"
#include "../Source/dsp/effects/drive/register.h"
#include "DriveTestTables.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace drivetest
{
using namespace mr;
using dsp::kPi;
using Cx = std::complex<double>;
using Samples = std::vector<float>;
constexpr double kFs = 48000.0;

inline int failed = 0, total = 0;
inline double db (double x) { return 20.0 * std::log10 (std::max (std::abs (x), 1.0e-15)); }
inline void section (const std::string& name) { std::printf ("\n%s\n", name.c_str()); }
inline void within (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-68s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
inline void close (const std::string& name, double got, double want, double tolerance)
{
    const bool ok = std::isfinite (got) && std::abs (got - want) <= tolerance;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-68s %-11.5g want %.5g +- %.3g\n", ok ? "ok  " : "FAIL", name.c_str(), got, want, tolerance);
}
inline void yes (const std::string& name, bool condition)
{
    ++total; if (! condition) ++failed;
    std::printf ("%s  %s\n", condition ? "ok  " : "FAIL", name.c_str());
}
inline int finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

// A block under test: its controls are set by name.
class Subject
{
public:
    explicit Subject (const std::string& id, double fs = kFs) : fs_ (fs)
    {
        static const Registry registry = [] { Registry r; registerDrive (r); return r; }();
        def_ = registry.find (id);
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, 128);
        if (auto* p = dynamic_cast<drive::PedalEffect*> (fx_.get()); p != nullptr && ! p->solved()) { std::printf ("FAIL  %s: %s\n", id.c_str(), p->error().c_str()); std::exit (1); }
    }
    static const std::vector<std::unique_ptr<EffectDef>>& all()
    {
        static const Registry registry = [] { Registry r; registerDrive (r); return r; }();
        return registry.all();
    }
    Effect& fx() { return *fx_; }
    drive::PedalEffect& pedal() { return dynamic_cast<drive::PedalEffect&> (*fx_); }
    // Samples for which the solver found no answer, and those it had to throw away. The TS808 is solved by the older class in core.
    long long unsolved() const { if (const auto* p = dynamic_cast<const drive::PedalEffect*> (fx_.get())) return (long long) p->solverStats().failures; if (const auto* c = dynamic_cast<const CircuitEffect*> (fx_.get())) return (long long) c->solverStats().failures; return 0; }
    long long notFinite() const { if (const auto* p = dynamic_cast<const drive::PedalEffect*> (fx_.get())) return (long long) p->solverStats().nonFinite; if (const auto* c = dynamic_cast<const CircuitEffect*> (fx_.get())) return (long long) c->solverStats().nonFinite; return 0; }
    bool isPedal() const { return dynamic_cast<const drive::PedalEffect*> (fx_.get()) != nullptr; } // or a behavioural block
    const EffectInfo& info() const { return def_->info; }
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str()); std::exit (1);
    }
    void set (const std::string& id, double value) { fx_->setParameter (index (id), (float) value); }
    void defaults() { for (size_t i = 0; i < def_->info.params.size(); ++i) fx_->setParameter ((int) i, def_->info.params[i].def); }
    void reset() { fx_->reset(); }
    // Fixed gain behind the circuit, in dB: the tables do not have it.
    double trim() const { const auto* p = dynamic_cast<const drive::PedalEffect*> (fx_.get()); return p != nullptr ? p->trimDb() : 0.0; }

    // Runs a signal through both channels in blocks of 128, in place.
    void run (Samples& l, Samples& r)
    {
        for (size_t i = 0; i < l.size(); i += 128)
        {
            Block b;
            b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i);
            fx_->process (b);
        }
    }
    Samples run (const Samples& x) { Samples l = x, r = x; run (l, r); return l; }

private:
    double fs_;
    const EffectDef* def_;
    std::unique_ptr<Effect> fx_;
};

// Amplitude and phase of one frequency in the last `n` samples, through a Hann window.
inline Cx line (const Samples& x, double hz, size_t n, double fs = kFs)
{
    const size_t from = x.size() - n;
    Cx s = 0.0; double w = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n), p = 2.0 * kPi * hz * (double) (from + i) / fs;
        s += h * x[from + i] * Cx (std::cos (p), -std::sin (p)); w += h;
    }
    return 2.0 * s / w;
}

// Small-signal gain at several frequencies at once: tones of a few microvolts, far too
// weak to disturb each other.
inline std::vector<Cx> gains (Subject& s, const std::vector<double>& hz, double fs = kFs, double volts = 2.0e-5, double seconds = 0.45)
{
    const size_t n = (size_t) (0.2 * fs), length = (size_t) (seconds * fs) + n;
    Samples x (length);
    const double a = volts / kFullScaleVolts;
    for (size_t i = 0; i < length; ++i) { double v = 0.0; for (double f : hz) v += std::sin (2.0 * kPi * f * (double) i / fs); x[i] = (float) (a * v); }
    s.reset();
    const Samples y = s.run (x);
    std::vector<Cx> g;
    for (double f : hz) g.push_back (line (y, f, n, fs) / line (x, f, n, fs));
    return g;
}

// Every block ends in a first-order high-pass at 2 Hz that the tables do not have. This
// takes it out again, exactly, by running the filter backwards.
inline Samples uncoupled (const Samples& y, double fs = kFs)
{
    const double g = std::tan (kPi * 2.0 / fs), k = g / (1.0 + g);
    Samples x (y.size());
    double s = 0.0;
    for (size_t i = 0; i < y.size(); ++i) { const double in = y[i] / (1.0 - k) + s, v = (in - s) * k; s += 2.0 * v; x[i] = (float) in; }
    return x;
}

// "gain = 10", "clip = ultra" or "defaults", as the tables write it. Everything else stands
// where it stood when the tables were calculated, which is not always our own default.
inline void apply (Subject& s, const std::string& setting)
{
    s.defaults();
    for (const auto& d : kSettings) if (s.info().id == d.block) s.set (d.control, d.value);
    const size_t equals = setting.find (" = ");
    if (equals == std::string::npos) return;
    const std::string id = setting.substr (0, equals), word = setting.substr (equals + 3);
    const auto unit = s.info().params[(size_t) s.index (id)].unit;
    if (unit != mr::Unit::choice && unit != mr::Unit::onOff) { s.set (id, std::strtod (word.c_str(), nullptr)); return; }
    s.set (id, s.pedal().choice (s.index (id), word)); // words may look like numbers: "attack = 3"
}

// What we put behind the circuit, in dB, with the controls as apply() leaves them: the
// tables end at the circuit.
inline double behind (const Subject& s)
{
    double sum = s.trim();
    for (const auto& p : s.info().params) if (p.unit == mr::Unit::decibel && (p.id == "level" || p.id == "output"))
        for (const auto& d : kSettings) if (s.info().id == d.block && p.id == d.control) sum += d.value;
    return sum;
}
} // namespace drivetest
