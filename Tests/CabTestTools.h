#pragma once
// Shared by the CabTest programs: a block with its parameters by name, and
// measurements on the samples that come out of it.

#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/cab/register.h"
#include "CabTestData.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>

namespace cabtest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;
using Signal = std::vector<float>;

inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-68s %-12.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

inline double db (double gain)  { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }

// The bands that set the level: third octaves from 80 Hz to 5 kHz.
inline const double kLevelHz[19] { 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000 };

inline const mr::Registry& registry()
{
    static const mr::Registry r = [] { mr::Registry x; mr::registerCab (x); return x; }();
    return r;
}

class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 128) : fs_ (fs), block_ (block)
    {
        def_ = registry().find (id);
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, 4096);
        defaults();
    }
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str());
        std::exit (1);
    }
    Unit& set (const std::string& id, double v) { fx_->setParameter (index (id), (float) v); return *this; }
    Unit& mic (const std::string& id, const std::string& key) // by the key of the specification
    {
        for (size_t i = 0; i < kSpecMics.size(); ++i) if (key == kSpecMics[i].key) return set (id, (double) i + (id == "mic2" ? 1 : 0));
        std::printf ("FAIL  no microphone %s\n", key.c_str()); std::exit (1);
    }
    // The answers of the specification belong to Level at 0 dB. Some blocks start a little
    // higher, so that a guitar comes out as loud as it goes in: see factory().
    Unit& defaults() { return factory().set ("level", 0); }
    Unit& factory()
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) fx_->setParameter ((int) i, def_->info.params[i].id == "room" ? 0.0f : def_->info.params[i].def); // the theory has no room behind the first reflections
        return *this;
    }
    Unit& settle()                     { fx_->reset(); return *this; }
    mr::Effect& fx()                   { return *fx_; }
    const mr::EffectInfo& info() const { return def_->info; }
    double fs() const                  { return fs_; }

    void run (float* l, float* r, int n)
    {
        for (int i = 0; i < n; i += block_)
        {
            mr::Block b;
            b.left = l + i; b.right = r + i; b.numSamples = std::min (block_, n - i);
            fx_->process (b);
        }
    }
    // What comes out after an impulse of 1 at the start.
    std::pair<Signal, Signal> impulse (int n, bool left = true, bool right = true)
    {
        settle();
        Signal l ((size_t) n), r ((size_t) n);
        l[0] = left ? 1.0f : 0.0f; r[0] = right ? 1.0f : 0.0f;
        run (l.data(), r.data(), n);
        return { std::move (l), std::move (r) };
    }

private:
    double fs_; int block_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
};

// Response at one frequency, summed directly.
inline Complex gain (const Signal& h, double fs, double hz)
{
    const Complex step = std::polar (1.0, -2.0 * kPi * hz / fs);
    Complex sum = 0.0, turn = 1.0;
    for (float x : h) { sum += (double) x * turn; turn *= step; }
    return sum;
}
template <typename Fn> double pinkLevel (Fn&& magnitude) // RMS at the level bands
{
    double sum = 0.0;
    for (double f : kLevelHz) { const double m = magnitude (f); sum += m * m; }
    return std::sqrt (sum / 19.0);
}

// Repeatable random numbers.
struct Random
{
    uint64_t s = 0x9E3779B97F4A7C15ull;
    double next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double) (s >> 11) / 9007199254740992.0; } // 0 .. 1
    double in (double lo, double hi) { return lo + (hi - lo) * next(); }
    int below (int n) { return std::min (n - 1, (int) (next() * n)); }
};

template <typename List> const auto& byKey (const List& list, const std::string& key)
{
    for (const auto& x : list) if (key == x.key) return x;
    std::printf ("FAIL  the specification has no %s\n", key.c_str()); std::exit (1);
}
// The programs share the cabinets between them, by their place in the specification:
// 0 to 41 CabTestTables and CabTestTheory, 42 to 82 CabTestSecondTables and CabTestSecondTheory.
inline std::span<const SpecCabinet> cabinetsFrom (size_t first, size_t count) { return std::span (kSpecCabinets).subspan (first, count); }
inline const SpecCabinet& specOf (const std::string& id)
{
    for (const auto& c : kSpecCabinets) if (id == c.id) return c;
    std::printf ("FAIL  the specification has no %s\n", id.c_str()); std::exit (1);
}
} // namespace cabtest
