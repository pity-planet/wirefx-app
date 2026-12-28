#pragma once
// Shared by the FilterTest programs. Measurements look only at samples that come out
// of a block; expected numbers come from research/specs/filter.json, from formulas
// written down here a second time, or from the solver in core/Circuit.h.

#include "../Source/dsp/core/Circuit.h"
#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/filter/register.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

namespace filtertest
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kVolts = 4.3629;           // digital full scale
using Complex = std::complex<double>;
using Signal = std::vector<float>;

inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-72s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool share (const std::string& name, double got, double want, double percent)  { return near (name, got, want, std::abs (want) * percent / 100.0); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

inline double db (double gain)  { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }

inline Signal sine (int n, double fs, double hz, double amp)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * hz * i / fs));
    return s;
}
inline Signal noise (int n, double peak, uint32_t seed)
{
    Signal s ((size_t) n);
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    for (auto& v : s) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (float) (peak * ((double) (x >> 11) / 4503599627370496.0 - 1.0)); }
    return s;
}

struct Pair { Signal l, r; };

// A block with its parameters by name.
class Subject
{
public:
    explicit Subject (const std::string& id, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerFilter (registry_);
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
    bool has (const std::string& id) const { for (const auto& p : def_->info.params) if (p.id == id) return true; return false; }
    Subject& set (const std::string& id, double v) { fx_->setParameter (index (id), (float) v); return *this; }
    Subject& settle()                              { fx_->reset(); return *this; }  // parameters at once at their targets, no memory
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

private:
    double fs_; int block_;
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
};

// Value of the transform of a signal at one frequency.
inline Complex transform (const Signal& s, double fs, double hz, int from = 0, int n = -1)
{
    const int end = n < 0 ? (int) s.size() : from + n;
    const Complex turn = std::polar (1.0, -2.0 * kPi * hz / fs);
    Complex sum = 0.0, w = 1.0;
    for (int i = from; i < end; ++i)
    {
        sum += (double) s[(size_t) i] * w;
        w *= turn;
        if ((i & 1023) == 0) w /= std::abs (w);
    }
    return sum;
}

// Small-signal response from one short impulse, for blocks that do not move by
// themselves. The impulse is small enough to stay in the straight part of every device.
// What the block does in silence, such as the noise it adds, is taken off.
class Response
{
public:
    explicit Response (Subject& u, bool right = false, double seconds = 1.0, double amp = 2.0e-3) : fs_ (u.fs())
    {
        Signal in ((size_t) (seconds * fs_), 0.0f);
        const Pair silent = u.settle().run (in);
        in[0] = (float) amp;
        const Pair out = u.settle().run (in);
        h_.resize (in.size());
        for (size_t i = 0; i < in.size(); ++i) h_[i] = (float) (((double) (right ? out.r : out.l)[i] - (right ? silent.r : silent.l)[i]) / amp);
    }
    Response (Signal impulseResponse, double fs) : fs_ (fs), h_ (std::move (impulseResponse)) {}
    Complex at (double hz) const  { return transform (h_, fs_, hz); }
    double gainDb (double hz) const { return db (std::abs (at (hz))); }

    struct Peak { double hz, db, q, exactQ; }; // exactQ: width found without the grid
    // Highest point between two frequencies. The width is searched on a grid of 0.2 %,
    // the way the numbers in the specification were found.
    Peak peak (double lo, double hi) const
    {
        const double a = std::log (lo), b = std::log (hi);
        double best = -1.0e9, x = a;
        constexpr int grid = 160;
        for (int i = 0; i <= grid; ++i) { const double t = a + (b - a) * i / grid, v = gainDb (std::exp (t)); if (v > best) { best = v; x = t; } }
        double l = std::max (a, x - (b - a) / grid), r = std::min (b, x + (b - a) / grid);
        for (int i = 0; i < 24; ++i) { const double p = l + (r - l) / 3.0, q = r - (r - l) / 3.0; if (gainDb (std::exp (p)) < gainDb (std::exp (q))) l = p; else r = q; }
        const double x0 = 0.5 * (l + r), top = gainDb (std::exp (x0));
        const auto edge = [&] (double dir)
        {
            double t = x0, step = 0.064;    // coarse first, then down to the grid
            while (step > 0.0019) { while (gainDb (std::exp (t + dir * step)) >= top - 3.0103 && std::abs (t - x0) < 4.0) t += dir * step; step *= 0.5; }
            return std::exp (t + dir * 0.002);
        };
        const auto finely = [&] (double dir)
        {
            double inside = 0.0, outside = std::abs (std::log (edge (dir)) - x0);
            for (int i = 0; i < 24; ++i) { const double t = 0.5 * (inside + outside); (gainDb (std::exp (x0 + dir * t)) >= top - 3.0103 ? inside : outside) = t; }
            return std::exp (x0 + dir * inside);
        };
        return { std::exp (x0), top, std::exp (x0) / (edge (1.0) - edge (-1.0)), std::exp (x0) / (finely (1.0) - finely (-1.0)) };
    }

private:
    double fs_;
    Signal h_;
};

// Amplitude of one sine inside a stretch, with a Hann window.
inline double amplitude (const Signal& s, int from, int n, double fs, double hz)
{
    Complex sum = 0.0; double weight = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n);
        sum += w * (double) s[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * i / fs);
        weight += w;
    }
    return 2.0 * std::abs (sum) / weight;
}
inline double rms (const Signal& s, int from, int n)
{
    double sum = 0.0;
    for (int i = from; i < from + n; ++i) sum += (double) s[(size_t) i] * s[(size_t) i];
    return std::sqrt (sum / n);
}
inline double peakOf (const Signal& s, int from = 0, int n = -1)
{
    double p = 0.0;
    const int end = n < 0 ? (int) s.size() : from + n;
    for (int i = from; i < end; ++i) p = std::max (p, (double) std::abs (s[(size_t) i]));
    return p;
}

// Strongest folded harmonic of a tone near `hz` against its fundamental, in dB. The
// tone sits on a prime bin, so a folded harmonic never hides under a true one.
inline double aliasDb (Subject& u, double hz, double levelDb)
{
    constexpr int n = 16384;
    int bin = (int) std::lround (hz * n / u.fs()) | 1;
    const auto prime = [] (int v) { for (int d = 3; d * d <= v; d += 2) if (v % d == 0) return false; return true; };
    while (! prime (bin)) bin += 2;
    Signal s ((size_t) (n + 16384));
    for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (fromDb (levelDb) * std::sin (2.0 * kPi * (double) ((long long) bin * (long long) i % n) / n));
    u.settle();
    const Signal out = u.run (s).l;
    const auto level = [&] (int k) { return amplitude (out, 16384, n, u.fs(), (double) k * u.fs() / n); };
    const double fundamental = level (bin);
    double worst = 0.0;
    for (int k = n / 2 / bin + 1; k < 120; ++k)
    {
        int f = (int) ((long long) k * bin % n);
        if (f > n / 2) f = n - f;
        if (f < 12 || f > n / 2 - 12 || f % bin < 6 || f % bin > bin - 6) continue;
        worst = std::max (worst, level (f));
    }
    return db (worst / fundamental);
}

// Percent of one core at 48 kHz, equal sides. The best of many short runs: on a busy
// machine some of them are left alone.
inline double cost (Subject& u)
{
    constexpr int n = 9600;
    const Signal guitar = noise (n, 0.3, 5);
    double best = 1.0e9;
    for (int pass = 0; pass < 30; ++pass)
    {
        Signal l = guitar, r = guitar;
        const auto t0 = std::chrono::steady_clock::now();
        u.run (l.data(), r.data(), n);
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    return 100.0 * best * 48000.0 / n;
}

// Eight plucked strings, half a second apart and damped after 0.42 s, `levelDb` overall.
inline Signal strings (double fs, double levelDb)
{
    const int n = (int) (4.0 * fs);
    Signal s ((size_t) n, 0.0f);
    mr::dsp::Noise dice (77);
    constexpr double pitch[] { 82.4, 123.5, 196.0, 110.0 };
    for (int k = 0; k < 8; ++k)
    {
        std::vector<double> loop ((size_t) std::lround (fs / pitch[k % 4]));
        for (double& x : loop) x = dice.next();
        double last = 0.0; size_t p = 0;
        for (int i = (int) (k * 0.5 * fs), end = i + (int) (0.42 * fs); i < end; ++i)
        {
            const double y = loop[p];
            loop[p] = 0.4975 * (y + last); last = y; p = (p + 1) % loop.size();
            s[(size_t) i] = (float) y;
        }
    }
    const double g = fromDb (levelDb) / rms (s, 0, n);
    for (float& x : s) x = (float) (x * g);
    return s;
}
// Octaves by which the middle of what a filter lets through falls between the start and the
// end of a note, mean of eight notes. Zero: it stands still while the string rings.
inline double noteSweep (Subject& u, double levelDb)
{
    const double fs = u.fs();
    const Signal in = strings (fs, levelDb), out = u.settle().run (in).l;
    constexpr int window = 2048;
    const auto middle = [&] (int at)
    {
        double sum = 0.0, all = 0.0;
        for (double hz = 120.0; hz < 6000.0; hz *= 1.12)
        {
            const double g = amplitude (out, at, window, fs, hz) / std::max (amplitude (in, at, window, fs, hz), 1.0e-6), w = std::pow (std::min (g, 20.0), 4.0);
            sum += w * std::log2 (hz); all += w;
        }
        return sum / all;
    };
    double fall = 0.0;
    for (int k = 0; k < 8; ++k) fall += middle ((int) ((k * 0.5 + 0.03) * fs)) - middle ((int) ((k * 0.5 + 0.36) * fs));
    return fall / 8.0;
}

// What every block owes the player, whatever it does. `linked`: one detector hears both
// sides on purpose, so that they move together.
// `loudest`: equalisers with 20 dB on every band need more room than anything else.
inline void contract (const std::string& id, bool linked = false, double loudest = 60.0)
{
    Subject u (id);
    const auto& info = u.info();
    const std::string who = id + ": ";
    const int n = 24000;
    for (const auto& p : info.params) if (p.def < p.min || p.def > p.max) yes (who + "default of " + p.id, false);

    // Random settings and hard signals, at four rates.
    double highest = 0.0; bool finite = true;
    uint32_t dice = 0x1234567u;
    const auto next = [&dice] { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return dice / 4294967296.0; };
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Subject v (id, fs, 37);
        Signal l = noise (n / 2, 0.8, 3), r = noise (n / 2, 0.8, 4);
        for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (0.5 * l[i] + ((i / 90) % 2 ? 0.7 : -0.7));
        for (int at = 0; at + 600 <= n / 2; at += 600)
        {
            for (size_t k = 0; k < info.params.size(); ++k)
            {
                const auto& p = info.params[k];
                const double x = next(), t = x < 0.2 ? 0.0 : (x > 0.8 ? 1.0 : next());
                double value = p.min + (p.max - p.min) * std::pow (t, 1.0 / p.skew);
                if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) value = std::round (value);
                if (next() < 0.4) v.fx().setParameter ((int) k, (float) value);
            }
            v.run (l.data() + at, r.data() + at, 600);
        }
        for (const auto* s : { &l, &r }) for (float x : *s) { finite = finite && std::isfinite (x); highest = std::max (highest, (double) std::abs (x)); }
    }
    yes (who + "finite at random settings and four rates", finite);
    between (who + "highest output at random settings, full scale", highest, 0.0, loudest);

    // Mono in stays mono unless the block says otherwise; reset() forgets everything.
    const Signal guitar = noise (n, 0.25, 9);
    const Pair first = u.settle().run (guitar), again = u.settle().run (guitar);
    double apart = 0.0;
    for (size_t i = 0; i < first.l.size(); ++i) apart = std::max (apart, (double) std::abs (first.l[i] - again.l[i]));
    between (who + "difference after reset()", apart, 0.0, 0.0);
    // One side changing late must not disturb the other.
    Signal right = guitar;
    for (size_t i = 9000; i < right.size(); ++i) right[i] = (float) (0.2 * right[i] + 0.1 * std::sin (0.03 * (double) i));
    const Pair two = u.settle().run (guitar, right);
    apart = 0.0;
    for (size_t i = 0; i < first.l.size(); ++i) apart = std::max (apart, (double) std::abs (first.l[i] - two.l[i]));
    if (! linked && id != "filter.mirror-wah") between (who + "left side while the right one plays something else", apart, 0.0, 1.0e-6);

    // Two different signals, then the same one on both sides. When the block goes back to
    // one channel, the right side must already sound like the left one.
    double jump = 0.0;
    for (const bool ringing : { false, true })
    {
        Subject v (id);
        if (ringing) for (const auto& p : info.params) if (p.id == "q" || p.id == "resonance" || p.id == "peak") v.set (p.id, p.max);
        Signal l = sine (144000, 48000.0, 196.0, 0.1), r = noise (144000, 0.2, 8);
        for (size_t i = 24000; i < r.size(); ++i) { if (ringing) l[i] = 0.0f; r[i] = l[i]; }
        const Pair out = v.settle().run (std::move (l), std::move (r));
        size_t k = out.l.size();
        while (k > 0 && out.l[k - 1] == out.r[k - 1]) --k;
        if (k > 24000 && k < out.l.size()) jump = std::max (jump, (double) std::abs (out.l[k - 1] - out.r[k - 1]));
    }
    between (who + "jump of the right side when both play the same again", jump, 0.0, 1.0e-5);

    // A second prepare() at another rate leaves nothing behind.
    {
        Subject a (id, 44100.0), b (id, 96000.0);
        b.run (noise (6000, 0.2, 2)); b.fx().prepare (44100.0, 512);
        const Signal in = noise (6000, 0.2, 3);
        const Pair x = a.settle().run (in), y = b.run (in);
        apart = 0.0;
        for (size_t i = 0; i < in.size(); ++i) apart = std::max ({ apart, (double) std::abs (x.l[i] - y.l[i]), (double) std::abs (x.r[i] - y.r[i]) });
        between (who + "difference after preparing for another rate", apart, 0.0, 0.0);
    }

    // tailSeconds() is true at any setting: 60 dB down by then. What lies below 15 Hz is a
    // coupling capacitor that empties, not a sound.
    double late = -10.0;
    for (int round = 0; round < 6; ++round)
    {
        Subject v (id);
        for (const auto& p : info.params)
        {
            const double x = next(), t = x < 0.3 ? 0.0 : (x > 0.7 ? 1.0 : next());
            double value = p.min + (p.max - p.min) * std::pow (t, 1.0 / p.skew);
            if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) value = std::round (value);
            if (p.id == "level" || p.id == "effect") value = p.def;
            if (p.id == "mix") value = p.max;
            v.set (p.id, value);
        }
        v.settle();
        const double says = v.fx().tailSeconds();
        if (says > 4.9) continue;                           // sings by itself
        const int off = 24000;
        Signal in = noise (off + (int) ((says + 0.8) * 48000.0), 0.3, 20 + (uint32_t) round);
        double slow = 0.0;
        for (int i = 0; i < (int) in.size(); ++i) { slow += 0.02 * (in[(size_t) i] - slow); in[(size_t) i] = i < off ? (float) (0.3 * in[(size_t) i] + 3.0 * slow) : 0.0f; }
        Signal out = v.run (in).l;
        mr::dsp::Biquad high; high.highpass (48000.0, 15.0, 0.7071);
        for (float& s : out) s = (float) high.process (s);
        const double top = peakOf (out, 0, off);
        int last = off;
        for (int i = off; i < (int) out.size(); ++i) if (std::abs (out[(size_t) i]) > 1.0e-3 * top) last = i;
        late = std::max (late, (last - off) / 48000.0 - says);
    }
    between (who + "longest ring at random settings, seconds past tailSeconds()", late, -10.0, 0.1);
}
} // namespace filtertest
