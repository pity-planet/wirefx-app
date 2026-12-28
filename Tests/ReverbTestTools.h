#pragma once
// Shared by the ReverbTest programs. Everything here measures the samples that come
// out of a block; filters, transforms and statistics are written again on purpose
// and never call the family's own code.
//
//   decay        backward-integrated energy of a band, straight line over a part of it
//   density      share of samples beyond one local standard deviation, against noise
//   flatness     spread and highest peak of the late spectrum once the decay is undone

#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/reverb/register.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace reverbtest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;
using Signal = std::vector<double>;

inline int failed = 0, total = 0;
inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-72s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool close (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool share (const std::string& name, double got, double want, double part) { return between (name, got, want - std::abs (want) * part, want + std::abs (want) * part); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

inline double db (double gain)      { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double powerDb (double p)    { return 10.0 * std::log10 (std::max (p, 1.0e-40)); }
inline double fromDb (double d)     { return std::pow (10.0, d / 20.0); }
inline double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

struct Pair { Signal l, r; double fs = 48000.0; size_t size() const { return l.size(); } };

// --- running a block -----------------------------------------------------------------
class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerReverb (registry_);
        def_ = registry_.find (id);
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, block);
        for (const auto& p : def_->info.params) values_.push_back (p.def);
    }
    int find (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        return -1;
    }
    int index (const std::string& id) const
    {
        const int i = find (id);
        if (i < 0) { std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str()); std::exit (1); }
        return i;
    }
    Unit& set (const std::string& id, double v) { const int i = index (id); values_[(size_t) i] = v; fx_->setParameter (i, (float) v); return *this; }
    double get (const std::string& id) const    { return values_[(size_t) index (id)]; }
    // The reverb alone at full level, tail left to ring.
    Unit& wet()
    {
        if (find ("mixer") >= 0) return *this;              // the hardware never lets go of the dry sound
        if (find ("direct") >= 0) { set ("direct", 0); if (find ("level") >= 0) set ("level", 100); else set ("level1", 100).set ("level2", 100); }
        else if (find ("dry") >= 0) { set ("dry", 0); if (find ("wet") >= 0) set ("wet", 10); }      // some have only a knob for the dry sound
        else if (find ("mix") >= 0) set ("mix", 100);
        else { set ("level", 100); subtract_ = true; }      // the dry sound always passes: taken away afterwards
        if (find ("trails") >= 0) set ("trails", 1);
        return *this;
    }
    Unit& reset()                      { fx_->reset(); return *this; }
    mr::Effect& fx()                   { return *fx_; }
    const mr::EffectInfo& info() const { return def_->info; }
    double fs() const                  { return fs_; }

    Pair run (const Signal& l, const Signal& r)
    {
        std::vector<float> a, b;
        for (double v : l) a.push_back ((float) v);
        for (double v : r) b.push_back ((float) v);
        for (size_t i = 0; i < a.size(); i += (size_t) block_)
        {
            mr::Block k;
            k.left = a.data() + i; k.right = b.data() + i; k.numSamples = (int) std::min ((size_t) block_, a.size() - i);
            fx_->process (k);
        }
        Pair p { Signal (a.begin(), a.end()), Signal (b.begin(), b.end()), fs_ };
        if (subtract_) for (size_t i = 0; i < l.size(); ++i) { p.l[i] -= (float) l[i]; p.r[i] -= (float) r[i]; }
        return p;
    }
    Pair run (const Signal& mono) { return run (mono, mono); }
    // Response to one sample of height 1, measured with a height the float path likes.
    Pair impulse (double seconds, double height = 0.5)
    {
        reset();
        Signal x ((size_t) (seconds * fs_), 0.0);
        x[0] = height;
        Pair p = run (x);
        for (auto* s : { &p.l, &p.r }) for (double& v : *s) v /= height;
        return p;
    }

private:
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
    std::vector<double> values_;
    double fs_;
    int block_;
    bool subtract_ = false;
};

// --- signals ---------------------------------------------------------------------------
inline Signal sine (double seconds, double fs, double hz, double amp, double onSeconds = 1.0e9, double fade = 0.005)
{
    Signal s ((size_t) (seconds * fs));
    for (size_t i = 0; i < s.size(); ++i)
    {
        const double t = (double) i / fs;
        double g = t < onSeconds ? 1.0 : 0.0;
        if (t < fade) g *= 0.5 - 0.5 * std::cos (kPi * t / fade);
        if (t < onSeconds && t > onSeconds - fade) g *= 0.5 - 0.5 * std::cos (kPi * (onSeconds - t) / fade);
        s[i] = amp * g * std::sin (2.0 * kPi * hz * t);
    }
    return s;
}
inline Signal noise (double seconds, double fs, double rms, uint64_t seed = 77, double onSeconds = 1.0e9)
{
    Signal s ((size_t) (seconds * fs));
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    const auto unit = [&x] { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return ((double) (x >> 11) + 1.0) / 9007199254740994.0; };
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = (double) i / fs < onSeconds ? rms * std::sqrt (-2.0 * std::log (unit())) * std::cos (2.0 * kPi * unit()) : 0.0;
    return s;
}

// --- filters ----------------------------------------------------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    enum Type { low, high, band };
    static Biquad make (Type t, double fs, double f, double q)
    {
        const double w = 2.0 * kPi * std::min (f, 0.49 * fs) / fs, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + a);
        Biquad b; b.a1 = -2.0 * c * n; b.a2 = (1.0 - a) * n;
        if (t == low)       { b.b0 = b.b2 = 0.5 * (1.0 - c) * n; b.b1 = (1.0 - c) * n; }
        else if (t == high) { b.b0 = b.b2 = 0.5 * (1.0 + c) * n; b.b1 = -(1.0 + c) * n; }
        else                { b.b0 = a * n; b.b2 = -a * n; }
        return b;
    }
    void run (Signal& s) const
    {
        double z1 = 0, z2 = 0;
        for (double& v : s) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; v = y; }
    }
};
// Octave band, Butterworth of fourth order on each side.
inline Signal octave (Signal s, double fs, double f)
{
    for (double q : { 0.541196, 1.306563 }) { Biquad::make (Biquad::high, fs, f / std::sqrt (2.0), q).run (s); Biquad::make (Biquad::low, fs, f * std::sqrt (2.0), q).run (s); }
    return s;
}
// Third-octave band from three detuned resonators.
inline Signal third (Signal s, double fs, double f)
{
    const double w = std::pow (2.0, 1.0 / 6.0) - std::pow (2.0, -1.0 / 6.0);
    Biquad::make (Biquad::band, fs, f, 1.0 / w).run (s);
    Biquad::make (Biquad::band, fs, f * (1.0 + 0.433 * w), 2.0 / w).run (s);
    Biquad::make (Biquad::band, fs, f * (1.0 - 0.433 * w), 2.0 / w).run (s);
    return s;
}
inline Signal narrow (Signal s, double fs, double f, double q) { const auto b = Biquad::make (Biquad::band, fs, f, q); b.run (s); b.run (s); return s; }

// --- decay ---------------------------------------------------------------------------------
inline double energy (const Signal& s, double fs, double from, double to)
{
    double e = 0.0;
    for (size_t i = (size_t) std::max (0.0, from * fs); i < std::min (s.size(), (size_t) (to * fs)); ++i) e += s[i] * s[i];
    return e;
}
inline double energy (const Pair& p, double from, double to) { return energy (p.l, p.fs, from, to) + energy (p.r, p.fs, from, to); }

// Time for 60 dB, from the straight line through the backward-integrated energy
// between two levels.
inline double decayOf (const Signal& l, const Signal& r, double fs, double from, double to)
{
    std::vector<double> sum (l.size());
    double e = 0.0;
    for (size_t i = l.size(); i-- > 0;) { e += l[i] * l[i] + r[i] * r[i]; sum[i] = e; }
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (size_t i = 0; i < l.size(); i += 16)
    {
        const double d = powerDb (sum[i] / e), t = (double) i / fs;
        if (d <= from && d >= to) { ++n; sx += t; sy += d; sxx += t * t; sxy += t * d; }
    }
    return -60.0 * (n * sxx - sx * sx) / (n * sxy - sx * sy);
}
inline double bandDecay (const Pair& p, double hz, double from = -5.0, double to = -35.0)
{
    return hz < 1000.0 ? decayOf (octave (p.l, p.fs, hz), octave (p.r, p.fs, hz), p.fs, from, to) : decayOf (third (p.l, p.fs, hz), third (p.r, p.fs, hz), p.fs, from, to);
}

// --- density of echoes ------------------------------------------------------------------------
inline std::vector<std::pair<double, double>> density (const Signal& h, double fs)
{
    const int half = (int) std::lround (0.01 * fs), step = (int) std::lround (0.001 * fs);
    std::vector<double> w; double sum = 0.0;
    for (int i = -half; i <= half; ++i) { w.push_back (0.5 + 0.5 * std::cos (kPi * i / (half + 1))); sum += w.back(); }
    std::vector<std::pair<double, double>> out;
    for (int c = half; c + half < (int) h.size(); c += step)
    {
        double e = 0.0, k = 0.0;
        for (int i = -half; i <= half; ++i) e += w[(size_t) (i + half)] * h[(size_t) (c + i)] * h[(size_t) (c + i)];
        const double s = std::sqrt (e / sum);
        if (s > 1.0e-12) for (int i = -half; i <= half; ++i) if (std::abs (h[(size_t) (c + i)]) > s) k += w[(size_t) (i + half)];
        out.push_back ({ 1000.0 * c / fs, k / sum / 0.317310508 });
    }
    return out;
}
// When it first reaches 0.9 and stays there on the mean of the next 20 ms.
inline double dense (const Signal& h, double fs)
{
    const auto p = density (h, fs);
    for (size_t i = 0; i + 20 < p.size(); ++i)
    {
        double mean = 0.0;
        for (size_t j = 0; j < 20; ++j) mean += p[i + j].second / 20.0;
        if (p[i].second >= 0.9 && mean >= 0.9) return p[i].first;
    }
    return 1.0e9;
}

// --- spectrum -----------------------------------------------------------------------------------
inline void fft (std::vector<Complex>& d)
{
    const size_t n = d.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (d[i], d[j]); }
    std::vector<Complex> turn (n / 2);
    for (size_t k = 0; k < n / 2; ++k) turn[k] = std::polar (1.0, -2.0 * kPi * (double) k / (double) n);
    for (size_t len = 2; len <= n; len <<= 1)
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const Complex w = turn[k * (n / len)], a = d[i + k], b = d[i + k + len / 2];
                const Complex t (b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                d[i + k] = a + t; d[i + k + len / 2] = a - t;
            }
}
// Power per bin of a Hann-windowed stretch; `size` a power of two.
inline std::vector<double> spectrum (const Signal& s, double fs, double start, size_t size, double undo = 0.0)
{
    std::vector<Complex> d (size);
    const auto at = (size_t) (start * fs);
    for (size_t i = 0; i < size && at + i < s.size(); ++i) d[i] = s[at + i] * std::exp (undo * (double) i) * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) size));
    fft (d);
    std::vector<double> p (size / 2);
    for (size_t k = 0; k < p.size(); ++k) p[k] = std::norm (d[k]);
    return p;
}
struct Flat { double spread, peak; };
inline Flat flatness (const Signal& h, double fs, double start, double seconds)
{
    size_t size = 4096;
    while (size * 1.41 < seconds * fs) size <<= 1;
    const double half = (double) size / 2.0 / fs, slope = std::log (energy (h, fs, start, start + half) / energy (h, fs, start + half, start + 2.0 * half)) / (double) size;
    const auto p = spectrum (h, fs, start, size, slope);
    const double df = fs / (double) size;
    const int lo = (int) std::ceil (300.0 / df), hi = (int) (6000.0 / df), w = (int) std::lround (100.0 / df);
    double n = 0, sx = 0, sxx = 0, peak = -99.0;
    for (int i = lo + w; i < hi - w; ++i)
    {
        double mean = 0.0;
        for (int j = -w; j <= w; ++j) mean += p[(size_t) (i + j)] / (2 * w + 1);
        const double d = powerDb (p[(size_t) i] / mean);
        ++n; sx += d; sxx += d * d; peak = std::max (peak, d);
    }
    return { std::sqrt (sxx / n - sx * sx / n / n), peak };
}
inline double correlation (const Pair& p, double from, double to)
{
    double x = 0, y = 0, z = 0;
    for (size_t i = (size_t) (from * p.fs); i < std::min (p.size(), (size_t) (to * p.fs)); ++i) { x += p.l[i] * p.l[i]; y += p.r[i] * p.r[i]; z += p.l[i] * p.r[i]; }
    return z / std::sqrt (x * y + 1.0e-60);
}
// Level of a tone near `hz` in a stretch, dB, power of the bins around it.
inline double toneDb (const Signal& s, double fs, double start, size_t size, double hz, double width = 0.02)
{
    const auto p = spectrum (s, fs, start, size);
    const double df = fs / (double) size;
    double sum = 0.0;
    for (size_t k = (size_t) std::max (1.0, hz * (1.0 - width) / df); k <= (size_t) (hz * (1.0 + width) / df) + 1 && k < p.size(); ++k) sum += p[k];
    return powerDb (sum);
}
// Centre of gravity of the power around `hz`, within `width` of it.
inline double centre (const Signal& s, double fs, double start, size_t size, double hz, double width)
{
    const auto p = spectrum (s, fs, start, size);
    const double df = fs / (double) size;
    double sum = 0.0, moment = 0.0;
    for (size_t k = (size_t) std::max (1.0, hz * (1.0 - width) / df); k <= (size_t) (hz * (1.0 + width) / df) + 1 && k < p.size(); ++k) { sum += p[k]; moment += p[k] * (double) k * df; }
    return moment / sum;
}
// Largest energy of a 1 ms step against the mean of the 10 ms around it, both sides.
// Steps more than 10 dB below the loudest one are no reflections anybody could hear.
inline double step (const Pair& p, double from, double to)
{
    std::vector<double> e;
    for (double t = from - 0.005; t < to + 0.005; t += 0.001) e.push_back (energy (p, t, t + 0.001));
    double worst = -99.0; const double loudest = *std::max_element (e.begin(), e.end());
    for (size_t i = 5; i + 5 < e.size(); ++i) { if (e[i] < 0.1 * loudest) continue; double m = 0.0; for (size_t j = i - 5; j < i + 5; ++j) m += e[j] / 10.0; worst = std::max (worst, powerDb (e[i] / m)); }
    return worst;
}
struct Build { double peak, tenth, half, energyHalf; }; // ms
inline Build buildUp (const Pair& p, double window)
{
    const auto w = (size_t) (window * p.fs), hop = (size_t) (0.001 * p.fs);
    std::vector<double> e; double s = 0, all = 0, cum = 0, middle = 0;
    for (size_t i = 0; i < p.size(); ++i) all += p.l[i] * p.l[i] + p.r[i] * p.r[i];
    for (size_t i = 0; i < p.size(); ++i)
    {
        const double x = p.l[i] * p.l[i] + p.r[i] * p.r[i];
        cum += x; if (middle == 0.0 && cum >= 0.5 * all) middle = 1000.0 * (double) i / p.fs;
        s += x; if (i >= w) s -= p.l[i - w] * p.l[i - w] + p.r[i - w] * p.r[i - w];
        if (i % hop == 0) e.push_back (s);
    }
    const auto top = std::max_element (e.begin(), e.end());
    const auto first = [&] (double part) { return (double) (std::find_if (e.begin(), e.end(), [&] (double v) { return v > *top * part; }) - e.begin()); };
    return { (double) (top - e.begin()), first (0.1), first (0.5), middle };
}

// Time in ms and height of the largest sample in a stretch, between the samples.
struct Peak { double ms, height; };
inline Peak largest (const Signal& h, double fs, double fromMs, double toMs)
{
    size_t best = (size_t) (0.001 * fromMs * fs);
    for (size_t i = best; i <= (size_t) (0.001 * toMs * fs) && i < h.size(); ++i) if (std::abs (h[i]) > std::abs (h[best])) best = i;
    if (best == 0 || best + 1 >= h.size()) return { 1000.0 * (double) best / fs, h[best] };
    const double s = h[best] < 0.0 ? -1.0 : 1.0, a = s * h[best - 1], b = s * h[best], c = s * h[best + 1], bend = a - 2.0 * b + c;
    return { 1000.0 * ((double) best + (bend < 0.0 ? 0.5 * (a - c) / bend : 0.0)) / fs, h[best] };
}
// Loudest place of a tail: a peak that has to stand out in the 0.4 ms around `ms`.
inline double arrival (const Signal& h, double fs, double ms) { return largest (h, fs, ms - 0.2, ms + 0.2).ms; }

// Complex envelope of a tone around `hz`, every `hop` samples, `band` wide.
inline std::vector<Complex> envelope (const Signal& s, double fs, double hz, double band, int hop)
{
    std::vector<Complex> out;
    const double k = 1.0 - std::exp (-2.0 * kPi * band / fs);
    Complex a = 0.0, b = 0.0, c = 0.0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        a += k * (s[i] * std::polar (2.0, -2.0 * kPi * hz * (double) i / fs) - a); b += k * (a - b); c += k * (b - c);
        if (i % (size_t) hop == 0) out.push_back (c);
    }
    return out;
}
// Spread of the power around its centre, in Hz, within `reach` of `hz`.
inline double lineWidth (const Pair& p, double start, size_t size, double hz, double reach)
{
    const auto a = spectrum (p.l, p.fs, start, size), b = spectrum (p.r, p.fs, start, size);
    const double df = p.fs / (double) size;
    double n = 0, m = 0, v = 0;
    for (size_t k = (size_t) ((hz - reach) / df); k <= (size_t) ((hz + reach) / df); ++k) { const double q = a[k] + b[k]; n += q; m += q * (double) k * df; }
    m /= n;
    for (size_t k = (size_t) ((hz - reach) / df); k <= (size_t) ((hz + reach) / df); ++k) { const double d = (double) k * df - m; v += (a[k] + b[k]) * d * d; }
    return std::sqrt (v / n);
}
// Width of a power spectrum around `hz` at -20 dB, smoothed over about 3 Hz.
inline double width20 (const std::vector<double>& p, double df, double hz)
{
    const int c = (int) (hz / df), r = (int) (80.0 / df), w = std::max (1, (int) (1.0 / df));
    std::vector<double> s ((size_t) (2 * r + 1));
    for (int k = -r; k <= r; ++k) for (int j = -w; j <= w; ++j) s[(size_t) (k + r)] += p[(size_t) (c + k + j)];
    const double floor = 0.01 * *std::max_element (s.begin(), s.end());
    size_t a = 0, b = s.size() - 1;
    while (s[a] < floor) ++a;
    while (s[b] < floor) --b;
    return (double) (b - a) * df;
}
// The ducker of the blocks with Duck Sens, Pre and Post: -20 dBFS into a threshold of -35.
inline void checkDucker (const std::string& id)
{
    Signal in = sine (3.0, 48000.0, 440.0, fromDb (-20.0), 2.0);
    Unit open (id), ducked (id);
    for (Unit* u : { &open, &ducked }) { u->wet(); u->set ("moddepth", 0).set ("ducksens", 50); }
    ducked.set ("duckpost", 50);
    open.reset(); ducked.reset();
    const Pair a = open.run (in), b = ducked.run (in);
    const auto down = [&] (double from, double to) { return powerDb (energy (b, from, to) / energy (a, from, to)); };
    close (id + ": Duck Post 50 while playing, dB", down (1.0, 1.9), -15.0, 2.0);
    between (id + ": and 600 ms after, dB", down (2.6, 2.65), -1.0, 0.2);
}

// --- all blocks alike --------------------------------------------------------------------------------
inline std::vector<std::string> all()
{
    mr::Registry r; mr::registerReverb (r);
    std::vector<std::string> ids;
    for (const auto& d : r.all()) ids.push_back (d->info.id);
    return ids;
}
inline std::string timeOf (const Unit& u) { return u.find ("time") >= 0 ? "time" : (u.find ("decay") >= 0 ? "decay" : ""); }

// Settings under which a tail is a plain tail.
inline void plain (Unit& u)
{
    u.wet();
    for (const char* p : { "feedback", "intensity", "pitchmix", "ducking", "level1", "level2" }) if (u.find (p) >= 0 && u.info().id != "reverb.two-spaces" && u.info().id != "reverb.sky-wash") u.set (p, 0);
    if (u.find ("predelay") >= 0) u.set ("predelay", 0);
}

// --- the checks every tank has to pass -------------------------------------------------------------
struct Tank
{
    std::string id;
    std::array<double, 7> decay;             // 125 Hz to 8 kHz, seconds
    double denseBefore;                      // ms
    double sidesLow = 0.0, sidesHigh = 0.2;  // magnitude of the correlation of the sides
    bool late = false;                       // starts with a build-up or a second slope: from -20 to -50 dB
    std::function<void (Unit&)> prepare = [] (Unit&) {};
    double from = -5.0, to = -35.0;          // stretch of the decay the line is laid through
    bool flat = true;                        // look at the late spectrum as well
};
inline constexpr double kBand[7] { 125, 250, 500, 1000, 2000, 4000, 8000 };

inline Pair checkTank (const Tank& t, double fs = 48000.0)
{
    Unit u (t.id, fs);
    u.wet();
    double wait = 0.0;                       // the shortest pre-delay
    if (const int i = u.find ("predelay"); i >= 0) { wait = u.info().params[(size_t) i].min; u.set ("predelay", wait); }
    t.prepare (u);
    const double from = t.late ? -20.0 : t.from, to = t.late ? -50.0 : t.to;
    const double middle = t.decay[3];
    const Pair h = u.impulse (std::clamp (middle * (t.late ? 1.6 : 1.15) + 0.6, 1.2, 14.0));
    for (size_t b = 0; b < 7; ++b)
    {
        const double width = kBand[b] < 1000.0 ? 0.7071 * kBand[b] : 0.2316 * kBand[b];
        const std::string band = t.id + ", " + std::to_string ((int) kBand[b]) + " Hz: ";
        share (band + "decay on the display, s", u.fx().readout ((int) b), t.decay[b], 0.10);
        if (width * t.decay[b] < 16.0) continue; // too few resonances to lay a line through
        share (band + "decay of the sound, s", bandDecay (h, kBand[b], from, to), u.fx().readout ((int) b), 0.10);
    }
    if (t.denseBefore > 0.0) between (t.id + ": dense after, ms", dense (h.l, fs) - wait, 0, t.denseBefore);
    if (t.flat)
    {
        const Flat f = flatness (h.l, fs, std::min (0.8, 0.1 + 0.15 * middle), std::clamp (0.35 * middle, 0.17, 0.68));
        between (t.id + ": spread of the late spectrum, dB", f.spread, 0, 7.5);
        between (t.id + ": highest peak of the late spectrum, dB", f.peak, 0, 15.0);
    }
    between (t.id + ": correlation of the sides", std::abs (correlation (h, 0.1, 0.6)), t.sidesLow, t.sidesHigh);
    return h;
}
} // namespace reverbtest
