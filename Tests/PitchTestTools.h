#pragma once
// Shared by the PitchTest programs. Every number is measured on the samples that come
// out of a block; the expected values are worked out here or in the tests, never by
// the family's own code.

#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/pitch/register.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace pitchtest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;
using Signal = std::vector<float>;

inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-74s %-12.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

template <typename... Args>
std::string text (const char* format, Args... args)
{
    char buffer[256];
    std::snprintf (buffer, sizeof buffer, format, args...);
    return buffer;
}

inline double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }
inline double cents (double got, double want) { return 1200.0 * std::log2 (std::max (got, 1.0e-9) / want); }
inline double noteHz (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }

// --- signals ------------------------------------------------------------------------------
inline Signal silence (int n) { return Signal ((size_t) n, 0.0f); }
inline Signal sine (int n, double fs, double hz, double amp, double phase = 0.0)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * hz * i / fs + phase));
    return s;
}
// A steady string-like tone: partials fall as 1 / k, phases spread, none above 12 kHz.
inline void addTone (Signal& s, double fs, double hz, double amp, int from = 0, int to = -1, int most = 60)
{
    const int end = to < 0 ? (int) s.size() : to;
    for (int k = 1; k <= most && k * hz < 12000.0; ++k)
    {
        const Complex step = std::polar (1.0, 2.0 * kPi * k * hz / fs);
        Complex p = std::polar (amp / k, 0.7 * k * k);
        for (int i = from; i < end; ++i) { s[(size_t) i] += (float) p.imag(); p *= step; }
    }
}
inline Signal tone (int n, double fs, double hz, double amp, int most = 60) { Signal s = silence (n); addTone (s, fs, hz, amp, 0, -1, most); return s; }
inline Signal chord (int n, double fs, std::initializer_list<double> notes, double amp, int most = 12)
{
    Signal s = silence (n);
    for (double hz : notes) addTone (s, fs, hz, amp, 0, -1, most);
    return s;
}
// A plucked string: every partial decays, the high ones faster, with a click of noise
// from the pick. `position` is where along the string it is plucked.
inline void addPluck (Signal& s, double fs, double hz, double amp, int from, int length, uint32_t seed = 1, double position = 0.17, double sustain = 1.0)
{
    uint32_t r = seed * 2654435761u + 1u;
    const int end = std::min ((int) s.size(), from + length);
    for (int k = 1; k * hz < 14000.0 && k <= 60; ++k)
    {
        const double rate = (1.2 + 0.35 * k * std::sqrt (hz / 110.0)) / sustain;
        const Complex step = std::polar (std::exp (-rate / fs), 2.0 * kPi * k * hz * std::sqrt (1.0 + 4.0e-5 * k * k) / fs);
        Complex p = std::polar (amp * std::sin (kPi * k * position) / k, 0.5 * kPi);
        for (int i = from; i < end; ++i) { s[(size_t) i] += (float) (p.imag() * std::min (1.0, (i - from + 1) / (0.0006 * fs))); p *= step; }
    }
    for (int i = from; i < end && i < from + (int) (0.006 * fs); ++i)
    {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        s[(size_t) i] += (float) (0.35 * amp * std::exp (-(i - from) / (0.0015 * fs)) * ((double) r / 2147483648.0 - 1.0));
    }
    for (int i = std::max (from, end - (int) (0.002 * fs)); i < end; ++i) s[(size_t) i] *= (float) ((end - i) / (0.002 * fs)); // the finger lands
}
inline Signal noise (int n, double peak, uint32_t seed)
{
    Signal s ((size_t) n);
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    for (auto& v : s) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (float) (peak * ((double) (x >> 11) / 4503599627370496.0 - 1.0)); }
    return s;
}

// --- a block with its parameters by name -----------------------------------------------------
struct Pair { Signal l, r; };

class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerPitch (registry_);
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
    // A choice by its name.
    Unit& pick (const std::string& id, const std::string& name)
    {
        const int i = index (id);
        const auto& c = def_->info.params[(size_t) i].choices;
        for (size_t k = 0; k < c.size(); ++k) if (c[k] == name) { fx_->setParameter (i, (float) k); return *this; }
        std::printf ("FAIL  %s: %s has no choice %s\n", def_->info.id.c_str(), id.c_str(), name.c_str());
        std::exit (1);
    }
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
    // From a clean start, left side.
    Signal fresh (const Signal& in) { settle(); return run (in, in).l; }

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
    Take (Unit& u, const Signal& both) : unit (u), l (both), r (both) {}
    void play (int n) { n = std::min (n, (int) l.size() - at); if (n > 0) { unit.run (l.data() + at, r.data() + at, n); at += n; } }
    void rest()       { play ((int) l.size() - at); }
};

// --- measuring ---------------------------------------------------------------------------------
// Amplitude and phase of one sine in a stretch, Hann window. The phase refers to sample 0.
inline Complex line (const Signal& s, int from, int n, double fs, double hz)
{
    const Complex step = std::polar (1.0, -2.0 * kPi * hz / fs), turn = std::polar (1.0, 2.0 * kPi / n);
    Complex p = std::polar (1.0, -2.0 * kPi * hz * from / fs), w = std::polar (1.0, kPi / n), sum = 0.0;
    double weight = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double g = 0.5 - 0.5 * w.real();
        sum += g * (double) s[(size_t) (from + i)] * p;
        weight += g; p *= step; w *= turn;
        if ((i & 4095) == 4095) { p /= std::abs (p); w /= std::abs (w); }
    }
    return sum * 2.0 / weight * Complex (0.0, 1.0);
}
inline double level (const Signal& s, int from, int n, double fs, double hz) { return std::abs (line (s, from, n, fs, hz)); }

// Exact frequency of the strongest sine near `guess`, from the turn of its phase
// between the two halves of the stretch.
inline double pitch (const Signal& s, int from, int n, double fs, double guess)
{
    double hz = guess;
    for (int round = 0; round < 5; ++round)
    {
        const int half = n / 2;
        hz += std::arg (line (s, from + half, half, fs, hz) / line (s, from, half, fs, hz)) * fs / (2.0 * kPi * half);
    }
    return hz;
}
// Error in cents of the line expected at `want`; far off when there is no such line.
inline double error (const Signal& s, int from, int n, double fs, double want)
{
    const double got = pitch (s, from, n, fs, want);
    return level (s, from, n, fs, got) < 1.0e-5 ? 9999.0 : cents (got, want);
}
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
// Largest difference between two signals; `late` samples of delay on the first.
inline double apart (const Signal& a, const Signal& b, int from, int n, int late = 0)
{
    double p = 0.0;
    for (int i = from; i < from + n; ++i) p = std::max (p, std::abs ((double) a[(size_t) (i + late)] - b[(size_t) i]));
    return p;
}
// Takes a line out of a signal, to look at what is left.
inline void remove (Signal& s, Complex c, double fs, double hz)
{
    const Complex step = std::polar (1.0, 2.0 * kPi * hz / fs);
    Complex p = c;
    for (size_t i = 0; i < s.size(); ++i) { s[i] -= (float) p.imag(); p *= step; if ((i & 4095) == 4095) p *= std::abs (c) / std::max (std::abs (p), 1.0e-30); }
}
// The strongest line between two frequencies, on a grid finer than the window's resolution.
inline double strongest (const Signal& s, int from, int n, double fs, double lo, double hi, double* where = nullptr)
{
    double best = 0.0;
    const double step = 1.2 * fs / n;
    for (double hz = lo; hz <= hi; hz += step)
    {
        const double a = level (s, from, n, fs, hz);
        if (a > best) { best = a; if (where != nullptr) *where = hz; }
    }
    return best;
}
// The strongest line that does not lie on a multiple of `grid`, against the strongest of
// all, in dB. Four-term Blackman-Harris window, so nothing leaks above -92 dB.
inline double foreign (const Signal& s, int from, double rate, double grid)
{
    const int n = 65536;
    std::vector<Complex> a ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = 2.0 * kPi * i / n;
        a[(size_t) i] = (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t)) * s[(size_t) (from + i)];
    }
    for (int i = 1, j = 0; i < n; ++i) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[(size_t) i], a[(size_t) j]); }
    for (int span = 2; span <= n; span <<= 1)
        for (int k = 0; k < span / 2; ++k)
        {
            const Complex w = std::polar (1.0, -2.0 * kPi * k / span);
            for (int i = k; i < n; i += span) { const Complex u = a[(size_t) i], v = a[(size_t) (i + span / 2)] * w; a[(size_t) i] = u + v; a[(size_t) (i + span / 2)] = u - v; }
        }
    const double bin = rate / n;
    double top = 0.0, other = 0.0;
    for (int k = (int) (30.0 / bin); k * bin < 20000.0; ++k)
    {
        const double m = std::abs (a[(size_t) k]), q = k * bin / grid;
        top = std::max (top, m);
        if (std::abs (q - std::round (q)) * grid > 5.5 * bin) other = std::max (other, m);
    }
    return db (other / top);
}

// Momentary frequency of a line that moves: phase of a short window now and a little
// later. Best for a sine.
inline double momentary (const Signal& s, int centre, int window, double fs, double guess)
{
    double hz = guess;
    const int hop = std::max (1, window / 8);
    for (int round = 0; round < 6; ++round)
        hz += std::arg (line (s, centre - window / 2 + hop / 2, window, fs, hz) / line (s, centre - window / 2 - hop / 2, window, fs, hz)) * fs / (2.0 * kPi * hop);
    return hz;
}
// Power above a frequency, by a steep high-pass.
inline double powerAbove (const Signal& s, int from, int n, double fs, double hz)
{
    mr::dsp::Biquad a, b;
    a.highpass (fs, hz, 0.5412); b.highpass (fs, hz, 1.3066);
    double sum = 0.0;
    for (int i = std::max (0, from - 2000); i < from + n; ++i)
    {
        const double y = b.process (a.process (s[(size_t) i]));
        if (i >= from) sum += y * y;
    }
    return sum / n;
}
// First sample louder than a threshold.
inline int onset (const Signal& s, double threshold, int from = 0)
{
    for (int i = from; i < (int) s.size(); ++i) if (std::abs (s[(size_t) i]) >= threshold) return i;
    return -1;
}

// Real picks instead of steady tones. Plays single plucked notes through a shifter and
// asks how much of the sound, at the worst of four moments of the decay, lies on the
// partials of the shifted note, and how far the attack is from where it should be.
struct Plucks { double share = 1.0, earliest = 0.0, latest = 0.0; };
inline Plucks plucks (Unit& u, double semitones, std::initializer_list<int> notes)
{
    Plucks out;
    const double fs = u.fs();
    const int start = 8000, length = 4800;
    for (int n : notes)
    {
        const double hz = noteHz (n);
        Signal x = silence (48000);
        addPluck (x, fs, hz, 0.3, start, 38000, (uint32_t) n);
        const Signal y = u.fresh (x);
        const int late = u.fx().latencySamples();
        for (int t : { 2400, 4800, 9600, 19200 })
        {
            const auto from = y.begin() + start + late + t;
            Signal part (from, from + length), rest = part;
            for (int k = 1; k * hz < 14000.0 && k < 40; ++k)
            {
                const double f = k * hz * std::sqrt (1.0 + 4.0e-5 * k * k) * std::pow (2.0, semitones / 12.0);  // the stretch addPluck() gives the string
                if (f > 22000.0) break;
                remove (rest, line (rest, 0, length, fs, f), fs, f);
            }
            out.share = std::min (out.share, 1.0 - std::pow (rms (rest, 800, 3200) / rms (part, 800, 3200), 2.0));
        }
        const double ms = 1000.0 * (onset (y, 0.3 * peak (y)) - onset (x, 0.3 * peak (x)) - late) / fs;
        out.earliest = std::min (out.earliest, ms); out.latest = std::max (out.latest, ms);
    }
    return out;
}

// Processor time as a share of one core: the best of several passes.
inline double cpuPercent (Unit& u, const Signal& in, int passes = 4)
{
    double best = 1.0e9;
    for (int p = 0; p < passes; ++p)
    {
        Signal a = in, b = in;
        const auto t0 = std::chrono::steady_clock::now();
        u.run (a.data(), b.data(), (int) a.size());
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    return 100.0 * best / ((double) in.size() / u.fs());
}
} // namespace pitchtest
