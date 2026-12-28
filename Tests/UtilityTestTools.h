#pragma once
// Shared by the UtilityTest programs. Every measurement works on the samples that
// come out of a block; nothing in here calls the family's own code.

#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/utility/register.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace utilitytest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;
using Signal = std::vector<float>;

inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-66s %-12.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

inline double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }

struct Pair { Signal l, r; };

inline Signal sine (int n, double fs, double hz, double amp, double phase = 0.0)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * hz * i / fs + phase));
    return s;
}
inline Signal noise (int n, double peak, uint32_t seed)
{
    Signal s ((size_t) n);
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    for (auto& v : s) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (float) (peak * ((double) (x >> 11) / 4503599627370496.0 - 1.0)); }
    return s;
}
inline Signal constant (int n, double v) { return Signal ((size_t) n, (float) v); }

// A block with its parameters by name.
class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerUtility (registry_);
        def_ = registry_.find (id);
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, 4096);
    }
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str());
        std::exit (1);
    }
    Unit& set (const std::string& id, double v) { fx_->setParameter (index (id), (float) v); return *this; }
    Unit& settle()                              { fx_->reset(); return *this; }
    mr::Effect& fx()                            { return *fx_; }
    const mr::EffectInfo& info() const          { return def_->info; }
    double fs() const                           { return fs_; }

    void run (float* l, float* r, int n)
    {
        for (int i = 0; i < n; i += block_)
        {
            mr::Block b;
            b.left = l + i; b.right = r + i; b.numSamples = std::min (block_, n - i);
            fx_->process (b);
        }
    }
    Pair run (Signal l, Signal r) { run (l.data(), r.data(), (int) l.size()); return { std::move (l), std::move (r) }; }
    Pair run (const Signal& both) { return run (both, both); }
    Pair quiet (int n)            { return run (Signal ((size_t) n), Signal ((size_t) n)); }

private:
    double fs_; int block_;
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
};

// A signal that goes through a block piece by piece, so that dials can be turned
// in between.
struct Take
{
    Unit& unit;
    Signal l, r;
    int at = 0;
    Take (Unit& u, Signal left, Signal right) : unit (u), l (std::move (left)), r (std::move (right)) {}
    Take (Unit& u, const Signal& both) : Take (u, both, both) {}
    void play (int n) { unit.run (l.data() + at, r.data() + at, n); at += n; }
    void rest()       { play ((int) l.size() - at); }
};

// Amplitude and phase of one sine inside a stretch, with a Hann window. The phase
// refers to sample 0 of the signal, as sine() does.
inline Complex tone (const Signal& s, int from, int n, double fs, double hz)
{
    Complex sum = 0.0;
    double weight = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n);
        sum += w * (double) s[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * (from + i) / fs);
        weight += w;
    }
    return sum * 2.0 / weight * Complex (0.0, 1.0);
}
inline double level (const Signal& s, int from, int n, double fs, double hz) { return db (std::abs (tone (s, from, n, fs, hz))); }

inline double rms (const Signal& s, int from, int n)
{
    double sum = 0.0;
    for (int i = from; i < from + n; ++i) sum += (double) s[(size_t) i] * s[(size_t) i];
    return std::sqrt (sum / n);
}
inline double peak (const Signal& s, int from = 0, int n = -1)
{
    double p = 0.0;
    const int end = n < 0 ? (int) s.size() : from + n;
    for (int i = from; i < end; ++i) p = std::max (p, (double) std::abs (s[(size_t) i]));
    return p;
}
// Largest difference between two signals, dBFS.
inline double apart (const Signal& a, const Signal& b, int from = 0, int n = -1)
{
    double p = 0.0;
    const int end = n < 0 ? (int) std::min (a.size(), b.size()) : from + n;
    for (int i = from; i < end; ++i) p = std::max (p, std::abs ((double) a[(size_t) i] - b[(size_t) i]));
    return db (p);
}
// The largest corner in a waveform against its peak. A jump of 1 % counts 0.01;
// a sine of the frequency f only has (2 pi f / fs)^2.
inline double corner (const Signal& s, int from = 0, int n = -1)
{
    double p = 0.0;
    const int end = n < 0 ? (int) s.size() : from + n;
    for (int i = from + 1; i + 1 < end; ++i) p = std::max (p, std::abs ((double) s[(size_t) i + 1] - 2.0 * s[(size_t) i] + s[(size_t) i - 1]));
    return p / std::max (peak (s, from, end - from), 1.0e-12);
}

// Exact frequency of the strongest sine near `guess`, from the turn of its phase
// between the two halves of the stretch.
inline double pitch (const Signal& s, int from, int n, double fs, double guess)
{
    double hz = guess;
    for (int round = 0; round < 4; ++round)
    {
        const int half = n / 2;
        const double turn = std::arg (tone (s, from + half, half, fs, hz) / tone (s, from, half, fs, hz));
        hz += turn * fs / (2.0 * kPi * half);
    }
    return hz;
}
inline double cents (double got, double want) { return 1200.0 * std::log2 (got / want); }

// How long a block goes on after its input has stopped, until it is 60 dB below what it gave
// before: noise with some low tones in it, so that slow poles are awake. `resonance` is one more.
inline double ringing (Unit& u, double longest, double resonance)
{
    const double fs = u.fs();
    const int n = (int) (2.0 * fs), last = (int) (0.2 * fs);
    Signal l = noise (n, 0.2, 97);
    for (double hz : { 25.0, 100.0, resonance }) { const Signal s = sine (n, fs, hz, 0.1); for (size_t i = 0; i < l.size(); ++i) l[i] += s[i]; }
    Signal r = l;
    for (auto& v : r) v *= -0.7f;
    const auto on = u.run (l, r);
    const auto off = u.quiet ((int) (longest * fs));
    const double floor = 0.001 * std::max (peak (on.l, n - last, last), peak (on.r, n - last, last));
    int end = 0;
    for (int i = 0; i < (int) off.l.size(); ++i) if (std::max (std::abs (off.l[(size_t) i]), std::abs (off.r[(size_t) i])) > floor) end = i + 1;
    return end / fs;
}
// tailSeconds() has to cover that, without being much longer.
inline void tail (const std::string& name, Unit& u, double longest = 2.0, double slack = 2.0, double resonance = 50.0)
{
    u.settle();
    u.run (Signal (64, 0.0f));          // a held switch counts from the first block on
    const double said = u.fx().tailSeconds(), was = ringing (u, longest, resonance);
    between (name + ": tail reported against measured, s", said, was, slack * was + 0.003);
}

// Processor time as a share of one core: the best of several passes over a second.
inline double cpuPercent (Unit& u, const Signal& l, const Signal& r, int passes = 5)
{
    double best = 1.0e9;
    for (int p = 0; p < passes; ++p)
    {
        Signal a = l, b = r;
        const auto t0 = std::chrono::steady_clock::now();
        u.run (a.data(), b.data(), (int) a.size());
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    return 100.0 * best / ((double) l.size() / u.fs());
}
} // namespace utilitytest
