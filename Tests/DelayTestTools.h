#pragma once
// Shared by the DelayTest programs. Every measurement works on samples that come out
// of a block; nothing in here calls the family's own code.

#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/delay/register.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace delaytest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;
using Signal = std::vector<float>;

inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-74s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

inline double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }
inline double cents (double got, double want) { return 1200.0 * std::log2 (got / want); }

// --- signals ----------------------------------------------------------------------------
inline Signal sine (int n, double fs, double hz, double amp, double phase = 0.0)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * hz * i / fs + phase));
    return s;
}
// A tone that fades in and out within `edge` samples, in silence.
inline Signal burst (int n, double fs, double hz, double amp, int from, int length, int edge)
{
    Signal s ((size_t) n);
    for (int i = 0; i < length && from + i < n; ++i)
    {
        const double e = std::min (1.0, std::min (i, length - 1 - i) / (double) std::max (edge, 1));
        s[(size_t) (from + i)] = (float) (amp * (0.5 - 0.5 * std::cos (kPi * e)) * std::sin (2.0 * kPi * hz * i / fs));
    }
    return s;
}
inline Signal pulse (int n, double amp, int at = 0) { Signal s ((size_t) n); s[(size_t) at] = (float) amp; return s; }
inline Signal noise (int n, double peak, uint32_t seed)
{
    Signal s ((size_t) n);
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    for (auto& v : s) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (float) (peak * ((double) (x >> 11) / 4503599627370496.0 - 1.0)); }
    return s;
}

// --- a block, its parameters by name ---------------------------------------------------------
struct Pair { Signal l, r; };

class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerDelay (registry_);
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
    bool has (const std::string& id) const
    {
        return std::any_of (def_->info.params.begin(), def_->info.params.end(), [&] (const auto& p) { return p.id == id; });
    }
    Unit& set (const std::string& id, double v)      { fx_->setParameter (index (id), (float) v); return *this; }
    Unit& maybe (const std::string& id, double v)    { return has (id) ? set (id, v) : *this; }
    Unit& defaults() { for (size_t i = 0; i < def_->info.params.size(); ++i) fx_->setParameter ((int) i, def_->info.params[i].def); return *this; }
    Unit& tempo (double bpm)                         { bpm_ = bpm; return *this; }
    Unit& settle()                                   { fx_->reset(); return *this; }
    mr::Effect& fx()                                 { return *fx_; }
    const mr::EffectInfo& info() const               { return def_->info; }
    double fs() const                                { return fs_; }

    void run (float* l, float* r, int n)
    {
        for (int i = 0; i < n; i += block_)
        {
            mr::Block b;
            b.left = l + i; b.right = r + i; b.numSamples = std::min (block_, n - i);
            b.transport.bpm = bpm_;
            fx_->process (b);
        }
    }
    Pair run (Signal l, Signal r) { run (l.data(), r.data(), (int) l.size()); return { std::move (l), std::move (r) }; }
    Pair run (const Signal& both) { return run (both, both); }
    Pair quiet (int n)            { return run (Signal ((size_t) n), Signal ((size_t) n)); }

private:
    double fs_, bpm_ = 120.0; int block_;
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
};

// --- measuring -----------------------------------------------------------------------------------
// Amplitude and phase of one sine inside a stretch, Hann window. The phase refers to sample 0, as in sine().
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

// Response at one frequency of whatever a pulse left between `from` and `from + n`.
inline double response (const Signal& h, int from, int n, double fs, double hz)
{
    Complex sum = 0.0;
    for (int i = from; i < from + n; ++i) sum += (double) h[(size_t) i] * std::polar (1.0, -2.0 * kPi * hz * (i - from) / fs);
    return db (std::abs (sum));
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
// Centre of the energy between two samples, counted from sample 0.
inline double centre (const Signal& s, int from, int n)
{
    double sum = 0.0, weight = 0.0;
    for (int i = from; i < from + n; ++i) { const double e = (double) s[(size_t) i] * s[(size_t) i]; sum += e * i; weight += e; }
    return weight > 0.0 ? sum / weight : std::nan ("");
}
// Frequency of the strongest sine near `guess`, from the turn of its phase between two halves of the stretch.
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
// Frequency over time of a tone around `carrier`: complex demodulation, low-pass by a
// Hann window of `width` samples, phase steps. One value per sample from `from` on.
inline std::vector<double> track (const Signal& s, int from, int n, double fs, double carrier, int width)
{
    std::vector<double> window ((size_t) width);
    for (int i = 0; i < width; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / width);
    std::vector<double> out;
    Complex last = 0.0;
    constexpr int step = 16;
    for (int i = from; i + width < from + n; i += step)
    {
        Complex sum = 0.0;
        for (int k = 0; k < width; ++k) sum += window[(size_t) k] * (double) s[(size_t) (i + k)] * std::polar (1.0, -2.0 * kPi * carrier * (i + k) / fs);
        if (last != 0.0) out.push_back (carrier + std::arg (sum / last) * fs / (2.0 * kPi * step));
        last = sum;
    }
    return out; // values are 16 samples apart
}
// Processor time as a share of one core. The same second runs several times and the
// fastest pass of every 512 samples counts, so other programs hardly disturb it.
inline double cpuPercent (Unit& u, const Signal& l, const Signal& r, int passes = 8)
{
    constexpr int chunk = 512;
    const int n = std::min ((int) l.size(), (int) u.fs()) / chunk * chunk;
    std::vector<double> best ((size_t) (n / chunk), 1.0e9);
    for (int p = 0; p < passes; ++p)
    {
        Signal a = l, b = r;
        u.settle();
        for (int i = 0; i < n; i += chunk)
        {
            const auto t0 = std::chrono::steady_clock::now();
            u.run (a.data() + i, b.data() + i, chunk);
            auto& t = best[(size_t) (i / chunk)];
            t = std::min (t, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
    }
    double sum = 0.0;
    for (double t : best) sum += t;
    return 100.0 * sum / (n / u.fs());
}
// A plucked string: three partials with a decay, for level checks.
inline Signal pluck (int n, double fs, double hz, double amp)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs, e = std::exp (-t * 3.0) * std::min (1.0, t * 1000.0);
        s[(size_t) i] = (float) (amp * e * (0.6 * std::sin (2 * kPi * hz * t) + 0.3 * std::sin (4 * kPi * hz * t) + 0.1 * std::sin (6 * kPi * hz * t)));
    }
    return s;
}

// --- checks every block has to pass ------------------------------------------------------------------
// `seconds` of noise bursts with every control at its maximum, silence after reset(), equal runs, tempo.
struct Common { double cpuLimit = 2.0, levelDb = 3.0, silenceDb = -90.0, loud = 4.0, tiltDb = 0.7; bool centred = true; };
// Wet response at 3 kHz against 300 Hz at the default setting, nothing moving.
inline double wetTilt (const std::string& id, double rate)
{
    Unit u (id, rate);
    u.maybe ("mix", 100).maybe ("blend", 10).maybe ("moddepth", 0).maybe ("mod", 0).maybe ("wow", 0).maybe ("wobble", 0).maybe ("noise", 0);
    for (const char* loop : { "feedback", "intensity", "sustain", "repeats", "persist" }) u.maybe (loop, 0);
    if (u.has ("length")) u.set ("selector", 0);
    double got[2];
    int k = 0;
    for (double hz : { 3000.0, 300.0 })
    {
        u.settle();
        const int n = (int) (1.4 * rate);
        got[k++] = level (u.run (sine (n, rate, hz, 0.01)).l, (int) (0.9 * rate), (int) (0.4 * rate), rate, hz);
    }
    return got[0] - got[1];
}
inline void common (const std::string& id, const Common& c = {})
{
    std::printf ("--- %s: common checks\n", id.c_str());
    const double fs = 48000.0;
    Unit u (id, fs);
    const auto& ps = u.info().params;

    u.settle();
    const auto quiet = u.quiet ((int) (2 * fs));
    between (id + ": silence in, dBFS out", db (std::max (peak (quiet.l), peak (quiet.r))), -500, c.silenceDb);

    const auto phrase = noise ((int) fs, 0.3, 7);
    u.settle(); const auto first = u.run (phrase);
    u.settle(); const auto second = u.run (phrase);
    yes (id + ": two runs after reset() are identical", first.l == second.l && first.r == second.r);
    u.settle();
    const auto after = u.quiet ((int) fs);
    yes (id + ": reset() forgets", after.l == Signal (quiet.l.begin(), quiet.l.begin() + (int) fs) && after.r == Signal (quiet.r.begin(), quiet.r.begin() + (int) fs));

    {
        // The balance against bypass, over a phrase of plucked notes at -18 dBFS.
        Signal notes;
        for (double hz : { 110.0, 164.8, 220.0, 293.7, 196.0, 146.8 }) { const auto p = pluck ((int) (0.5 * fs), fs, hz, 0.126 / 0.7); notes.insert (notes.end(), p.begin(), p.end()); }
        u.defaults().settle();
        const auto out = u.run (notes);
        if (c.centred) yes (id + ": mono stays in the middle", out.l == out.r);
        between (id + ": default setting against bypass, dB", db (std::sqrt (0.5 * (std::pow (rms (out.l, 0, (int) notes.size()), 2) + std::pow (rms (out.r, 0, (int) notes.size()), 2))) / rms (notes, 0, (int) notes.size())), -c.levelDb, c.levelDb);
        between (id + ": CPU share of one core at 48 kHz, %", cpuPercent (u, notes, notes), 0, c.cpuLimit);
    }

    const double here = wetTilt (id, 48000);
    for (double rate : { 44100.0, 96000.0 }) near (id + ": 3 kHz re 300 Hz of a repeat, " + std::to_string ((int) rate) + " Hz against 48000, dB", wetTilt (id, rate), here, c.tiltDb);

    for (size_t i = 0; i < ps.size(); ++i) u.fx().setParameter ((int) i, ps[i].max);
    u.settle();
    double top = 0.0, late = 0.0;
    bool finite = true;
    for (int s = 0; s < 20; ++s)
    {
        const auto in = s < 4 ? noise ((int) fs, 0.5, (uint32_t) s + 11) : Signal ((size_t) fs);
        const auto out = u.run (in);
        for (const auto* side : { &out.l, &out.r }) for (float x : *side) finite = finite && std::isfinite (x);
        const double p = std::max (peak (out.l), peak (out.r));
        top = std::max (top, p); if (s > 16) late = std::max (late, p);
    }
    yes (id + ": 20 s with every control at its maximum, finite", finite);
    between (id + ": the same, largest peak", top, 0, c.loud);
    between (id + ": the same, last 3 s against the peak", late / std::max (top, 1.0e-9), 0, 1.0001);
}
// Energy centre of the first repeat with the mix fully wet; `setup` is applied first.
template <typename Fn>
double firstRepeatMs (const std::string& id, double ms, double bpm, Fn&& setup, double fs = 48000.0, double pulseLevel = 0.25)
{
    Unit u (id, fs);
    u.tempo (bpm);
    setup (u);
    u.settle();
    const int at = (int) fs / 20, n = (int) ((ms * 1.5 + 60.0) * 0.001 * fs) + at;
    const auto out = u.run (pulse (n, pulseLevel, at));
    const int from = at + (int) (ms * 0.0005 * fs);
    return (centre (out.l, from, n - from) - at) * 1000.0 / fs;
}
// The same with a burst of 1 kHz, for machines whose own hiss would count in a pulse.
template <typename Fn>
double burstRepeatMs (const std::string& id, double ms, double bpm, Fn&& setup, double fs = 48000.0)
{
    Unit u (id, fs);
    u.tempo (bpm);
    setup (u);
    u.settle();
    const int length = (int) (0.03 * fs), at = (int) (0.001 * ms * fs);
    const auto x = burst (at + 3 * length, fs, 1000.0, 0.03, 0, length, length / 2);
    const auto y = u.run (x).l;
    return (centre (y, at - length / 2, 2 * length) - centre (x, 0, length)) * 1000.0 / fs;
}
} // namespace delaytest
