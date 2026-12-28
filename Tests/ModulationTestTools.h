#pragma once
// Shared by the ModulationTest programs: running a block by parameter names,
// measuring what comes out, and a nodal solver that knows nothing of the
// family's own code. Its netlists are text, typed in from the specification.

#include "../Source/dsp/core/Dsp.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/modulation/register.h"

#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <string>

namespace modulationtest
{
constexpr double kPi = 3.14159265358979323846, kFull = 4.3629; // volts at digital full scale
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
inline bool within (const std::string& name, double got, double want, double percent) { return near (name, got, want, std::abs (want) * percent / 100.0); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }
inline double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-20)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }
inline std::string text (const char* format, double a = 0, double b = 0, double c = 0) { char s[200]; std::snprintf (s, sizeof s, format, a, b, c); return s; }

// --- nodal analysis at one frequency ---------------------------------------------------
// One part per line: "R a b 47k", "C a b 6.8n", "O plus minus out" (ideal op-amp),
// "F base emitter" (follower), "G a b c d 1.5u" (a current of 1.5u times the voltage
// c - d, from a to b), "V node" (a source, 1 V unless drive() says otherwise).
class Nodal
{
public:
    explicit Nodal (const std::string& netlist)
    {
        std::istringstream lines (netlist);
        for (std::string line; std::getline (lines, line);)
        {
            std::istringstream words (line);
            Part p; std::string value;
            if (! (words >> p.kind)) continue;
            words >> p.n[0];
            if (p.kind == "F") { std::string e; words >> e; p.kind = "O"; p.n[1] = p.n[2] = e; }
            else if (p.kind == "O") words >> p.n[1] >> p.n[2];
            else if (p.kind == "G") { words >> p.n[1] >> p.n[2] >> p.n[3] >> value; p.value = number (value); }
            else if (p.kind != "V") { words >> p.n[1] >> value; p.value = number (value); }
            for (const auto& n : p.n) if (! n.empty() && n != "0" && ! index_.count (n)) { const int i = (int) index_.size(); index_[n] = i; }
            if (p.kind == "V") p.value = 1.0;
            parts_.push_back (p);
        }
    }
    Nodal& drive (const std::string& node, double volts) { for (auto& p : parts_) if (p.kind == "V" && p.n[0] == node) p.value = volts; return *this; }
    static double number (const std::string& s)
    {
        size_t used = 0; const double v = std::stod (s, &used);
        static const std::map<char, double> scale { { 'p', 1e-12 }, { 'n', 1e-9 }, { 'u', 1e-6 }, { 'k', 1e3 }, { 'M', 1e6 } };
        return used < s.size() ? v * scale.at (s[used]) : v;
    }
    Complex at (double hz, const std::string& node) const
    {
        int extra = 0; for (const auto& p : parts_) if (p.kind == "O" || p.kind == "V") ++extra;
        const int nodes = (int) index_.size(), size = nodes + extra;
        std::vector<std::vector<Complex>> a ((size_t) size, std::vector<Complex> ((size_t) size + 1));
        const auto id = [this] (const std::string& n) { return n == "0" ? -1 : index_.at (n); };
        const auto put = [&a] (int r, int c, Complex v) { if (r >= 0 && c >= 0) a[(size_t) r][(size_t) c] += v; };
        int row = nodes;
        for (const auto& p : parts_)
        {
            if (p.kind == "R" || p.kind == "C")
            {
                const Complex y = p.kind == "R" ? Complex (1.0 / p.value) : Complex (0.0, 2.0 * kPi * hz * p.value);
                const int i = id (p.n[0]), j = id (p.n[1]);
                put (i, i, y); put (j, j, y); put (i, j, -y); put (j, i, -y);
            }
            else if (p.kind == "G") for (int side : { 0, 1 }) { const int r = id (p.n[side]); const double g = side == 0 ? p.value : -p.value; put (r, id (p.n[2]), g); put (r, id (p.n[3]), -g); }
            else if (p.kind == "O") { put (row, id (p.n[0]), 1.0); put (row, id (p.n[1]), -1.0); put (id (p.n[2]), row, 1.0); ++row; }
            else { put (row, id (p.n[0]), 1.0); put (id (p.n[0]), row, 1.0); a[(size_t) row][(size_t) size] = p.value; ++row; }
        }
        for (int c = 0; c < size; ++c)
        {
            int best = c;
            for (int r = c + 1; r < size; ++r) if (std::abs (a[(size_t) r][(size_t) c]) > std::abs (a[(size_t) best][(size_t) c])) best = r;
            std::swap (a[(size_t) best], a[(size_t) c]);
            for (int r = c + 1; r < size; ++r)
            {
                const Complex f = a[(size_t) r][(size_t) c] / a[(size_t) c][(size_t) c];
                for (int q = c; q <= size; ++q) a[(size_t) r][(size_t) q] -= f * a[(size_t) c][(size_t) q];
            }
        }
        std::vector<Complex> x ((size_t) size);
        for (int r = size - 1; r >= 0; --r)
        {
            Complex s = a[(size_t) r][(size_t) size];
            for (int q = r + 1; q < size; ++q) s -= a[(size_t) r][(size_t) q] * x[(size_t) q];
            x[(size_t) r] = s / a[(size_t) r][(size_t) r];
        }
        return x[(size_t) id (node)];
    }
    double gain (double hz, const std::string& node) const { return db (std::abs (at (hz, node))); }

private:
    struct Part { std::string kind; std::string n[4]; double value = 0.0; };
    std::vector<Part> parts_;
    std::map<std::string, int> index_;
};

// --- signals ------------------------------------------------------------------------------
inline Signal sine (int n, double fs, double hz, double amp)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i) s[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * hz * i / fs));
    return s;
}
inline Signal noise (int n, double peak, uint32_t seed = 7)
{
    Signal s ((size_t) n);
    uint64_t x = seed * 0x9E3779B97F4A7C15ull + 1u;
    for (auto& v : s) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; v = (float) (peak * ((double) (x >> 11) / 4503599627370496.0 - 1.0)); }
    return s;
}
// Complex amplitude of one sine in a stretch, Hann window; sine() itself gives amp.
inline Complex tone (const Signal& s, int from, int n, double fs, double hz)
{
    Complex sum = 0.0; double weight = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n);
        sum += w * (double) s[(size_t) (from + i)] * std::polar (1.0, -2.0 * kPi * hz * (from + i) / fs);
        weight += w;
    }
    return sum * 2.0 / weight * Complex (0.0, 1.0);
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
    for (int i = from; i < (n < 0 ? (int) s.size() : from + n); ++i) p = std::max (p, (double) std::abs (s[(size_t) i]));
    return p;
}

struct Stereo { Signal l, r; };

// --- a block with its parameters by name ------------------------------------------------------
class Unit
{
public:
    explicit Unit (const std::string& name, double fs = 48000.0, int block = 64) : fs_ (fs), block_ (block)
    {
        mr::registerModulation (registry_);
        def_ = registry_.find ("modulation." + name);
        if (def_ == nullptr) { std::printf ("FAIL  no block modulation.%s\n", name.c_str()); std::exit (1); }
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
    Unit& settle() { fx_->reset(); position_ = 0; return *this; }
    Unit& tempo (double bpm, bool playing) { bpm_ = bpm; playing_ = playing; return *this; }
    mr::Effect& fx() { return *fx_; }
    const mr::EffectInfo& info() const { return def_->info; }
    double fs() const { return fs_; }
    Stereo run (Signal l, Signal r)
    {
        const int n = (int) l.size();
        for (int i = 0; i < n; i += block_)
        {
            mr::Block b;
            b.left = l.data() + i; b.right = r.data() + i; b.numSamples = std::min (block_, n - i);
            b.transport = { bpm_, position_ / fs_ * bpm_ / 60.0, playing_ };
            fx_->process (b);
            position_ += b.numSamples;
        }
        return { std::move (l), std::move (r) };
    }
    Stereo run (const Signal& both) { return run (both, both); }

private:
    double fs_; int block_;
    double bpm_ = 120.0, position_ = 0.0;
    bool playing_ = false;
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
};

// Gain and phase from the jack to the output for a small sine, at rest settings.
inline Complex response (Unit& u, double hz, double amp = 1.0e-3, double settle = 0.4, bool right = false)
{
    const int skip = (int) (settle * u.fs()), n = (int) (std::max (0.1, 8.0 / hz) * u.fs());
    u.settle();
    const Stereo out = u.run (sine (skip + n, u.fs(), hz, amp));
    return tone (right ? out.r : out.l, skip, n, u.fs(), hz) / amp;
}

// What the core's resampler alone does to a tone: a few samples of delay, which a
// circuit solved on paper does not have.
inline Complex resampled (double hz, std::initializer_list<int> factors, double fs = 48000.0)
{
    Signal s = sine ((int) (0.4 * fs), fs, hz, 1.0);
    for (int f : factors) { mr::dsp::Oversampler o; o.setFactor (f); for (float& v : s) v = (float) o.process (v, [] (double x) { return x; }); }
    return tone (s, (int) (0.1 * fs), (int) (0.3 * fs), fs, hz);
}

// --- things that move -----------------------------------------------------------------------------
// Demodulates a sine that went through a moving delay or gain: complex amplitude every
// `hop` samples, each over a whole number of its cycles.
struct Track { std::vector<Complex> v; double step = 0.0, first = 0.0; }; // seconds
inline Track follow (const Signal& s, double fs, double hz, int cycles, int hop, int from = 0)
{
    Track t;
    const int n = (int) std::lround (cycles * fs / hz);
    t.step = hop / fs; t.first = (from + 0.5 * n) / fs;
    for (int at = from; at + n <= (int) s.size(); at += hop) t.v.push_back (tone (s, at, n, fs, hz));
    return t;
}
// Delay in seconds along the track, unwrapped, given the phase the rest of the
// circuit adds at this frequency. Exact up to whole periods of the sine.
inline std::vector<double> delays (const Track& t, double hz, double circuitPhase, double about)
{
    std::vector<double> d;
    double last = about;
    for (const auto& v : t.v)
    {
        double x = -(std::arg (v) - circuitPhase) / (2.0 * kPi * hz);
        x += std::round ((last - x) * hz) / hz;
        d.push_back (last = x);
    }
    return d;
}
struct Swing { double low, high, mean, hz; };
// Extremes and frequency of a repeating curve, from the crossings of its middle.
inline Swing swing (const std::vector<double>& y, double step)
{
    Swing s { 1.0e30, -1.0e30, 0.0, 0.0 };
    for (double v : y) { s.low = std::min (s.low, v); s.high = std::max (s.high, v); s.mean += v / (double) y.size(); }
    const double middle = 0.5 * (s.low + s.high), gap = 0.1 * (s.high - s.low);
    std::vector<double> up; bool armed = false;
    for (size_t i = 1; i < y.size(); ++i)
    {
        if (y[i] < middle - gap) armed = true;
        if (armed && y[i - 1] < middle && y[i] >= middle) { up.push_back ((double) i - 1.0 + (middle - y[i - 1]) / (y[i] - y[i - 1])); armed = false; }
    }
    if (up.size() > 1) s.hz = (double) (up.size() - 1) / ((up.back() - up.front()) * step);
    return s;
}
} // namespace modulationtest
