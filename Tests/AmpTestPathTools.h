#pragma once
// Shared by the tests of the amplifiers without a netlist (Source/dsp/effects/amp/Path*):
// the shape of the expected numbers, one element or a whole path as an effect, sines
// through it, and the same path worked out on paper with complex numbers.
#include "../Source/dsp/core/CircuitEffect.h"
#include "../Source/dsp/effects/amp/Path.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

namespace pathtest
{
using namespace mr;
using namespace mr::amp::path;
using Complex = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

// As on an audio thread.
struct FlushDenormals
{
#if defined (_M_X64) || defined (__x86_64__)
    FlushDenormals() noexcept { _mm_setcsr (_mm_getcsr() | 0x8040u); }
#else
    FlushDenormals() noexcept {}
#endif
};

// --- expected numbers, see AmpTestPathData.h ---------------------------------------------
struct Set { int param = -1; float value = 0.0f; };          // in the units of the control
struct FilterPoint { const char* block; const char* element; Set set[3]; double hz[3], db[3]; };
// up, down: volts above and below rest; span: from one end to the other where only that is stated.
struct ClipPoint { const char* block; const char* element; Set with[2]; int param; double turn[2], gain[2]; double up, down, span, hz, at, harmonics, feedback, watts, load; };
struct GainPoint { const char* block; const char* element; int param; double turn[2], db[2]; double hz, corner; };
struct DynamicsPoint { const char* block; const char* element; int param; float value; int gate; double threshold, ratio, attack, release, most; };
struct TransformerPoint { const char* block; const char* element; double dbu, hz, low, high; };
struct PlatePoint { const char* block; const char* element; double up, down, bias, feedback, x[5], y[5]; }; // volts at the plate

// --- bookkeeping ----------------------------------------------------------------------------
inline int failed = 0, total = 0;
inline void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-74s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
inline void yes (const std::string& name, bool ok) { ++total; if (! ok) ++failed; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.c_str()); }
inline int finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }
inline double db (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-30); }

inline const PathData& find (const char* id)
{
    const PathTable t = pathTable();
    for (int i = 0; i < t.size; ++i) if (std::strcmp (t.blocks[i].id, id) == 0) return t.blocks[i];
    std::printf ("FAIL  no block %s\n", id); std::exit (1);
}

// --- a path to try --------------------------------------------------------------------------------
// One element of a block, with its side path when it has one, or all of them. Without trims:
// a volt inside is a volt outside.
struct Bench
{
    std::vector<Part> parts;
    PathData data;
    explicit Bench (const PathData& d, const char* element = nullptr) : data (d)
    {
        int first = 0, last = d.numParts - 1;
        if (element != nullptr)
        {
            first = d.numParts; last = -1;
            for (int i = 0; i < d.numParts; ++i) if (std::strcmp (d.parts[i].name, element) == 0) { first = std::min (first, i); last = i; }
            if (last < 0) { std::printf ("FAIL  %s has no %s\n", d.id, element); std::exit (1); }
        }
        const bool sides = d.parts[first].kind == Kind::split || element == nullptr;
        while (element != nullptr && sides && last + 1 < d.numParts && d.parts[last + 1].kind == Kind::pour) ++last;
        for (int i = first; i <= last; ++i) { parts.push_back (d.parts[i]); if (! sides) parts.back().lane = 0; }
        data.parts = parts.data(); data.numParts = (int) parts.size();
        data.trimDb = data.preampTrimDb = 0.0;
    }
    Bench (const Bench&) = delete;
    Bench& operator= (const Bench&) = delete;
};

class Rig
{
public:
    Rig (const PathData& data, double fs, std::vector<Set> set = {}) : fs_ (fs), fx_ (makePath (data))
    {
        fx_->prepare (fs, 512);
        for (const auto& s : set) if (s.param >= 0) fx_->setParameter (s.param, s.value);
        fx_->reset();
    }
    Effect& fx() { return *fx_; }
    double fs() const { return fs_; }
    // Volts in, volts out.
    std::vector<double> run (const std::vector<double>& x)
    {
        std::vector<float> l (x.size()), r;
        for (size_t i = 0; i < x.size(); ++i) l[i] = (float) (x[i] / kFullScaleVolts);
        r = l;
        for (size_t i = 0; i < l.size(); i += 512) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (512, l.size() - i); fx_->process (b); }
        std::vector<double> y (x.size());
        for (size_t i = 0; i < x.size(); ++i) y[i] = l[i] * kFullScaleVolts;
        return y;
    }
private:
    double fs_;
    std::unique_ptr<Effect> fx_;
};

inline std::vector<double> sine (double fs, double hz, double peak, double seconds)
{
    std::vector<double> x ((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = peak * std::sin (2.0 * kPi * hz * (double) i / fs);
    return x;
}
// Amplitude and phase of one frequency in the last `seconds`, through a raised cosine.
inline Complex tone (const std::vector<double>& y, double fs, double hz, double seconds)
{
    const size_t n = std::min (y.size(), (size_t) (fs * seconds)), from = y.size() - n;
    Complex sum = 0.0;
    for (size_t i = 0; i < n; ++i) sum += y[from + i] * (1.0 - std::cos (2.0 * kPi * (i + 0.5) / n)) * std::polar (1.0, -2.0 * kPi * hz * (double) (from + i) / fs);
    return sum * 2.0 / (double) n * Complex (0.0, 1.0);        // a sine of 1 gives 1
}
// Small-signal gain in dB at some frequencies, from the answer to a single small click.
inline std::vector<double> response (const PathData& data, double fs, const std::vector<Set>& set, const std::vector<double>& hz, double volts = 1.0e-4, double seconds = 0.6)
{
    Rig rig (data, fs, set);
    std::vector<double> x ((size_t) (fs * seconds), 0.0);
    x[0] = volts;
    const auto y = rig.run (x);
    std::vector<double> out;
    for (double f : hz)
    {
        Complex sum = 0.0;
        const Complex turn = std::polar (1.0, -2.0 * kPi * f / fs);
        Complex w = 1.0;
        for (double v : y) { sum += v * w; w *= turn; }
        out.push_back (db (std::abs (sum) / volts));
    }
    return out;
}

// --- the same path on paper ---------------------------------------------------------------------------
// Second-order sections, corners and networks as analogue ones. Written apart from the
// engine: nothing here is taken from it but the table.
class Paper
{
public:
    Paper (const PathData& d, const std::vector<Set>& set) : d_ (d)
    {
        for (int i = 0; i < d.numControls; ++i) value_.push_back (d.controls[i].def);
        for (const auto& s : set) if (s.param >= 0) value_[(size_t) s.param] = s.value;
    }
    double decibels (double hz) const
    {
        const Complex s (0.0, 2.0 * kPi * hz);
        Complex lane[4] { 1.0, 0.0, 0.0, 0.0 };
        for (int i = 0; i < d_.numParts; ++i)
        {
            const Part& p = d_.parts[i];
            Complex& x = lane[0];
            Complex& y = lane[p.lane];
            if (p.kind == Kind::keep) y = x;
            else if (p.kind == Kind::split)
            {
                const double a = p.hz.hi, b = p.v[0];
                const Complex in = x;
                if (b > 0.0) { y = in * low4 (s, a) * phase (s, b); lane[p.lane + 1] = in * high4 (s, a) * low4 (s, b); x = in * high4 (s, a) * high4 (s, b); }
                else { y = in * low4 (s, a); x = in * high4 (s, a); }
            }
            else if (p.kind == Kind::pour) { const double w = quantity (p.amount); x += w * y; y *= 1.0 - w; }
            else if (p.kind == Kind::blend) { const double w = quantity (p.amount); x = w * x + (1.0 - w) * y; }
            else if (p.kind == Kind::channels) { const int c = choice (p.amount.param); x = (c != 1 ? x : 0.0) + (c != 0 ? y : 0.0); }
            else if (p.only.param < 0 || ((p.only.mask >> choice (p.only.param)) & 1u) != 0) y *= element (p, s);
        }
        double level = d_.level >= 0 ? value_[(size_t) d_.level] : 0.0;
        bool powered = false;
        for (int i = 0; i < d_.numParts; ++i) powered = powered || d_.parts[i].kind == Kind::power;
        return db (std::abs (lane[0])) + level + (powered && d_.powerAmp >= 0 && value_[(size_t) d_.powerAmp] < 0.5f ? d_.preampTrimDb : d_.trimDb);
    }

private:
    static Complex low2 (Complex s, double hz, double q)  { const Complex w = s / (2.0 * kPi * hz); return 1.0 / (w * w + w / q + 1.0); }
    static Complex high2 (Complex s, double hz, double q) { const Complex w = s / (2.0 * kPi * hz); return w * w / (w * w + w / q + 1.0); }
    static Complex low1 (Complex s, double hz)            { return 1.0 / (1.0 + s / (2.0 * kPi * hz)); }
    static Complex high1 (Complex s, double hz)           { return 1.0 - low1 (s, hz); }
    static Complex low4 (Complex s, double hz)  { const Complex a = low2 (s, hz, std::sqrt (0.5)); return a * a; }
    static Complex high4 (Complex s, double hz) { const Complex a = high2 (s, hz, std::sqrt (0.5)); return a * a; }
    static Complex phase (Complex s, double hz) { return low4 (s, hz) + high4 (s, hz); }
    static double audio (double x, double middle) { return x < 0.5 ? 2.0 * middle * x : middle + 2.0 * (1.0 - middle) * (x - 0.5); }

    int choice (int param) const { return (int) std::lround (value_[(size_t) param]); }
    double place (int param) const { const Control& c = d_.controls[param]; return (value_[(size_t) param] - (double) c.min) / ((double) c.max - c.min); }
    double quantity (const Range& r) const
    {
        if (r.param < 0) return r.hi;
        const double x = place (r.param);
        switch (r.way)
        {
            case Way::straight: if (r.flat < 0.0) return r.lo + x * (r.hi - r.lo); return x < r.flat ? r.lo * (r.flat - x) / r.flat : r.hi * (x - r.flat) / (1.0 - r.flat);
            case Way::octaves:  return std::exp ((1.0 - x) * std::log (r.lo) + x * std::log (r.hi));
            case Way::audio10:  return db (pot (r, (std::pow (81.0, x) - 1.0) / 80.0));
            case Way::audio15:  return db (pot (r, audio (x, 0.15)));
            case Way::feedback: return db (1.0 + r.lo / (r.hi + 1.0e5 * audio (1.0 - x, 0.15)));     // reverse taper: the resistance that is left
            case Way::steps:    return r.step[choice (r.param)];
            case Way::fixed:    break;
        }
        return r.hi;
    }
    static double pot (const Range& r, double part) { const double a = r.lo <= -299.0 ? 0.0 : std::pow (10.0, r.lo / 20.0), b = std::pow (10.0, r.hi / 20.0); return a + part * (b - a); }

    Complex element (const Part& p, Complex s) const
    {
        const double f = quantity (p.hz), amount = quantity (p.amount), g = std::pow (10.0, amount / 20.0), a = std::pow (10.0, amount / 40.0), r = std::sqrt (a) / p.q;
        const Complex w = f > 0.0 ? s / (2.0 * kPi * f) : Complex (0.0);
        const Complex rest = high1 (s, 5.0);                    // the capacitor behind a lopsided stage
        switch (p.kind)
        {
            case Kind::gain:      if (p.v[0] != 0.0) return amount; return f > 0.0 ? 1.0 + (g - 1.0) / (1.0 + w) : Complex (g);
            case Kind::peak:      return (w * w + w * a / p.q + 1.0) / (w * w + w / (a * p.q) + 1.0);
            case Kind::lowShelf:  return amount == 0.0 ? Complex (1.0) : a * (w * w + r * w + a) / (a * w * w + r * w + 1.0);
            case Kind::highShelf: return amount == 0.0 ? Complex (1.0) : a * (a * w * w + r * w + 1.0) / (w * w + r * w + a);
            case Kind::lowpass:   return p.order == 1 ? low1 (s, f) : p.order == 2 ? low2 (s, f, std::sqrt (0.5)) : low2 (s, f, 0.5411961) * low2 (s, f, 1.3065630);
            case Kind::highpass:  return p.order == 1 ? high1 (s, f) : p.order == 2 ? high2 (s, f, std::sqrt (0.5)) : high2 (s, f, 0.5411961) * high2 (s, f, 1.3065630);
            case Kind::clip:      return g * (p.shape == Shape::bipolar || p.v[0] != p.v[1] ? rest : Complex (1.0));
            case Kind::triode:    return g * (p.v[7] > 0.0 ? Complex (1.0) : rest) * (p.v[5] > 0.0 ? high1 (s, 1.0 / (2.0 * kPi * p.v[5] * p.v[6])) : Complex (1.0));
            case Kind::jfet:
            {
                // Rest of a J201 with a source resistor: Vgs = -I R and I = Idss (1 - Vgs / Vp)^2, a quadratic equation.
                const double ohm = p.v[2], idss = p.v[4], vp = -p.v[5], q = idss * ohm / (vp * vp), b = 2.0 * q * vp + 1.0;
                const double v = (b - std::sqrt (b * b - 4.0 * q * q * vp * vp)) / (2.0 * q), gm = 2.0 * idss * (vp - v) / (vp * vp);
                const auto part = [&] (Complex x) { return (1.0 + x * ohm * p.v[3]) / (1.0 + x * ohm * p.v[3] + gm * ohm); };
                return g * rest * part (s) / std::abs (part (Complex (0.0, 2000.0 * kPi)));
            }
            case Kind::inverter:  return rest * p.v[3] / (1.0 + s * p.v[3] * p.v[4]) / (p.v[2] + 1.0 / (s * f));
            case Kind::transformer: return high1 (s, p.v[0]) * low1 (s, p.v[1]);
            case Kind::compressor: return 1.0;                  // tried at rest only
            case Kind::ladder:    return ladder (p, s);
            case Kind::power:     { const double step = p.v[4] / p.v[5]; return d_.powerAmp >= 0 && value_[(size_t) d_.powerAmp] < 0.5f ? 1.0 : g * (1.0 - step); }
            default: break;
        }
        return 1.0;
    }
    // Third-order function of the treble, bass and middle network in its usual closed form.
    Complex ladder (const Part& p, Complex s) const
    {
        const double R4 = p.v[0], C1 = p.v[1], C2 = p.v[2], C3 = p.v[3], R1 = p.v[4], R2 = p.v[5], R3 = p.v[6];
        const double t = place (p.knob[0]), l = place (p.knob[1]), m = place (p.knob[2]);
        const double b1 = t * C1 * R1 + m * C3 * R3 + l * (C1 * R2 + C2 * R2) + (C1 * R3 + C2 * R3);
        const double b2 = t * (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4) - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + m * (C1 * C3 * R1 * R3 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + l * (C1 * C2 * R1 * R2 + C1 * C2 * R2 * R4 + C1 * C3 * R2 * R4) + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3) + (C1 * C2 * R1 * R3 + C1 * C2 * R3 * R4 + C1 * C3 * R3 * R4);
        const double c = C1 * C2 * C3;
        const double b3 = l * m * c * (R1 * R2 * R3 + R2 * R3 * R4) - m * m * c * (R1 * R3 * R3 + R3 * R3 * R4) + m * c * (R1 * R3 * R3 + R3 * R3 * R4) + t * c * R1 * R3 * R4 - t * m * c * R1 * R3 * R4 + t * l * c * R1 * R2 * R4;
        const double a1 = (C1 * R1 + C1 * R3 + C2 * R3 + C2 * R4 + C3 * R4) + m * C3 * R3 + l * (C1 * R2 + C2 * R2);
        const double a2 = m * (C1 * C3 * R1 * R3 - C2 * C3 * R3 * R4 + C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3) + l * m * (C1 * C3 * R2 * R3 + C2 * C3 * R2 * R3) - m * m * (C1 * C3 * R3 * R3 + C2 * C3 * R3 * R3)
                        + l * (C1 * C2 * R2 * R4 + C1 * C2 * R1 * R2 + C1 * C3 * R2 * R4 + C2 * C3 * R2 * R4)
                        + (C1 * C2 * R1 * R4 + C1 * C3 * R1 * R4 + C1 * C2 * R3 * R4 + C1 * C2 * R1 * R3 + C1 * C3 * R3 * R4 + C2 * C3 * R3 * R4);
        const double a3 = l * m * c * (R1 * R2 * R3 + R2 * R3 * R4) - m * m * c * (R1 * R3 * R3 + R3 * R3 * R4) + m * c * (R3 * R3 * R4 + R1 * R3 * R3 - R1 * R3 * R4) + l * c * R1 * R2 * R4 + c * R1 * R3 * R4;
        return s * (b1 + s * (b2 + s * b3)) / (1.0 + s * (a1 + s * (a2 + s * a3)));
    }
    const PathData& d_;
    std::vector<float> value_;
};
inline std::vector<Set> list (const Set* s, size_t n) { return { s, s + n }; }
} // namespace pathtest
