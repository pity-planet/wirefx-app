// Wavetable instrument: an oscillator and a sub oscillator read single cycles out of a table of 64, and envelopes, the
// LFO, the key, the wheel and the finger move the place in the table. A 24 dB low-pass and an amplifier follow.
//
// The data have the form that is published for the original: 128 samples a cycle in 8 bits, of which half is stored and
// the other half is that one turned over; 60 waves of the table's own and then triangle, pulse, square and saw. All
// tables are computed below, none is taken from the original.
//
// Band limits: every wave is kept as a set of cycles with 256, 128, 64 ... 1 harmonics. The staircase of the 8 bit data
// is not smoothed away, its series is computed exactly, so its steps are heard and do not fold. The voices run at twice
// the host rate with the smallest set that reaches 24 kHz. Between the points of a cycle a cubic B-spline is drawn: it
// weakens harmonic h by sinc^4 (h / N), which the stored series makes up for, and leaves images of only (h / (N - h))^4.
#include "Instrument.h"
#include "../../blocks/FileSupport.h"
#include "../../blocks/WavFile.h"
#include "../../core/Dsp.h"

#include <complex>
#include <memory>
#include <new>

namespace mr::synth
{
void addWaveScan (mr::Registry&);

namespace
{
using dsp::kPi;

constexpr int kWaves = 64, kCycle = 128, kHalf = 64;          // of a table, of a cycle, stored
constexpr int kOwn = 60;                                      // waves that belong to the table; the last four are the same everywhere
constexpr int kHarmonics = 256, kLevels = 9;                  // of the richest set; sets with 256 down to 1
constexpr int kTick = 16;                                     // host samples between two looks at the controls
constexpr float kFull = 14000.0f;                             // 1.0 in the stored cycles: between its 128 samples a wave rises to 2 and more

// --- the tables, off the audio thread ------------------------------------------------------------------------------

using Cycle = std::array<double, kHalf>;                      // the stored half; the rest is minus this, backwards

struct Level { int bits = 0; std::vector<int16_t> data; };    // cycles of 2^bits samples, one before and two after each
struct Table
{
    int count = 0, first = 0;                                 // waves; the richest set there is
    std::array<Level, kLevels> level;
    const int16_t* wave (int l, int w) const noexcept { const auto& v = level[(size_t) l]; return v.data.data() + (size_t) w * ((size_t (1) << v.bits) + 3) + 1; }
};
using Series = std::array<std::complex<double>, kHarmonics + 1>;   // the cycle is the real part of the sum of c e^(j n phase)

class Transform                                               // sum over k of x[k] e^(+j 2 pi k i / n), n up to 2048
{
public:
    Transform() { for (size_t i = 0; i < turn_.size(); ++i) turn_[i] = std::polar (1.0, 2.0 * kPi * (double) i / 2048.0); }
    void run (std::vector<std::complex<double>>& x) const
    {
        const size_t n = x.size();
        for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (x[i], x[j]); }
        for (size_t len = 2; len <= n; len <<= 1)
            for (size_t i = 0; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto w = turn_[k * (2048 / len)], a = x[i + k], b = x[i + k + len / 2];
                    const std::complex<double> t (b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                    x[i + k] = a + t; x[i + k + len / 2] = a - t;
                }
    }
private:
    std::array<std::complex<double>, 1024> turn_;
};

Table store (const std::vector<Series>& waves, int harmonics, const Transform& transform)
{
    Table t; t.count = (int) waves.size();
    while ((kHarmonics >> t.first) > harmonics) ++t.first;
    for (int l = t.first; l < kLevels; ++l)
    {
        const int most = kHarmonics >> l; auto& v = t.level[(size_t) l];
        while ((1 << v.bits) < std::max (kCycle, 8 * most)) ++v.bits;
        const size_t n = size_t (1) << v.bits, stride = n + 3;
        v.data.assign (stride * waves.size(), 0);
        for (size_t w = 0; w < waves.size(); w += 2)          // two real cycles in one complex transform
        {
            std::vector<std::complex<double>> x (n);
            for (int side = 0; side < 2 && w + (size_t) side < waves.size(); ++side)
                for (int k = 1; k <= most; ++k)
                {
                    const double u = kPi * k / (double) n, rise = u / std::sin (u), up = 0.5 * rise * rise * rise * rise;
                    const std::complex<double> turn = side == 0 ? std::complex<double> (up, 0.0) : std::complex<double> (0.0, up), c = waves[w + (size_t) side][(size_t) k];
                    x[(size_t) k] += c * turn; x[n - (size_t) k] += std::conj (c) * turn;
                }
            transform.run (x);
            for (int side = 0; side < 2 && w + (size_t) side < waves.size(); ++side)
            {
                int16_t* out = v.data.data() + (w + (size_t) side) * stride + 1;
                for (size_t i = 0; i < n; ++i) out[i] = (int16_t) std::lround (std::clamp ((side == 0 ? x[i].real() : x[i].imag()) * kFull, -32767.0, 32767.0));
                out[-1] = out[n - 1]; out[n] = out[0]; out[n + 1] = out[1];
            }
        }
    }
    return t;
}

// The 128 samples of a cycle, read in the middle of their step, as smooth harmonics or as the 8 bit staircase.
Series seriesOf (const std::array<double, kCycle>& x, bool stairs)
{
    static const auto turn = [] { std::array<std::complex<double>, 256> t; for (size_t i = 0; i < t.size(); ++i) t[i] = std::polar (1.0, -2.0 * kPi * (double) i / 256.0); return t; }();
    std::array<double, kCycle> y = x;
    if (stairs) for (double& v : y) v = std::clamp (std::round (v * 127.0), -127.0, 127.0) / 127.0;
    Series s {};
    for (int n = 1; n <= (stairs ? kHarmonics : kHalf - 1); ++n)
    {
        std::complex<double> c {};
        for (int i = 0; i < kCycle; ++i) c += y[(size_t) i] * turn[(size_t) (n * (2 * i + 1)) & 255];
        const double a = kPi * n / kCycle;
        s[(size_t) n] = c * (2.0 / kCycle) * (stairs ? std::sin (a) / a : 1.0);      // a step is held for 1/128 of the cycle
    }
    return s;
}
std::array<double, kCycle> whole (const Cycle& h) { std::array<double, kCycle> x; for (int i = 0; i < kHalf; ++i) { x[(size_t) i] = h[(size_t) i]; x[(size_t) (kCycle - 1 - i)] = -h[(size_t) i]; } return x; }

// The same strength for every wave where its peaks allow it.
void even (Cycle& h) { double e = 0.0, p = 1.0e-9; for (const double v : h) { e += v * v; p = std::max (p, std::abs (v)); } const double g = std::min (1.0 / p, 0.42 / std::sqrt (e / kHalf + 1.0e-12)); for (double& v : h) v *= g; }

using Shares = std::array<double, kHalf>;                     // of harmonic 1 to 63
double sign (int n) { return ((n * (n - 1) / 2) & 1) ? -1.0 : 1.0; }     // keeps many harmonics from piling up in one peak
Cycle fromHarmonics (const Shares& a)
{
    Cycle h {}; for (int n = 1; n < kHalf; ++n) if (a[(size_t) n] != 0.0) for (int i = 0; i < kHalf; ++i) h[(size_t) i] += a[(size_t) n] * sign (n) * std::sin (2.0 * kPi * n * (i + 0.5) / kCycle);
    return h;
}
template <typename F> Cycle harmonics (F&& f) { Shares a {}; for (int n = 1; n < kHalf; ++n) a[(size_t) n] = f (n); return fromHarmonics (a); }
template <typename F> Cycle shape (F&& f)     { Cycle h; for (int i = 0; i < kHalf; ++i) h[(size_t) i] = f ((i + 0.5) / kCycle); return h; }   // phase 0 to 1/2
double bell (double x, double at, double width) { const double d = (x - at) / width; return std::exp (-0.5 * d * d); }
double chance (unsigned n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return (double) n / 4294967296.0; }
// Waves given at a few places, the ones between are mixed from their neighbours.
template <typename F> Cycle between (double p, int keys, F&& key)
{
    const double at = p / (kOwn - 1) * (keys - 1); const int i = std::min ((int) at, keys - 2); const double f = at - i;
    Cycle a = key (i), b = key (i + 1); even (a); even (b); for (int k = 0; k < kHalf; ++k) a[(size_t) k] += f * (b[(size_t) k] - a[(size_t) k]); return a;
}

struct Recipe { const char* name; Cycle (*make) (double place); };        // place 0 to 59
const Recipe kRecipes[] = {
    { "Sine to saw", [] (double p) { const double top = 1.0 + 62.0 * std::pow (p / 59.0, 1.6); return harmonics ([&] (int n) { return std::clamp (top - n + 1.0, 0.0, 1.0) / n; }); } },
    { "Moving resonance", [] (double p) { const double at = 1.4 * std::pow (34.0, p / 59.0); return harmonics ([&] (int n) { const double r = n / at; return 1.0 / (n * std::hypot (1.0 - r * r, r / 7.0)); }); } },
    { "Narrowing pulse", [] (double p) { const double d = 0.5 * std::pow (0.05, p / 59.0); return harmonics ([&] (int n) { return sign (n) * std::sin (kPi * n * d) / n; }); } },
    { "Vowels", [] (double p) {                               // average men, after Peterson and Barney 1952: oo, aw, ah, eh, ee
        constexpr double f[5][3] = { { 300, 870, 2240 }, { 570, 840, 2410 }, { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 } };
        const double at = p / 59.0 * 4.0; const int i = std::min ((int) at, 3); const double x = at - i;
        return harmonics ([&] (int n) { double a = 0.0; constexpr double loud[3] = { 1.0, 0.6, 0.3 }, wide[3] = { 70.0, 100.0, 150.0 }; for (int k = 0; k < 3; ++k) a += loud[k] * bell (110.0 * n, f[i][k] * std::pow (f[i + 1][k] / f[i][k], x), wide[k]); return a + 0.02 / n; }); } },
    { "Locked sweep", [] (double p) { const double r = std::pow (12.0, p / 59.0); return shape ([&] (double t) { return std::sin (2.0 * kPi * r * t); }); } },
    { "Struck glass", [] (double p) { return between (p, 7, [] (int k) { constexpr int set[7][4] = { { 1, 2, 5, 9 }, { 1, 4, 11, 14 }, { 2, 7, 13, 23 }, { 1, 9, 17, 31 }, { 3, 11, 26, 38 }, { 1, 13, 29, 47 }, { 2, 19, 37, 59 } }; Shares a {}; for (int i = 0; i < 4; ++i) a[(size_t) set[k][i]] = 1.0 / (1.0 + 0.6 * i); return fromHarmonics (a); }); } },
    { "Clang", [] (double p) { const double a = 4.0 * std::sin (kPi * std::min (p / 40.0, 1.0)), b = 3.2 * std::clamp ((p - 18.0) / 41.0, 0.0, 1.0); return shape ([&] (double t) { const double x = 2.0 * kPi * t; return std::sin (x + a * std::sin (2.0 * x) + b * std::sin (7.0 * x)); }); } },
    { "Drawbars", [] (double p) { return between (p, 8, [] (int k) {
        constexpr int bar[9] = { 1, 3, 2, 4, 6, 8, 10, 12, 16 };
        constexpr double pull[8][9] = { { 8, 0, 4, 0, 0, 0, 0, 0, 0 }, { 8, 0, 8, 0, 3, 0, 0, 0, 0 }, { 6, 8, 8, 4, 0, 0, 0, 0, 0 }, { 8, 4, 8, 6, 0, 5, 0, 0, 3 }, { 0, 0, 8, 0, 8, 0, 0, 6, 0 }, { 4, 0, 6, 8, 5, 8, 4, 0, 6 }, { 8, 8, 8, 8, 8, 8, 8, 8, 8 }, { 6, 0, 0, 0, 2, 4, 8, 8, 8 } };
        Shares a {}; for (int i = 0; i < 9; ++i) a[(size_t) bar[i]] = pull[k][i] / 8.0; return fromHarmonics (a); }); } },
    { "Choir floor", [] (double p) { return between (p, 7, [] (int k) { return harmonics ([&] (int n) { const double f = 90.0 * n; return (0.25 + chance ((unsigned) (n * 7 + k * 131))) * (bell (f, 480.0 + 40.0 * k, 190.0) + 0.5 * bell (f, 1000.0 + 210.0 * k, 260.0) + 0.22 * bell (f, 2700.0, 500.0)) + (n == 1 ? 0.3 : 0.0); }); }); } },
    { "Hollow pipe", [] (double p) { const double fall = 3.0 * std::pow (0.1, p / 59.0), dip = 3.0 + 26.0 * p / 59.0; return harmonics ([&] (int n) { return (n & 1) ? std::pow (n, -fall) * (1.0 - 0.85 * bell (n, dip, 3.0)) : 0.0; }); } },
    { "Folded sine", [] (double p) { const double g = 0.4 + 9.0 * p / 59.0; return shape ([&] (double t) { const double x = 2.0 * kPi * t; return std::sin (g * (0.85 * std::sin (x) + 0.3 * std::sin (2.0 * x))); }); } },
    { "Bit patterns", [] (double p) { const unsigned i = (unsigned) p, code = i ^ (i >> 1); return shape ([&] (double t) { unsigned v = (unsigned) (t * kCycle) & code; int ones = 0; for (; v; v >>= 1) ones += (int) (v & 1u); return (ones & 1) ? -1.0 : 1.0; }); } },
    { "Plucked wire", [] (double p) { const double e = 0.5 * std::pow (0.07, p / 59.0); return harmonics ([&] (int n) { return std::sin (kPi * n / 7.3) * std::sin (kPi * n * e) / std::pow (n, 0.9); }); } },
    { "Brass swell", [] (double p) { const double b = 0.55 * std::pow (32.0, p / 59.0); return harmonics ([&] (int n) { return std::exp (-(n - 1) / b) * (0.5 + bell (n, 6.0, 3.0)); }); } },
    { "Crossing peaks", [] (double p) { const double up = 1.0 + 4.6 * p / 59.0, down = 5.6 - 4.6 * p / 59.0; return harmonics ([&] (int n) { const double o = std::log2 ((double) n); return bell (o, up, 0.22) / std::sqrt ((double) n) * 2.0 + bell (o, down, 0.16) / std::sqrt ((double) n) * 2.0 + (n == 1 ? 0.45 : 0.02 / n); }); } },
    { "Octave ladder", [] (double p) { const double at = 5.0 * p / 59.0; Shares a {}; for (int k = 0; k < 6; ++k) { a[size_t (1) << k] += bell (k, at, 0.9); if ((3 << k) < kHalf) a[size_t (3) << k] += 0.4 * bell (k + 1.58, at, 0.8); } return fromHarmonics (a); } },
    { "Bent phase", [] (double p) { const double d = 0.5 * std::pow (0.05, std::min (p / 32.0, 1.0)), k = 1.0 + 7.0 * std::max (0.0, (p - 32.0) / 27.0); return shape ([&] (double t) { const double x = 2.0 * t, y = x < d ? 0.5 * x / d : 0.5 + 0.5 * (x - d) / (1.0 - d); return k <= 1.0 ? std::sin (kPi * y) : std::sin (kPi * k * y) * std::pow (1.0 - x, std::min (1.0, k - 1.0)); }); } },
    { "Hammer fade", [] (double p) { const double q = 0.06 * std::pow (60.0, p / 59.0); return harmonics ([&] (int n) { return std::pow (n, -0.5) * std::exp (-q * (n - 1) / 4.0) * (0.12 + std::abs (std::sin (kPi * n / 8.0))); }); } },
    { "Drawn by chance", [] (double p) { return between (p, 11, [] (int k) { return harmonics ([&] (int n) { return (2.0 * chance ((unsigned) (n * 31 + k * 977 + 5)) - 1.0) * std::pow (n, -0.65); }); }); } },
    { "Metal sheet", [] (double p) { constexpr int prime[] = { 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61 }; Shares a {}; a[1] = 0.55; a[2] = 0.2; for (int i = 0; i < 16; ++i) a[(size_t) prime[i]] = bell (i, 15.0 * p / 59.0, 2.4) * (0.4 + chance ((unsigned) i * 17u + 3u)); return fromHarmonics (a); } },
};
constexpr int kRecipeCount = (int) std::size (kRecipes);

Cycle basic (int which)                                       // triangle, pulse, square, saw: places 60 to 63
{
    return shape ([=] (double t) { switch (which) { case 0: return t < 0.25 ? 4.0 * t : 2.0 - 4.0 * t; case 1: return t < 0.0625 ? 1.0 : 0.0; case 2: return 1.0; default: return 1.0 - 2.0 * t; } });
}

struct Library
{
    std::array<Table, (size_t) kRecipeCount> smooth, stairs;
    Library()
    {
        const Transform transform;
        for (int t = 0; t < kRecipeCount; ++t)
        {
            std::vector<Series> a ((size_t) kWaves), b ((size_t) kWaves);
            for (int w = 0; w < kWaves; ++w) { Cycle h = w < kOwn ? kRecipes[t].make (w) : basic (w - kOwn); even (h); a[(size_t) w] = seriesOf (whole (h), false); b[(size_t) w] = seriesOf (whole (h), true); }
            smooth[(size_t) t] = store (a, kHalf, transform); stairs[(size_t) t] = store (b, kHarmonics, transform);
        }
    }
    static const Library& get() { static const Library all; return all; }   // reached from prepare() only; the same for every rate
};

// A file of the player's: cut into frames of all four lengths at once, so that the length can be tried while playing.
constexpr int kFrames[4] = { 256, 512, 1024, 2048 };
constexpr size_t kLongest = 256 * 2048;
struct OwnTables { std::array<Table, 4> smooth, stairs; };

Series frameSeries (const float* x, int n, const Transform& transform)
{
    Series s {};
    std::vector<std::complex<double>> y;
    if (const bool fits = n >= 64 && (n & (n - 1)) == 0; fits) { y.assign ((size_t) n, {}); for (int i = 0; i < n; ++i) y[(size_t) i] = x[i]; transform.run (y); for (int k = 1; k <= std::min (kHarmonics, n / 2 - 1); ++k) s[(size_t) k] = std::conj (y[(size_t) k]) * (2.0 / n); }
    else for (int k = 1; k <= std::min (kHarmonics, n / 2 - 1); ++k) { std::complex<double> c {}; for (int i = 0; i < n; ++i) c += (double) x[i] * std::polar (1.0, -2.0 * kPi * k * i / n); s[(size_t) k] = c * (2.0 / n); }
    return s;
}
std::unique_ptr<OwnTables> cut (const std::vector<float>& x)
{
    const Transform transform; auto own = std::make_unique<OwnTables>();
    for (size_t f = 0; f < 4; ++f)
    {
        const int size = std::min (kFrames[f], (int) x.size()), frames = (int) x.size() / size, waves = std::min (frames, kWaves);
        std::vector<Series> smooth, stairs; double loud = 0.0, peak = 0.0; std::vector<std::array<double, kCycle>> small;
        for (int w = 0; w < waves; ++w)
        {
            const int from = waves < 2 ? 0 : (int) std::lround ((double) w * (frames - 1) / (waves - 1));      // more than 64: evenly picked
            smooth.push_back (frameSeries (x.data() + (size_t) from * (size_t) size, size, transform));
            std::array<double, kCycle> y {}; double e = 0.0;
            for (int n = 1; n < kHalf; ++n) { const auto c = smooth.back()[(size_t) n]; if (std::norm (c) < 1.0e-14) continue; for (int i = 0; i < kCycle; ++i) y[(size_t) i] += (c * std::polar (1.0, 2.0 * kPi * n * (i + 0.5) / kCycle)).real(); }
            for (const auto& c : smooth.back()) e += 0.5 * std::norm (c);
            for (const double v : y) peak = std::max (peak, std::abs (v));
            for (int i = 0; i < size; ++i) peak = std::max (peak, 0.5 * std::abs ((double) x[(size_t) from * (size_t) size + (size_t) i]));
            loud = std::max (loud, std::sqrt (e)); small.push_back (y);
        }
        const double g = std::min (0.42 / std::max (loud, 1.0e-9), 1.0 / std::max (peak, 1.0e-9));              // one gain for the whole file
        for (int w = 0; w < waves; ++w) { for (auto& c : smooth[(size_t) w]) c *= g; for (double& v : small[(size_t) w]) v *= g; stairs.push_back (seriesOf (small[(size_t) w], true)); }
        own->smooth[f] = store (smooth, kHarmonics, transform); own->stairs[f] = store (stairs, kHarmonics, transform);
    }
    return own;
}

// --- parts of a voice -----------------------------------------------------------------------------------------------

struct Stages                                                 // attack in a straight line, then falling towards the level
{
    float value = 0.0f; int stage = 3;                        // 0 rising, 1 falling, 3 let go
    void start() noexcept { stage = 0; }
    void release() noexcept { stage = 3; }
    float next (float dt, float attack, float decay, float level, float letGo) noexcept
    {
        if (stage == 0) { value += dt / attack; if (value >= 1.0f) { value = 1.0f; stage = 1; } }
        else if (stage == 1) value += (level - value) * std::min (1.0f, 3.0f * dt / decay);      // within 5 % after the time on the knob
        else value -= value * std::min (1.0f, 4.6f * dt / letGo);                                // -40 dB after it
        return value;
    }
};

// Four poles in a row, without a delay in the loop. The part that comes back is bent by the resonance cell's tail
// current, which is what holds the filter when it sings: solved with two steps of Newton's method.
struct FourPoles
{
    float s[4] {}, last = 0.0f;
    void clear() noexcept { *this = {}; }
    float run (float x, float g, float k) noexcept            // g: share of each stage, k: loop gain, sings from 4 on
    {
        const float h = 1.0f - g, g2 = g * g, g4 = g2 * g2;
        const float open = g4 * x * (1.0f + 0.5f * k) + h * (g2 * g * s[0] + g2 * s[1] + g * s[2] + s[3]);
        float y = last;
        for (int i = 0; i < 2; ++i) { const float t = 1.0f / (1.0f + y * y), r = std::sqrt (t); y -= (y - open + g4 * k * y * r) / (1.0f + g4 * k * r * t); }
        float v = x * (1.0f + 0.5f * k) - k * y / std::sqrt (1.0f + y * y);
        for (float& state : s) { const float o = state + g * (v - state); state = 2.0f * o - state; v = o; }
        last = v; return v;
    }
};

enum P { sound, wavesOsc, env1Waves, scan, cutoff, emphasis, env1Vcf, wavesSub, subWaves, detune,
         a1, d1, s1, r1, a2, d2, s2, r2, a3, d3, env3, env3To,
         lfoRate, lfoShape, lfoDelay, lfoWaves, lfoPitch, lfoVcf, keyWaves, keyVcf, velWaves, velVcf, velLoud,
         wheel, touch, keyb, spread, width, data, frame, kParams };

constexpr int kVoices = 8, kSlots = 24;                       // the others only fade out what was cut off

class WaveScan final : public Instrument
{
public:
    explicit WaveScan (const EffectInfo& i) { for (size_t k = 0; k < (size_t) kParams; ++k) { want_[k] = i.params[k].def; least_[k] = i.params[k].min; most_[k] = i.params[k].max; } }
    ~WaveScan() override { swap_.clear(); }

    void prepare (double rate, int) override
    {
        library_ = &Library::get(); fs_ = rate; over_ = rate < 70000.0 ? 2 : 1; high_ = rate * over_;
        glide_ = 1.0f - (float) std::exp (-kTick / (0.006 * rate)); reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : voice_) v = {};
        for (auto& d : down_) d.reset();
        now_ = want_; pedal_ = false; bend_ = bendTo_ = mod_ = modTo_ = press_ = pressTo_ = breath_ = 0.0f; lfoAt_ = 0.0; lfo_ = 0.0f; tick_ = 0; serial_ = 0; idle_ = kIdle; turn_ = 0;
        keyPress_.fill (0.0f);
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < kParams && std::isfinite (v)) want_[(size_t) i] = std::clamp (v, least_[(size_t) i], most_[(size_t) i]); }
    double tailSeconds() const noexcept override { return 0.01 + 2.5 * want_[r2] / 1000.0; }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Wave" : i == 1 ? "Sub wave" : "Waves in table"; }
    float readout (int i) const noexcept override { return i == 0 ? shown_[0].load (std::memory_order_relaxed) : i == 1 ? shown_[1].load (std::memory_order_relaxed) : shown_[2].load (std::memory_order_relaxed); }

    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            if (path.empty()) { swap_.reclaim(); swap_.publish (std::make_unique<OwnTables>()); return true; }
            file::Recording r; std::string why; const auto name = file::fileName (path) + ": ";
            if (! file::readWav (file::toPath (path), 140.0, r, why)) { error = name + why; return false; }
            const auto& x = r.channels.front();
            if (x.size() < 256) { error = name + "a table needs at least one cycle of 256 samples, this file has " + std::to_string (x.size()) + "."; return false; }
            if (r.shortened || x.size() > kLongest) { error = name + "this is a recording, not a table. At most 256 cycles of 2048 samples can be read."; return false; }
            double mean = 0.0, e = 0.0; for (const float v : x) mean += v; mean /= (double) x.size(); for (const float v : x) e += (v - mean) * (v - mean);
            if (e / (double) x.size() < 1.0e-9) { error = name + "the file contains only silence."; return false; }
            auto own = cut (x); swap_.reclaim(); swap_.publish (std::move (own)); return true;
        }
        catch (const std::bad_alloc&)   { error = "There is not enough memory for this file."; }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    void collectGarbage() override { swap_.reclaim(); }

protected:
    void begin (const Block&) noexcept override
    {
        if (old_ != nullptr && swap_.canRetire())             // the one before stays until no voice reads it
        {
            bool used = false; for (const auto& v : voice_) used = used || (v.on && (in (old_.get(), v.table) || in (old_.get(), v.next)));
            if (! used) swap_.retire (old_.release());
        }
        if (old_ == nullptr && swap_.waiting()) { old_ = std::move (own_); own_.reset (swap_.take()); if (old_ != nullptr) for (auto& v : voice_) if (v.on) v.next = table(); }
    }

    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          press (e.note & 127, e.value); break;
            case K::off:         for (auto& v : voice_) if (v.on && v.held && v.note == (e.note & 127)) { v.held = false; if (! pedal_) v.release(); } break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : voice_) if (v.on && ! v.held) v.release(); break;
            case K::allOff:      pedal_ = false; for (auto& v : voice_) if (v.on) { v.held = false; v.release(); } break;
            case K::bend:        bendTo_ = std::clamp (e.value, -48.0f, 48.0f); break;
            case K::modulation:  modTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::pressure:    pressTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::breath:      breath_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::keyPressure: keyPress_[(size_t) (e.note & 127)] = std::clamp (e.value, 0.0f, 1.0f); break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        while (n > 0)
        {
            if (tick_ == 0) { control(); tick_ = kTick; }
            const int m = std::min (n, tick_); bool any = false;
            std::array<float, 2 * kTick> l {}, r {};
            for (auto& v : voice_) if (v.on) { any = true; run (v, l.data(), r.data(), m * over_); }
            if (any) idle_ = 0;
            if (idle_ < kIdle)
            {
                if (over_ == 2) for (int i = 0; i < m; ++i) { left[i] += (float) down_[0].down (l[(size_t) (2 * i)], l[(size_t) (2 * i + 1)]); right[i] += (float) down_[1].down (r[(size_t) (2 * i)], r[(size_t) (2 * i + 1)]); }
                else for (int i = 0; i < m; ++i) { left[i] += l[(size_t) i]; right[i] += r[(size_t) i]; }
                if (! any && (idle_ += m) >= kIdle) for (auto& d : down_) d.reset();
            }
            left += m; right += m; n -= m; tick_ -= m;
        }
    }

private:
    struct Voice
    {
        bool on = false, held = false, dying = false, fresh = false; int note = 60, tick = 0; unsigned serial = 0;
        float hard = 0.0f, cents = 0.0f, side = 0.0f, press = 0.0f, late = 0.0f, die = 1.0f, share = 1.0f;
        Stages one, two; float three = 0.0f, threeTime = 0.0f;
        const Table* table = nullptr; const Table* next = nullptr; float duck = 0.0f, duckStep = 0.0f; bool whole = true;
        struct Reader { uint32_t phase = 0, step = 0; const int16_t* data = nullptr; int bits = 7, a = 0, b = 0; float place = 0.0f, move = 0.0f, mix = 0.0f; } osc[2];
        FourPoles filter; float g = 0.1f, dg = 0.0f, k = 0.0f, dk = 0.0f, l = 0.0f, dl = 0.0f, r = 0.0f, dr = 0.0f, sub = 1.0f, dsub = 0.0f;
        void release() noexcept { one.release(); two.release(); }
    };

    int  pick (P p) const noexcept { return (int) (want_[p] + 0.5f); }
    const Table* table() const noexcept
    {
        const bool stairs = pick (data) == 0; const auto f = (size_t) std::clamp (pick (frame), 0, 3); int s = pick (sound);
        if (s >= kRecipeCount) { if (own_ != nullptr && own_->smooth[f].count > 0) return stairs ? &own_->stairs[f] : &own_->smooth[f]; s = 0; }
        return stairs ? &library_->stairs[(size_t) s] : &library_->smooth[(size_t) s];
    }
    static bool in (const OwnTables* o, const Table* t) noexcept { if (o != nullptr) for (size_t f = 0; f < 4; ++f) if (t == &o->smooth[f] || t == &o->stairs[f]) return true; return false; }

    void press (int note, float hard) noexcept
    {
        const int each = 1 << std::clamp (pick (keyb), 0, 3);
        for (;;)                                              // room for the new key: first what was let go and is quietest, then the oldest
        {
            int busy = 0; const Voice* victim = nullptr;
            for (const auto& v : voice_) if (v.on && ! v.dying)
            {
                ++busy; if (victim == nullptr) { victim = &v; continue; }
                const bool free = ! v.held, other = ! victim->held;
                if (free != other ? free : free ? v.two.value < victim->two.value : v.serial < victim->serial) victim = &v;
            }
            if (busy + each <= kVoices || victim == nullptr) break;
            const unsigned id = victim->serial; for (auto& v : voice_) if (v.on && v.serial == id) { v.dying = true; v.held = false; }
        }
        ++serial_;
        for (int i = 0; i < each; ++i)
        {
            Voice* v = nullptr; for (auto& s : voice_) if (! s.on) { v = &s; break; }
            if (v == nullptr) for (auto& s : voice_) if (s.dying && (v == nullptr || s.die < v->die)) v = &s;
            if (v == nullptr) return;
            *v = {}; v->on = v->held = v->fresh = true; v->note = note; v->hard = std::clamp (hard, 0.0f, 1.0f); v->serial = serial_;
            const float at = each > 1 ? 2.0f * i / (each - 1) - 1.0f : 0.0f;
            v->cents = at; v->side = each > 1 ? at : (turn_ & 1) ? 1.0f : -1.0f; v->share = 1.0f / std::sqrt ((float) each);
            if (each == 1 && ++turn_ >= kVoices) turn_ = 0;
            for (auto& o : v->osc) o.phase = (uint32_t) i * 0x5D3A9F17u;
            v->one.start(); v->two.start(); v->table = v->next = table(); v->whole = pick (scan) == 0;
        }
    }

    // Once every 16 samples, for all voices together.
    void control() noexcept
    {
        for (size_t k = 0; k < (size_t) kParams; ++k) now_[k] += glide_ * (want_[k] - now_[k]);
        bend_ += glide_ * (bendTo_ - bend_); mod_ += glide_ * (modTo_ - mod_); press_ += glide_ * (std::max (pressTo_, breath_) - press_);
        perKey_.glide (glide_);
        lfoAt_ += want_[lfoRate] * kTick / fs_; lfoAt_ -= std::floor (lfoAt_); const float p = (float) lfoAt_;
        switch (pick (lfoShape)) { case 0: lfo_ = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; break; case 1: lfo_ = 2.0f * p - 1.0f; break; case 2: lfo_ = 1.0f - 2.0f * p; break; default: lfo_ = p < 0.5f ? 1.0f : -1.0f; }
    }

    void look (Voice& v) noexcept
    {
        const float dt = (float) (kTick / fs_), inv = 1.0f / (float) (kTick * over_); const bool first = v.fresh; v.fresh = false;
        const float e1 = v.one.next (dt, now_[a1] * 0.001f, now_[d1] * 0.001f, now_[s1] * 0.01f, now_[r1] * 0.001f), e2 = v.two.next (dt, now_[a2] * 0.001f, now_[d2] * 0.001f, now_[s2] * 0.01f, now_[r2] * 0.001f);
        v.threeTime += dt; { const float a = now_[a3] * 0.001f; if (v.threeTime < a) v.three = v.threeTime / a; else { if (v.threeTime - dt < a) v.three = 1.0f; v.three -= v.three * std::min (1.0f, 3.0f * dt / (now_[d3] * 0.001f)); } }
        v.late = std::min (1.0f, v.late + dt / std::max (0.001f, now_[lfoDelay] * 0.001f));
        const float key = std::max (press_, keyPress_[(size_t) v.note]); v.press = first ? key : v.press + glide_ * (key - v.press);

        const int w = pick (wheel), t = pick (touch), to3 = pick (env3To);
        const float deep = std::min (1.0f, mod_ + (t == 4 ? v.press : 0.0f)), lfo = lfo_ * v.late;
        const float byPitch = w == 0 || w == 3 ? deep : 0.0f, byWaves = w == 1 || w == 3 ? deep : 0.0f, byVcf = w == 2 || w == 3 ? deep : 0.0f;
        const float amount3 = now_[env3] / 63.0f * v.three;

        // Place in the table: 0 to 63, whatever moves it.
        const float moved = now_[env1Waves] * e1 + lfo * (now_[lfoWaves] + 24.0f * byWaves) + now_[velWaves] * v.hard + now_[keyWaves] * 0.01f * (float) (v.note - 36) * 63.0f / 60.0f
                          + (w == 4 ? 63.0f * mod_ : 0.0f) + (t == 1 ? 63.0f * v.press : 0.0f);
        const float osc = std::clamp (now_[wavesOsc] + moved, 0.0f, 63.0f), own = now_[wavesSub] + (to3 == 2 ? 63.0f * amount3 : 0.0f), sub = std::clamp (pick (subWaves) == 0 ? osc + own : own, 0.0f, 63.0f);
        if (v.serial == serial_) { shown_[0].store (osc, std::memory_order_relaxed); shown_[1].store (sub, std::memory_order_relaxed); shown_[2].store ((float) v.table->count, std::memory_order_relaxed); }

        // Another table, another length of frame, other data: down in 3 ms, change, up again.
        v.next = table(); const bool steps = pick (scan) == 0, change = v.next != v.table || steps != v.whole;
        if (change && v.duck <= 0.001f) { v.table = v.next; v.whole = steps; for (auto& o : v.osc) o.data = nullptr; }
        const float duck = first ? 1.0f : change && v.duck > 0.001f ? std::max (0.0f, v.duck - 0.12f) : std::min (1.0f, v.duck + 0.12f);
        if (first) v.duck = duck;
        v.duckStep = (duck - v.duck) * inv;

        constexpr float cents[8] = { 0.0f, 2.5f, 5.0f, 9.0f, 15.0f, 700.0f, 1200.0f, 2400.0f };
        const float pitch = (float) v.note + bend_ + (float) perKey_.bend (v.note) + v.cents * now_[spread] * 0.005f + lfo * (now_[lfoPitch] * 0.01f + byPitch);
        const float pitches[2] = { pitch + (to3 == 0 ? 24.0f * amount3 : 0.0f), pitch + (to3 != 2 ? 24.0f * amount3 : 0.0f) + 0.01f * cents[std::clamp (pick (detune), 0, 7)] };
        const float places[2] = { osc, sub };
        for (int i = 0; i < 2; ++i)
        {
            auto& o = v.osc[i]; const double hz = std::min (hertz (pitches[i]), 0.45 * fs_);
            o.step = (uint32_t) (hz / high_ * 4294967296.0);
            int l = v.table->first; while (l < kLevels - 1 && (kHarmonics >> (l + 1)) * hz >= 24000.0) ++l;
            const float place = places[i] * (float) (v.table->count - 1) / 63.0f;
            if (o.data == nullptr) { o.place = place; o.a = o.b = (int) std::lround (place); o.mix = 1.0f; }
            o.data = v.table->wave (l, 0); o.bits = v.table->level[(size_t) l].bits; o.move = (place - o.place) * inv;
        }
        const float sub1 = pick (subWaves) == 2 ? 0.0f : 1.0f; if (first) v.sub = sub1;
        v.dsub = (sub1 - v.sub) * std::min (inv, 0.02f);

        const double octaves = 3.0f * perKey_.bright (v.note) + now_[env1Vcf] * e1 + now_[velVcf] * (v.hard - 1.0f) + now_[keyVcf] * 0.01f * (float) (v.note - 60) / 12.0f + lfo * (now_[lfoVcf] + 2.0f * byVcf) + (w == 5 ? 4.0f * mod_ : 0.0f) + (t == 2 ? 4.0f * v.press : 0.0f);
        const double tangent = std::tan (kPi * std::clamp (now_[cutoff] * std::exp2 (octaves), 16.0, std::min (22000.0, 0.45 * high_)) / high_); const float g = (float) (tangent / (1.0 + tangent)), k = 0.42f * now_[emphasis];
        if (first) { v.g = g; v.k = k; }
        v.dg = (g - v.g) * inv; v.dk = (k - v.k) * inv;

        if (v.dying) v.die = std::max (0.0f, v.die - (float) (kTick / (0.004 * fs_)));
        const float loud = kOut * e2 * v.die * v.share * (1.0f - now_[velLoud] * 0.01f * (1.0f - v.hard * v.hard)) * (t == 3 ? 0.3f + 0.7f * v.press : 1.0f);
        const float pan = v.side * now_[width] * 0.01f * 0.7f, l = loud * (1.0f - pan), r = loud * (1.0f + pan);
        v.dl = (l - v.l) * inv; v.dr = (r - v.r) * inv;
        if ((v.dying && v.die <= 0.0f && v.l < 1.0e-6f && v.r < 1.0e-6f) || (v.two.stage == 3 && ! first && e2 < 3.0e-5f)) v.on = false;
    }

    // One reading: four points of the cycle, at two places of the table, mixed.
    static float read (Voice::Reader& o, bool whole, int top, float soft) noexcept
    {
        const uint32_t before = o.phase; o.phase += o.step; o.place += o.move;
        if (whole)                                            // the original changes the wave where a cycle begins
        {
            if (o.mix < 1.0f) o.mix = std::min (1.0f, o.mix + soft);
            if (o.phase < before) { const int w = std::clamp ((int) (o.place + 0.5f), 0, top); if (w != o.b && o.mix >= 1.0f) { o.a = o.b; o.b = w; o.mix = soft; } }
        }
        else { const float p = std::clamp (o.place, 0.0f, (float) top); o.a = std::min ((int) p, std::max (0, top - 1)); o.b = std::min (o.a + 1, top); o.mix = p - (float) o.a; }
        const uint32_t i = o.phase >> (32 - o.bits); const float f = (float) (o.phase << o.bits) * (1.0f / 4294967296.0f);
        const size_t stride = (size_t (1) << o.bits) + 3; const int16_t* a = o.data + (size_t) o.a * stride + i; const int16_t* b = o.data + (size_t) o.b * stride + i;
        const float f2 = f * f, f3 = f2 * f, w3 = f3 * (1.0f / 6.0f), w0 = 1.0f / 6.0f - 0.5f * (f - f2) - w3, w1 = 2.0f / 3.0f - f2 + 0.5f * f3, w2 = 1.0f - w0 - w1 - w3;
        const float x = w0 * a[-1] + w1 * a[0] + w2 * a[1] + w3 * a[2], y = w0 * b[-1] + w1 * b[0] + w2 * b[1] + w3 * b[2];
        return x + o.mix * (y - x);
    }

    void run (Voice& v, float* left, float* right, int n) noexcept
    {
        while (n > 0 && v.on)
        {
            if (v.tick == 0) { look (v); v.tick = kTick * over_; if (! v.on) return; }
            const int m = std::min (n, v.tick), top = v.table->count - 1; const float soft = in (own_.get(), v.table) || in (old_.get(), v.table) ? 1.0f / 24.0f : 0.25f; const bool whole = v.whole;    // frames of a file need not begin at zero
            for (int i = 0; i < m; ++i)
            {
                v.g += v.dg; v.k += v.dk; v.l += v.dl; v.r += v.dr; v.duck += v.duckStep; v.sub += v.dsub;
                const float x = (read (v.osc[0], whole, top, soft) + v.sub * read (v.osc[1], whole, top, soft)) * v.duck * (0.8f / kFull);
                const float y = v.filter.run (x + 1.0e-12f, v.g, v.k);
                left[i] += v.l * y; right[i] += v.r * y;
            }
            left += m; right += m; n -= m; v.tick -= m;
        }
    }

    static constexpr float kOut = 0.2f; static constexpr int kIdle = 96;
    const Library* library_ = nullptr;
    std::array<float, (size_t) kParams> want_ {}, now_ {}, least_ {}, most_ {};
    std::array<Voice, (size_t) kSlots> voice_; std::array<float, 128> keyPress_ {};
    std::array<dsp::HalfBand<12>, 2> down_ { dsp::HalfBand<12> (0.02), dsp::HalfBand<12> (0.02) };
    double fs_ = 48000.0, high_ = 96000.0, lfoAt_ = 0.0; int over_ = 2, tick_ = 0, idle_ = kIdle, turn_ = 0; unsigned serial_ = 0;
    float glide_ = 0.05f, bend_ = 0.0f, bendTo_ = 0.0f, mod_ = 0.0f, modTo_ = 0.0f, press_ = 0.0f, pressTo_ = 0.0f, breath_ = 0.0f, lfo_ = 0.0f; bool pedal_ = false;
    std::array<std::atomic<float>, 3> shown_ {};
    file::Swap<OwnTables> swap_; std::unique_ptr<OwnTables> own_, old_;
};

ParamSpec choice (const char* id, const char* name, std::vector<std::string> names, int def) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.min = 0.0f; p.max = (float) names.size() - 1.0f; p.def = (float) def; p.choices = std::move (names); return p; }
ParamSpec dial (const char* id, const char* name, Unit unit, float min, float max, float def, float skew = 1.0f, bool sync = false) { ParamSpec p; p.id = id; p.name = name; p.unit = unit; p.min = min; p.max = max; p.def = def; p.skew = skew; p.tempoSync = sync; return p; }
} // namespace

void addWaveScan (mr::Registry& registry)
{
    EffectInfo i; i.id = "synth.wave-scan"; i.name = "Wave Scan"; i.category = "Instrument"; i.reference = "PPG Wave 2"; i.instrument = true; i.method = Method::behavioural;
    i.note = "After the published form of its data: 64 single cycles of 128 samples in 8 bits, stepped through where a cycle begins, a sub oscillator from the same table and a 24 dB low-pass behind them. "
             "All tables are our own; the steps of the data are kept but do not fold as the original's do, the filter follows the usual four poles and not the chip's circuit, and the sequencer and the second layer are left out.";
    std::vector<std::string> names; for (const auto& r : kRecipes) names.push_back (r.name); names.push_back ("Your own file");
    using U = Unit;
    i.params = {
        choice ("sound", "Sound", names, 1), dial ("waves-osc", "Waves Osc", U::none, 0, 63, 4), dial ("env1-waves", "Env 1 Waves", U::none, -63, 63, 40), choice ("scan", "Scan", { "Stepped", "Interpolated" }, 0),
        dial ("cutoff", "VCF Cutoff", U::hertz, 30, 20000, 2200, 0.25f), dial ("emphasis", "VCF Emphasis", U::none, 0, 10, 2.5f), dial ("env1-vcf", "Env 1 VCF, octaves", U::none, -6, 8, 2),
        dial ("waves-sub", "Waves Sub", U::none, 0, 63, 0), choice ("sub-waves", "Sub waves", { "Beside the osc", "On their own", "Sub off" }, 0),
        choice ("detune", "Detune", { "None", "Weak", "Small beat", "Medium beat", "Strong beat", "Fifth up", "Octave up", "Two octaves up" }, 2),
        dial ("attack1", "Attack 1", U::milliseconds, 1, 20000, 2, 0.25f), dial ("decay1", "Decay 1", U::milliseconds, 5, 20000, 1800, 0.25f), dial ("sustain1", "Sustain 1", U::percent, 0, 100, 25), dial ("release1", "Release 1", U::milliseconds, 5, 8000, 500, 0.3f),
        dial ("attack2", "Attack 2", U::milliseconds, 1, 20000, 3, 0.25f), dial ("decay2", "Decay 2", U::milliseconds, 5, 20000, 1500, 0.25f), dial ("sustain2", "Sustain 2", U::percent, 0, 100, 75), dial ("release2", "Release 2", U::milliseconds, 5, 8000, 350, 0.3f),
        dial ("attack3", "Attack 3", U::milliseconds, 1, 5000, 1, 0.25f), dial ("decay3", "Decay 3", U::milliseconds, 5, 10000, 120, 0.25f), dial ("env3", "Env 3 Att", U::none, -63, 63, 0), choice ("env3-to", "Env 3 to", { "Pitch of both", "Pitch of the sub", "Waves of the sub" }, 0),
        dial ("lfo-rate", "LFO Rate", U::hertz, 0.03f, 20, 4.8f, 0.4f, true), choice ("lfo-shape", "LFO Waveshape", { "Triangle", "Saw up", "Saw down", "Square" }, 0), dial ("lfo-delay", "LFO Delay", U::milliseconds, 0, 5000, 250, 0.4f),
        dial ("lfo-waves", "LFO Waves", U::none, 0, 63, 0), dial ("lfo-pitch", "LFO Pitch", U::cents, 0, 200, 0, 0.5f), dial ("lfo-vcf", "LFO VCF, octaves", U::none, 0, 4, 0),
        dial ("key-waves", "Key to Waves", U::percent, -100, 200, 0), dial ("key-vcf", "Key to VCF", U::percent, 0, 200, 50), dial ("vel-waves", "Velocity Waves", U::none, 0, 63, 0), dial ("vel-vcf", "Velocity VCF, octaves", U::none, 0, 4, 1), dial ("vel-loud", "Velocity Loudness", U::percent, 0, 100, 60),
        choice ("wheel", "Wheel", { "Vibrato", "LFO on waves", "LFO on filter", "LFO on all three", "Waves", "Cutoff" }, 1), choice ("touch", "Touch", { "Nothing", "Waves", "Cutoff", "Loudness", "Same as wheel" }, 2),
        choice ("keyboard", "Keyboard", { "8 keys, 1 voice each", "4 keys, 2 voices each", "2 keys, 4 voices each", "1 key, all 8 voices" }, 0), dial ("spread", "Spread of the voices", U::cents, 0, 60, 14), dial ("width", "Width", U::percent, 0, 100, 40),
        choice ("data", "Wave data", { "8 bit, 128 steps", "Smooth" }, 0), choice ("frame", "Frame of your file", { "256 samples", "512 samples", "1024 samples", "2048 samples" }, 3) };
    registry.add ({ i, [i] { return std::make_unique<WaveScan> (i); } });
}
} // namespace mr::synth
