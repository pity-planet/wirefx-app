// Four sources at the corners of a square, a point that wanders between them, and sources that are lists of waves
// handing over to each other. The point and the lists have clocks of their own: either can stand still while the
// other goes on.
//
// The corners as described for the original: A and C at the ends of the horizontal axis, B and D of the vertical one.
// Turned by 45 degrees that is a square, and the shares are the four products of a bilinear mix; they add up to 100 %.
// All waves are computed below, from formulas. Those with formants are computed for every half octave of the keyboard,
// so the formants stay where they are while the note moves.
//
// The player's own: up to eight recordings as waves (OwnWaves.h) and four lists (WaveLists.h).
#include "Instrument.h"
#include "OwnWaves.h"
#include "WaveLists.h"

#include <complex>
#include <cstdint>
#include <memory>
#include <string>

namespace mr::synth
{
namespace
{
constexpr double kTau = 6.283185307179586;
constexpr int kTick = 16;                              // samples between two looks at the envelopes
constexpr int kVoices = 8, kBodies = 14;               // the rest fade out what was stolen
constexpr double kLowest = 27.5, kShotRate = 48000.0, kShotRoot = 261.6255653;

// --- Waves -------------------------------------------------------------------------------------------------------
enum W { wSine, wTriangle, wSaw, wSquare, wPulse, wThin, wSoftOrgan, wFullOrgan, wReed, wHollow, wNasal, wBuzz, wOctaves, wFifths, wBellCycle, wPrimes, wAh, wEh, wEe, wOh, wOo, wFolded, wComb, wStairs,
         wStrings, wChoir, wBreath, wAir, wBells, wGlass, wGongs, wWires, wNight,
         wWoodTick, wMetalTick, wShaker, wThump, wGlassHit, wPick, wBellHit, wVoxBlip, wZap, wPuff, numWaves };
const char* const kWaveNames[] = { "Sine", "Triangle", "Saw", "Square", "Pulse", "Thin pulse", "Soft organ", "Full organ", "Reed", "Hollow reed", "Nasal", "Buzz", "Octaves", "Fifths", "Bell cycle", "Primes", "Ah", "Eh", "Ee", "Oh", "Oo", "Folded", "Comb", "Stairs",
    "Strings loop", "Choir loop", "Breath loop", "Air loop", "Bells loop", "Glass loop", "Gongs loop", "Wires loop", "Night loop",
    "Wood tick", "Metal tick", "Shaker", "Thump", "Glass hit", "String pick", "Bell hit", "Vox blip", "Zap", "Puff" };
static_assert (std::size (kWaveNames) == numWaves);

struct Level { std::vector<float> d; int size = 0; };  // d[0] is the last sample again, two more at the end
struct Wave { bool shot = false; int cycles = 1, perOctave = 2; std::vector<Level> levels; double root = kShotRoot, from = -1.0, to = 0.0; };      // from: a recording that loops, below 0: none

class Dice { public: explicit Dice (uint32_t s) noexcept : s_ (s) {} double next() noexcept { s_ = s_ * 1664525u + 1013904223u; return (double) (s_ >> 8) / 16777216.0; } double both() noexcept { return 2.0 * next() - 1.0; } private: uint32_t s_; };

void transform (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<double>> turn (len / 2); for (size_t k = 0; k < len / 2; ++k) turn[k] = std::polar (1.0, kTau * (double) k / (double) len);
        for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * turn[k]; a[i + k] = u + v; a[i + k + len / 2] = u - v; }
    }
}

// What one wave is made of, in the zone around the note of `f` hertz.
struct Spectrum
{
    double f; int harmonics, cycles; std::vector<std::complex<double>> bin; Dice dice { 7u };
    Spectrum (double f_, int h, int c) : f (f_), harmonics (h), cycles (c), bin ((size_t) (h * c + 1)) {}
    void add (double ratio, double amp, double phase) { const int b = (int) std::lround (ratio * cycles); if (b > 0 && b < (int) bin.size()) bin[(size_t) b] += std::polar (amp, phase - 0.25 * kTau); }
    template <class A> void each (A&& amp) { for (int k = 1; k <= harmonics; ++k) add (k, amp (k), 0.0); }
    // A harmonic as many players make it: a little heap of lines instead of one.
    void crowd (int k, double amp, double wide) { double sum = 0.0; double w[9]; for (int j = -4; j <= 4; ++j) { w[j + 4] = std::exp (-(j * j) / (2.0 * wide * wide)); sum += w[j + 4] * w[j + 4]; } for (int j = -4; j <= 4; ++j) add (k + (double) j / cycles, amp * w[j + 4] / std::sqrt (sum), kTau * dice.next()); }
    // Noise between two frequencies in hertz, `amp` being its rms.
    void noise (double from, double to, double amp, double slope = 0.0) { const int a = std::max (1, (int) (from / f * cycles)), b = std::min ((int) bin.size() - 1, (int) (to / f * cycles)); if (b <= a) return; double p = 0.0; for (int i = a; i <= b; ++i) p += std::pow ((double) i / a, 2.0 * slope); for (int i = a; i <= b; ++i) bin[(size_t) i] += std::polar (amp / std::sqrt (p) * 1.414 * std::pow ((double) i / a, slope), kTau * dice.next()); }
};

struct Mouth { double f1, f2, f3, a2, a3; };
constexpr Mouth kAh { 730, 1090, 2440, 0.6, 0.12 }, kEh { 530, 1840, 2480, 0.3, 0.16 }, kEe { 280, 2290, 3010, 0.25, 0.2 }, kOh { 570, 840, 2410, 0.55, 0.05 }, kOo { 300, 870, 2240, 0.25, 0.03 };
double spoken (const Mouth& m, double hz) { const auto one = [&] (double f, double b) { const double d = (hz - f) / b; return 1.0 / (1.0 + d * d); }; return one (m.f1, 70.0 + 0.06 * m.f1) + m.a2 * one (m.f2, 110.0) + m.a3 * one (m.f3, 170.0) + 0.012; }

void compose (int w, Spectrum& s)
{
    const auto odd = [] (int k) { return k % 2 == 1; };
    switch (w)
    {
        case wSine:      s.add (1, 1, 0); break;
        case wTriangle:  s.each ([&] (int k) { return odd (k) ? (k % 4 == 1 ? 1.0 : -1.0) / (k * k) : 0.0; }); break;
        case wSaw:       s.each ([] (int k) { return 1.0 / k; }); break;
        case wSquare:    s.each ([&] (int k) { return odd (k) ? 1.0 / k : 0.0; }); break;
        case wPulse:     s.each ([] (int k) { return std::sin (kTau * 0.5 * k * 0.22) / k; }); break;
        case wThin:      s.each ([] (int k) { return std::sin (kTau * 0.5 * k * 0.07) / k; }); break;
        case wSoftOrgan: for (const auto& [k, a] : { std::pair { 1, 1.0 }, { 2, 0.55 }, { 3, 0.3 }, { 4, 0.18 }, { 8, 0.05 } }) s.add (k, a, 0); break;
        case wFullOrgan: for (const auto& [k, a] : { std::pair { 1, 0.8 }, { 2, 0.9 }, { 3, 0.6 }, { 4, 0.6 }, { 6, 0.45 }, { 8, 0.5 }, { 10, 0.25 }, { 12, 0.25 }, { 16, 0.3 } }) if (k <= s.harmonics) s.add (k, a, 0); break;
        case wReed:      s.each ([&] (int k) { const double d = (k * s.f - 1150.0) / 520.0; return (odd (k) ? 1.0 : 0.45) / k * (0.4 + 2.4 / (1.0 + d * d)); }); break;
        case wHollow:    s.each ([&] (int k) { return odd (k) ? 1.0 / std::pow (k, 1.25) : 0.12 / k; }); break;
        case wNasal:     s.each ([&] (int k) { const double d = (k * s.f - 1450.0) / 300.0, e = (k * s.f - 2900.0) / 500.0; return (0.25 + 3.0 / (1.0 + d * d) + 1.6 / (1.0 + e * e)) / k; }); break;
        case wBuzz:      s.each ([] (int k) { return 1.0 / std::sqrt (1.0 + k * 0.5); }); break;
        case wOctaves:   for (int k = 1, i = 0; k <= s.harmonics && i < 7; k *= 2, ++i) s.add (k, 1.0 / (1.0 + 0.9 * i), 0); break;
        case wFifths:    s.each ([] (int k) { return k % 2 == 0 || k % 3 == 0 || k == 1 ? (k == 1 ? 0.5 : 1.0 / k) : 0.0; }); break;
        case wBellCycle: for (const auto& [k, a] : { std::pair { 1, 1.0 }, { 4, 0.6 }, { 7, 0.42 }, { 11, 0.33 }, { 14, 0.2 }, { 19, 0.16 }, { 25, 0.1 } }) if (k <= s.harmonics) s.add (k, a, 0); break;
        case wPrimes:    for (const int k : { 1, 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47 }) if (k <= s.harmonics) s.add (k, 1.0 / std::pow (k, 0.6), 0); break;
        case wAh: case wEh: case wEe: case wOh: case wOo: { const Mouth& m = w == wAh ? kAh : w == wEh ? kEh : w == wEe ? kEe : w == wOh ? kOh : kOo; s.each ([&] (int k) { return spoken (m, k * s.f) / std::pow (k, 0.7); }); } break;
        case wFolded:    s.each ([] (int k) { return std::sin (0.9 * k + 0.4) / std::pow (k, 0.75) * std::exp (-k / 26.0); }); break;
        case wComb:      s.each ([] (int k) { return k % 4 == 1 ? 1.0 / std::sqrt (k) : 0.0; }); break;
        case wStairs:    s.each ([] (int k) { return k % 8 == 1 || k % 8 == 7 ? 1.0 / k : 0.0; }); break;
        case wStrings:   for (int k = 1; k <= s.harmonics; ++k) { const double hz = k * s.f, b = 1.0 + 0.9 * std::exp (-std::pow ((hz - 480.0) / 220.0, 2)) + 0.8 * std::exp (-std::pow ((hz - 2600.0) / 900.0, 2)); s.crowd (k, b / k / (1.0 + std::pow (hz / 6500.0, 2)), 0.55 + 0.05 * k); } break;
        case wChoir:     for (int k = 1; k <= s.harmonics; ++k) s.crowd (k, (0.6 * spoken (kAh, k * s.f) + 0.7 * spoken (kOo, k * s.f)) / std::pow (k, 0.6), 0.7 + 0.08 * k); s.noise (1500, 5200, 0.05); break;
        case wBreath:    for (int k = 1; k <= std::min (s.harmonics, 5); ++k) s.crowd (k, 0.5 / (k * k), 0.8); s.noise (700, 6800, 0.42, -0.5); break;
        case wAir:       for (int k = 1; k <= std::min (s.harmonics, 6); ++k) for (int j = -9; j <= 9; ++j) s.add (k + (double) j / s.cycles, s.dice.next() * std::exp (-j * j / 26.0) / std::pow (k, 1.3), kTau * s.dice.next()); break;
        case wBells:     for (const auto& [r, a] : { std::pair { 0.5, 0.35 }, { 1.0, 1.0 }, { 1.2, 0.5 }, { 1.5, 0.35 }, { 2.0, 0.8 }, { 2.52, 0.3 }, { 3.02, 0.3 }, { 4.1, 0.24 }, { 5.32, 0.16 }, { 6.7, 0.1 } }) s.add (r, a, kTau * s.dice.next()); break;
        case wGlass:     for (const auto& [r, a] : { std::pair { 1.0, 1.0 }, { 1.0079, 0.5 }, { 2.32, 0.16 }, { 4.25, 0.22 }, { 6.63, 0.12 }, { 9.38, 0.07 } }) s.add (r, a, kTau * s.dice.next()); break;
        case wGongs:     for (const auto& [r, a] : { std::pair { 1.0, 1.0 }, { 1.0157, 0.7 }, { 1.52, 0.35 }, { 2.76, 0.5 }, { 2.79, 0.35 }, { 5.4, 0.3 }, { 5.45, 0.2 }, { 8.93, 0.14 } }) s.add (r, a, kTau * s.dice.next()); break;
        case wWires:     for (int k = 1; k <= s.harmonics; ++k) { const double r = k * std::sqrt (1.0 + 0.0011 * k * k); if (r < s.harmonics) s.add (r, (k % 5 == 0 ? 0.2 : 1.0) / std::pow (k, 0.9), kTau * s.dice.next()); } break;
        case wNight:     s.add (1, 0.25, 0); s.noise (90, 9000, 0.8, -0.62); break;
        default: break;
    }
}

Wave cyclic (int w)
{
    Wave out; const bool longOne = w >= wStrings; out.cycles = longOne ? 128 : 1; out.perOctave = longOne ? 1 : 2; const int zones = longOne ? 9 : 18;
    for (int z = 0; z < zones; ++z)
    {
        const double low = kLowest * std::exp2 ((double) z / out.perOctave), high = low * std::exp2 (1.0 / out.perOctave); const int h = std::clamp ((int) (20500.0 / high), 1, longOne ? 96 : 512);
        Spectrum s (std::sqrt (low * high), h, out.cycles); compose (w, s); int size = 64; while (size < (longOne ? 5 * h * out.cycles / 2 : 14 * h)) size *= 2;   // so fine that four points between samples suffice
        double power = 1e-30; for (const auto& b : s.bin) power += 0.5 * std::norm (b); const double g = 0.25 / std::sqrt (power);
        std::vector<std::complex<double>> a ((size_t) size); for (size_t i = 0; i < s.bin.size(); ++i) a[i] = s.bin[i]; transform (a);
        Level l; l.size = size; l.d.resize ((size_t) size + 3); for (int i = 0; i < size + 3; ++i) l.d[(size_t) i] = (float) (g * a[(size_t) ((i + size - 1) % size)].real()); out.levels.push_back (std::move (l));
    }
    return out;
}

// One hit, as it sounds on the C in the middle.
struct Hit
{
    std::vector<double> x; Dice dice { 99u };
    explicit Hit (double seconds) : x ((size_t) (seconds * kShotRate)) {}
    void mode (double hz, double amp, double t60, double from = 1.0, double glide = 0.01) { double p = dice.next(); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kShotRate; x[i] += amp * std::sin (kTau * p) * std::exp (-6.9 * t / t60); p += hz * (1.0 + (from - 1.0) * std::exp (-t / glide)) / kShotRate; } }
    void hiss (double hz, double q, double amp, double t60, double rise = 0.0005) { double a = 0.0, b = 0.0; const double g = std::tan (0.5 * kTau * hz / kShotRate), k = 1.0 / q, d = 1.0 / (1.0 + g * (g + k)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kShotRate, in = dice.both(), hp = (in - (g + k) * a - b) * d, bp = g * hp + a, lp = g * bp + b; a = g * hp + bp; b = g * bp + lp; x[i] += amp * k * bp * std::exp (-6.9 * t / t60) * std::min (1.0, t / rise); } }
};

Wave shot (int w)
{
    Hit h (w == wBellHit ? 0.9 : w == wGlassHit || w == wPick ? 0.6 : 0.3);
    switch (w)
    {
        case wWoodTick:  h.mode (784, 0.8, 0.09); h.mode (2065, 0.4, 0.05); h.mode (3890, 0.2, 0.03); h.hiss (2500, 1, 0.5, 0.02); break;
        case wMetalTick: for (const double f : { 2093.0, 3322.0, 4870.0, 6121.0, 7900.0 }) h.mode (f, 0.25, 0.16); h.hiss (7000, 1.5, 0.7, 0.05); break;
        case wShaker:    h.hiss (6500, 1.2, 1.3, 0.14, 0.012); h.hiss (9500, 2.0, 0.6, 0.09, 0.02); break;
        case wThump:     h.mode (131, 1.0, 0.28, 2.6, 0.018); h.hiss (900, 0.8, 0.3, 0.02); break;
        case wGlassHit:  for (const auto& [f, a] : { std::pair { 1046.5, 0.6 }, { 2430.0, 0.3 }, { 4452.0, 0.24 }, { 6940.0, 0.12 } }) h.mode (f, a, 0.55 * std::sqrt (1046.5 / f)); h.hiss (5200, 2, 0.4, 0.015); break;
        case wPick:      for (int k = 1; k < 28; ++k) h.mode (261.63 * k * std::sqrt (1.0 + 0.0002 * k * k), 0.7 * std::abs (std::sin (kTau * 0.5 * k * 0.13)) / k * 2.2, 1.1 / (1.0 + 0.22 * k)); h.hiss (3000, 0.8, 0.25, 0.012); break;
        case wBellHit:   for (const auto& [r, a] : { std::pair { 1.0, 0.6 }, { 1.2, 0.3 }, { 2.0, 0.5 }, { 2.74, 0.35 }, { 3.76, 0.2 }, { 5.41, 0.22 }, { 8.2, 0.1 } }) h.mode (523.25 * r, a, 0.9 / std::sqrt (r)); break;
        case wVoxBlip:   for (int k = 1; k < 24; ++k) h.mode (261.63 * k, 1.3 * spoken (kOh, 261.63 * k) / std::sqrt (k), 0.3, 0.93, 0.02); break;
        case wZap:       h.mode (523.25, 0.9, 0.12, 9.0, 0.012); break;
        default:         h.hiss (1300, 0.8, 1.6, 0.24, 0.02); h.mode (261.63, 0.25, 0.25); break;
    }
    double peak = 1e-9; for (const double v : h.x) peak = std::max (peak, std::abs (v)); const size_t fade = 480; for (size_t i = 0; i < h.x.size(); ++i) h.x[i] *= 0.85 / peak * std::min (1.0, (double) (h.x.size() - 1 - i) / fade);
    Wave out; out.shot = true; auto now = h.x; std::array<double, 49> kernel {}; for (int j = -24; j <= 24; ++j) { const double u = 0.225 * kTau * j; kernel[(size_t) (j + 24)] = 0.45 * (j == 0 ? 1.0 : std::sin (u) / u) * (0.54 + 0.46 * std::cos (0.5 * kTau * j / 25.0)); }
    for (int l = 0; l < 4; ++l)
    {
        Level v; v.size = (int) now.size(); v.d.assign (now.size() + 4, 0.0f); for (size_t i = 0; i < now.size(); ++i) v.d[i + 1] = (float) now[i]; out.levels.push_back (std::move (v));
        std::vector<double> half (now.size() / 2); for (size_t i = 0; i < half.size(); ++i) { double s = 0.0; for (int j = -24; j <= 24; ++j) { const int at = (int) i * 2 + j; if (at < 0 || at >= (int) now.size()) continue; s += now[(size_t) at] * kernel[(size_t) (j + 24)]; } half[i] = s; } now = std::move (half);
    }
    return out;
}

const std::vector<Wave>& waves() { static const std::vector<Wave> all = [] { std::vector<Wave> v; for (int w = 0; w < numWaves; ++w) v.push_back (w >= wWoodTick ? shot (w) : cyclic (w)); return v; }(); return all; }

// --- Lists of waves ----------------------------------------------------------------------------------------------
// Durations and crossfades count in 24ths of a quarter note, as on the original; left alone its clock runs at 105 a minute.
struct Step { short wave; signed char semi, cents; float level; short dur, fade; };
struct Sequence { const char* name; short loopFrom, loopTo; bool turns; std::vector<Step> steps; };   // loopFrom < 0: stays on its last step
const std::vector<Sequence>& sequences()
{
    static const std::vector<Sequence> all {
        { "Slow glass", 0, 5, false, { { wOctaves, 0, 0, 1, 44, 40 }, { wSoftOrgan, 0, 0, 0.9f, 36, 32 }, { wBellCycle, 0, 0, 0.9f, 48, 44 }, { wOo, 0, 0, 1, 40, 36 }, { wFifths, 0, 0, 0.7f, 36, 34 }, { wSine, 0, 0, 1, 40, 36 } } },
        { "Vowel walk", 0, 5, false, { { wAh, 0, 0, 1, 18, 12 }, { wOh, 0, 0, 1, 12, 10 }, { wOo, 0, 0, 1, 24, 14 }, { wEe, 0, 0, 0.8f, 18, 12 }, { wEh, 0, 0, 0.9f, 12, 10 }, { wEe, 0, 0, 0.8f, 12, 10 } } },
        { "Sixteen gates", 0, 15, false, { { wSaw, 0, 0, 1, 6, 1 }, { wPulse, 0, 0, 0.3f, 6, 1 }, { wSquare, 0, 0, 0.7f, 6, 1 }, { wSine, 0, 0, 0, 6, 1 }, { wNasal, 0, 0, 1, 6, 1 }, { wPulse, 0, 0, 0.3f, 6, 1 }, { wSaw, 12, 0, 0.6f, 6, 1 }, { wSine, 0, 0, 0, 6, 1 }, { wBuzz, 0, 0, 0.9f, 6, 1 }, { wSquare, 0, 0, 0.35f, 6, 1 }, { wSaw, 0, 0, 0.8f, 6, 1 }, { wSaw, 0, 0, 0.3f, 6, 1 }, { wNasal, 12, 0, 0.8f, 6, 1 }, { wSine, 0, 0, 0, 6, 1 }, { wPulse, 0, 0, 0.8f, 6, 1 }, { wPulse, 7, 0, 0.5f, 6, 1 } } },
        { "Kitchen parade", 0, 15, false, { { wThump, 0, 0, 1, 6, 1 }, { wShaker, 0, 0, 0.35f, 6, 1 }, { wWoodTick, 0, 0, 0.5f, 6, 1 }, { wShaker, 0, 0, 0.5f, 6, 1 }, { wMetalTick, 0, 0, 0.6f, 6, 1 }, { wShaker, 0, 0, 0.3f, 6, 1 }, { wThump, 0, 0, 0.7f, 6, 1 }, { wGlassHit, 0, 0, 0.35f, 6, 1 }, { wThump, 0, 0, 0.9f, 6, 1 }, { wWoodTick, 5, 0, 0.45f, 6, 1 }, { wShaker, 0, 0, 0.45f, 6, 1 }, { wPuff, 0, 0, 0.5f, 6, 1 }, { wMetalTick, 0, 0, 0.65f, 6, 1 }, { wShaker, 0, 0, 0.3f, 6, 1 }, { wWoodTick, -5, 0, 0.5f, 6, 1 }, { wZap, 0, 0, 0.3f, 6, 1 } } },
        { "Octave stairs", 0, 7, false, { { wOctaves, 0, 0, 1, 12, 3 }, { wSquare, 12, 0, 0.6f, 12, 3 }, { wBellCycle, 0, 0, 0.9f, 12, 3 }, { wOctaves, 24, 0, 0.45f, 12, 3 }, { wHollow, 12, 0, 0.7f, 12, 3 }, { wPulse, 0, 0, 0.7f, 12, 3 }, { wBellCycle, 12, 0, 0.6f, 12, 3 }, { wSine, 24, 0, 0.6f, 12, 3 } } },
        { "Fifth lantern", 0, 7, true, { { wGlassHit, 0, 0, 1, 12, 2 }, { wGlassHit, 7, 0, 0.8f, 12, 2 }, { wPick, 12, 0, 0.8f, 12, 2 }, { wGlassHit, 19, 0, 0.6f, 12, 2 }, { wBellHit, 12, 0, 0.6f, 12, 2 }, { wPick, 7, 0, 0.8f, 12, 2 }, { wGlassHit, 24, 0, 0.5f, 12, 2 }, { wPick, 19, 0, 0.6f, 12, 2 } } },
        { "Metal rain", 0, 10, false, { { wMetalTick, 0, 0, 0.6f, 5, 1 }, { wBellHit, 12, 0, 0.5f, 7, 2 }, { wGlassHit, 7, 0, 0.7f, 9, 2 }, { wMetalTick, -7, 0, 0.4f, 4, 1 }, { wBellHit, 19, 0, 0.4f, 11, 2 }, { wGlassHit, 12, 0, 0.7f, 6, 2 }, { wPick, 0, 0, 0.5f, 8, 2 }, { wGlassHit, 24, 0, 0.4f, 5, 1 }, { wMetalTick, 5, 0, 0.5f, 7, 1 }, { wBellHit, 7, 0, 0.5f, 10, 2 }, { wGlassHit, 0, 0, 0.6f, 9, 2 } } },
        { "Breathing choir", 0, 3, true, { { wChoir, 0, 0, 1, 60, 48 }, { wBreath, 0, 0, 0.7f, 36, 30 }, { wOo, 0, 6, 0.9f, 48, 44 }, { wAir, 12, 0, 0.8f, 44, 36 } } },
        { "Digital garden", 0, 11, false, { { wFolded, 0, 0, 0.9f, 8, 4 }, { wStairs, 12, 0, 0.7f, 8, 4 }, { wComb, 0, 0, 0.7f, 6, 3 }, { wPrimes, 0, 0, 0.8f, 10, 5 }, { wThin, 12, 0, 0.5f, 6, 3 }, { wFolded, 7, 0, 0.6f, 6, 3 }, { wBellCycle, 0, 0, 0.9f, 12, 6 }, { wNasal, 0, 0, 0.6f, 6, 3 }, { wStairs, 0, 0, 0.9f, 8, 4 }, { wComb, 12, 0, 0.5f, 6, 3 }, { wEe, 0, 0, 0.7f, 10, 5 }, { wPrimes, -12, 0, 0.8f, 10, 5 } } },
        { "Slow tide", 0, 4, true, { { wStrings, 0, 0, 1, 80, 72 }, { wChoir, 0, 0, 0.9f, 72, 64 }, { wAir, 0, 0, 1, 64, 60 }, { wWires, 0, 0, 0.6f, 72, 66 }, { wStrings, 12, 0, 0.6f, 60, 56 } } },
        { "Stutter saw", 0, 7, false, { { wSaw, 0, 0, 1, 3, 1 }, { wSine, 0, 0, 0, 3, 1 }, { wSaw, 0, 0, 0.8f, 3, 1 }, { wSine, 0, 0, 0, 3, 1 }, { wBuzz, 0, 0, 1, 6, 1 }, { wSine, 0, 0, 0, 6, 1 }, { wSaw, 0, 0, 0.6f, 6, 1 }, { wSine, 0, 0, 0, 18, 1 } } },
        { "Long dissolve", -1, 0, false, { { wBuzz, 0, 0, 0.8f, 10, 9 }, { wSaw, 0, 0, 0.9f, 20, 18 }, { wReed, 0, 0, 0.9f, 32, 30 }, { wSoftOrgan, 0, 0, 1, 48, 46 }, { wOo, 0, 0, 1, 60, 56 }, { wSine, 0, 0, 1, 48, 40 } } },
        { "Triplet bells", 0, 5, false, { { wBellHit, 0, 0, 0.9f, 16, 2 }, { wBellHit, 12, 0, 0.5f, 16, 2 }, { wBellHit, 7, 0, 0.6f, 16, 2 }, { wGlassHit, 12, 0, 0.8f, 16, 2 }, { wBellHit, 19, 0, 0.4f, 16, 2 }, { wGlassHit, 0, 0, 0.8f, 16, 2 } } },
        { "Shimmer", 1, 6, true, { { wPick, 0, 0, 1, 8, 6 }, { wOctaves, 0, 0, 0.9f, 10, 8 }, { wOctaves, 12, 4, 0.6f, 12, 10 }, { wGlass, 0, 0, 0.8f, 14, 12 }, { wBellCycle, 12, -4, 0.5f, 10, 8 }, { wFifths, 0, 0, 0.6f, 12, 10 }, { wOctaves, 24, 0, 0.35f, 10, 8 } } } };
    return all;
}
constexpr int kNumSequences = 14;
constexpr int seq (int i) { return numWaves + i; }
enum S { sGlass, sVowels, sGates, sKitchen, sStairs, sFifths, sRain, sChoir, sGarden, sTide, sStutter, sDissolve, sTriplets, sShimmer };

// --- Paths -------------------------------------------------------------------------------------------------------
struct Point { float x, y, t; };                        // t: the way to here, seconds; the last one is where a key let go leads
enum Loop { once, zeroThree, oneThree, twoThree, zeroThreeBack, oneThreeBack, twoThreeBack };
struct Way { std::array<Point, 5> p; int loop; };
constexpr Way kRound   { { { { -1, 0, 0 }, { 0, 1, 1.0f }, { 1, 0, 1.0f }, { 0, -1, 1.0f }, { 0, 0, 1.0f } } }, zeroThree };
constexpr Way kZigzag  { { { { -1, 0, 0 }, { 0.6f, 0.4f, 0.5f }, { -0.4f, -0.6f, 0.5f }, { 1, 0, 0.5f }, { 0, 0, 1.0f } } }, zeroThreeBack };
constexpr Way kFall    { { { { 0, 1, 0 }, { 0, 0.4f, 0.12f }, { 0, -0.5f, 0.7f }, { 0, -1, 2.5f }, { 0, -1, 1.0f } } }, once };

struct Source { int index; float semi, cents, level; };
struct Recipe
{
    const char* name; std::array<Source, 4> osc; Way way; bool sync;
    float cutoff, track, env;                           // semitones: the note where the filter sits, how far it follows the key, what its envelope adds
    float a, d, s, r, fa, fd, fs, vibrato, space, gain; // seconds and shares
};
const Recipe kRecipes[] {
    { "Lantern glass", { { { seq (sGlass), 0, 0, 1 }, { wStrings, 0, 0, 0.9f }, { wOctaves, 0, 5, 0.8f }, { wChoir, 0, 0, 1 } } }, { { { { -0.7f, 0, 0 }, { 0, 0.6f, 1.6f }, { 0.6f, 0, 2.2f }, { -0.2f, -0.7f, 2.4f }, { -0.4f, 0, 1.0f } } }, zeroThree }, false, 106, 0.4f, 8, 0.03f, 2.5f, 0.8f, 1.2f, 0.4f, 2.0f, 0.5f, 0.02f, 0.32f, 0.38f },
    { "Vowel orbit", { { { seq (sVowels), 0, 0, 1 }, { wChoir, 0, 0, 1 }, { seq (sVowels), 12, 5, 0.6f }, { wOo, 0, -5, 1 } } }, kRound, false, 112, 0.3f, 0, 0.12f, 1.0f, 0.9f, 0.7f, 0.1f, 1, 1, 0.10f, 0.3f, 0.32f },
    { "Rain on rails", { { { seq (sRain), 0, 0, 1 }, { seq (sFifths), 0, 0, 1 }, { wGlass, 0, 0, 0.8f }, { wAir, 0, 0, 0.9f } } }, { { { { -0.6f, 0.4f, 0 }, { -0.2f, 0.8f, 2.0f }, { 0.4f, -0.3f, 2.0f }, { -0.5f, -0.5f, 2.0f }, { 0, -0.6f, 1.5f } } }, zeroThree }, true, 116, 0.3f, 0, 0.004f, 2.0f, 0.85f, 1.4f, 0.01f, 1, 1, 0, 0.42f, 1.15f },
    { "Slow tide", { { { seq (sTide), 0, 0, 1 }, { seq (sTide), 0, 7, 0.9f }, { wStrings, -12, 0, 0.9f }, { wAir, 0, 0, 1 } } }, { { { { 0, 0, 0 }, { -0.8f, 0.2f, 3.0f }, { 0.5f, -0.2f, 4.0f }, { 0, 0.8f, 4.0f }, { 0, -0.6f, 2.0f } } }, oneThreeBack }, false, 98, 0.45f, 12, 0.9f, 3.0f, 0.85f, 2.2f, 2.5f, 4.0f, 0.4f, 0.03f, 0.45f, 0.53f },
    { "Stair lights", { { { seq (sStairs), 0, 0, 1 }, { wSoftOrgan, 0, 0, 0.5f }, { seq (sStairs), 0, 6, 0.9f }, { wOctaves, -12, 0, 0.7f } } }, { { { { -1, 0, 0 }, { 1, 0, 2.0f }, { -1, 0, 2.0f }, { 1, 0, 2.0f }, { 0, 0, 0.5f } } }, zeroThreeBack }, true, 110, 0.35f, 6, 0.003f, 1.5f, 0.85f, 0.4f, 0.01f, 0.8f, 0.4f, 0, 0.3f, 0.49f },
    { "Kitchen parade", { { { seq (sKitchen), 0, 0, 1 }, { wOo, 0, 0, 0.7f }, { wThin, -12, 0, 0.6f }, { seq (sKitchen), 0, 0, 1 } } }, { { { { -0.8f, 0, 0 }, { -0.5f, 0.3f, 2.0f }, { -0.5f, -0.3f, 2.0f }, { -0.8f, 0, 2.0f }, { -0.8f, 0, 0.5f } } }, zeroThree }, true, 122, 0, 0, 0.001f, 1, 1, 0.25f, 0.01f, 1, 1, 0, 0.12f, 0.45f },
    { "Frozen bells", { { { wBellHit, 0, 0, 0.5f }, { wBells, 0, 0, 0.6f }, { seq (sTriplets), 0, 0, 0.9f }, { wGlass, 12, 3, 0.7f } } }, { { { { -1, 0, 0 }, { -0.3f, 0.5f, 0.6f }, { 0.2f, -0.6f, 1.6f }, { 0.5f, 0.3f, 2.4f }, { 0, -0.8f, 1.5f } } }, once }, false, 114, 0.4f, 0, 0.001f, 4.0f, 0.35f, 2.0f, 0.01f, 1, 1, 0, 0.4f, 0.9f },
    { "Breathing wall", { { { seq (sChoir), 0, 0, 1 }, { wBreath, 0, 0, 0.8f }, { seq (sChoir), 12, -6, 0.6f }, { wStrings, 0, 4, 0.9f } } }, kRound, false, 104, 0.4f, 8, 0.35f, 2.0f, 0.9f, 1.6f, 1.0f, 2.0f, 0.5f, 0.05f, 0.4f, 0.41f },
    { "Digital garden", { { { seq (sGarden), 0, 0, 1 }, { wFolded, 0, 6, 0.7f }, { seq (sGarden), 12, 0, 0.6f }, { wStairs, -12, 0, 0.8f } } }, kZigzag, true, 108, 0.4f, 14, 0.004f, 1.5f, 0.7f, 0.5f, 0.003f, 0.6f, 0.3f, 0, 0.25f, 0.52f },
    { "Four corners", { { { wSoftOrgan, 0, 0, 1 }, { wReed, 0, 3, 0.9f }, { wFullOrgan, 0, 0, 0.9f }, { wHollow, 0, -3, 1 } } }, { { { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } } }, once }, false, 118, 0.3f, 0, 0.006f, 1, 1, 0.12f, 0.01f, 1, 1, 0.08f, 0.18f, 0.37f },
    { "Bowed weather", { { { wStrings, 0, 0, 1 }, { wWires, 0, 6, 0.7f }, { wNight, 0, 0, 0.5f }, { wStrings, 12, -6, 0.7f } } }, { { { { -1, 0, 0 }, { -0.3f, 0.5f, 1.5f }, { 0.35f, 0.2f, 2.5f }, { -0.4f, -0.5f, 2.5f }, { -0.6f, 0, 1.0f } } }, oneThree }, false, 101, 0.5f, 10, 0.25f, 1.5f, 0.85f, 0.9f, 0.6f, 1.5f, 0.5f, 0.12f, 0.35f, 0.46f },
    { "Pulse engine", { { { seq (sGates), 0, 0, 1 }, { seq (sStutter), 0, 0, 0.9f }, { seq (sGates), -12, 5, 0.9f }, { wSaw, -12, -5, 0.6f } } }, { { { { -1, 0, 0 }, { 0, 0.8f, 4.0f }, { 1, 0, 4.0f }, { 0, -0.5f, 4.0f }, { -0.5f, 0, 0.3f } } }, zeroThree }, true, 92, 0.5f, 22, 0.002f, 0.8f, 0.9f, 0.12f, 0.002f, 1.2f, 0.35f, 0, 0.12f, 0.52f },
    { "Plucked orbit", { { { wPick, 0, 0, 0.55f }, { wGlassHit, 0, 0, 0.4f }, { seq (sShimmer), 0, 0, 0.8f }, { wOctaves, 0, 4, 0.6f } } }, { { { { -1, 0, 0 }, { -0.4f, 0.4f, 0.12f }, { 0.4f, 0.1f, 0.5f }, { 0.3f, -0.6f, 2.0f }, { 0.4f, -0.4f, 1.0f } } }, once }, false, 116, 0.4f, 0, 0.001f, 3.0f, 0.25f, 0.7f, 0.01f, 1, 1, 0, 0.28f, 0.75f },
    { "Deep square", { { { wSquare, 0, 0, 1 }, { wSaw, 0, 5, 0.9f }, { wThin, 0, -5, 0.8f }, { wSine, -12, 0, 1.2f } } }, kFall, false, 72, 0.6f, 34, 0.002f, 0.7f, 0.6f, 0.12f, 0.002f, 0.45f, 0.15f, 0, 0.05f, 0.42f },
    { "Long dissolve", { { { seq (sDissolve), 0, 0, 1 }, { seq (sDissolve), 0, 9, 0.9f }, { wFifths, 12, 0, 0.4f }, { wAir, 0, 0, 0.9f } } }, { { { { -0.8f, 0.2f, 0 }, { 0, 0.6f, 1.0f }, { -0.3f, -0.2f, 2.0f }, { 0.2f, -0.6f, 4.0f }, { 0, -1, 2.0f } } }, once }, false, 120, 0.2f, 0, 0.002f, 5.0f, 0.6f, 1.2f, 0.01f, 1, 1, 0.02f, 0.33f, 0.42f },
    { "Paper voice", { { { wNasal, 0, 0, 1 }, { wEh, 0, 0, 1 }, { wPulse, 0, 7, 0.8f }, { wAh, 0, -4, 1 } } }, { { { { 0, 1, 0 }, { -0.4f, 0.2f, 0.18f }, { 0, -0.7f, 0.5f }, { 0.3f, 0, 1.2f }, { 0, -1, 0.3f } } }, twoThreeBack }, false, 107, 0.5f, 8, 0.02f, 0.6f, 0.9f, 0.18f, 0.01f, 0.5f, 0.5f, 0.22f, 0.2f, 0.42f } };

// --- The instrument ----------------------------------------------------------------------------------------------
enum P { pSound, pX, pY, pPath, pDepth, pPathTime, pLoop, pPathSync, p0x, p0y, p1x, p1y, p1t, p2x, p2y, p2t, p3x, p3y, p3t, pOscA, pOscB, pOscC, pOscD, pSeqTime, pSeqFade, pSeqSync, pSeqStart,
         pCutoff, pExciter, pFilterEnv, pAttack, pDecay, pSustain, pRelease, pWheel, pVelocity, pSpace, pWidth, pLevel, pOwnA, pOwnB, pOwnC, pOwnD, numParams };

struct Player                                           // one wave being read
{
    const Wave* wave = nullptr; const float* d = nullptr; int size = 0, zone = 0; double pos = 0.0, inc = 0.0, semi = 0.0; float level = 0.0f, gain = 0.0f, step = 0.0f;
    void off() noexcept { wave = nullptr; gain = step = 0.0f; }
    void begin (const Wave& w, double s, float l) noexcept { wave = &w; semi = s; level = l; pos = 0.0; zone = -1; gain = step = 0.0f; }
    void tune (double note, double rate) noexcept
    {
        if (wave == nullptr) return; const double hz = std::clamp (hertz (note + semi), 4.0, 0.45 * rate);
        if (wave->shot) { const double ratio = hz / wave->root * kShotRate / rate; if (zone < 0) { zone = std::clamp ((int) std::ceil (std::log2 (ratio)), 0, (int) wave->levels.size() - 1); d = wave->levels[(size_t) zone].d.data(); size = wave->levels[(size_t) zone].size; } inc = ratio * std::exp2 (-zone); return; }
        // The zone stays while the note bends a little, so nothing switches under a vibrato.
        const double z = std::log2 (hz / kLowest) * wave->perOctave; if (zone < 0 || z > zone + 1.0 + 0.3 * wave->perOctave || z < zone - 0.3 * wave->perOctave) { zone = std::clamp ((int) std::floor (z), 0, (int) wave->levels.size() - 1); d = wave->levels[(size_t) zone].d.data(); size = wave->levels[(size_t) zone].size; }
        inc = hz / (rate * wave->cycles);
    }
    void add (float* out, int n) noexcept
    {
        if (wave == nullptr || (gain == 0.0f && step == 0.0f)) { if (wave != nullptr) { pos += inc * n; if (! wave->shot) pos -= std::floor (pos); } return; }
        float g = gain; const float s = step; double p = pos; const auto read = [&] (double at) { const int i = (int) at; const float f = (float) (at - i), a = d[i], b = d[i + 1], c = d[i + 2], e = d[i + 3], c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c); return ((c3 * f + c2) * f + c1) * f + b; };
        if (wave->from >= 0.0) { const double end = wave->to * std::exp2 (-zone), length = (wave->to - wave->from) * std::exp2 (-zone); for (int i = 0; i < n; ++i) { g += s; if (p >= end) p -= length * (1.0 + std::floor ((p - end) / length)); out[i] += g * read (p); p += inc; } }
        else if (wave->shot) { for (int i = 0; i < n; ++i) { if (p >= size) break; g += s; out[i] += g * read (p); p += inc; } }
        else { const double m = size; for (int i = 0; i < n; ++i) { g += s; out[i] += g * read (p * m); p += inc; if (p >= 1.0) p -= 1.0; } }
        pos = p; gain = g;
    }
};

// What is the player's: the recordings as waves, and the lists. Lists that are changed keep the recordings they have.
struct OwnFiles { std::vector<OwnWave> files; std::array<Wave, kOwnWaves> waves; std::array<bool, kOwnWaves> there {}; };
struct OwnSet { std::shared_ptr<const OwnFiles> files; std::array<Sequence, kOwnLists> lists; };
constexpr int kOwnWaveAt = 1000, kOwnListAt = 1100;     // places in Source::index behind all that the instrument has
// A wave of a step: one of the instrument, or behind them one of the player's. A file that is not there is silent.
inline std::pair<const Wave*, bool> waveOf (int w, const OwnSet* own) noexcept
{
    if (w >= 0 && w < numWaves) return { &waves()[(size_t) w], true }; const int k = w - numWaves; if (own != nullptr && own->files != nullptr && k >= 0 && k < kOwnWaves && own->files->there[(size_t) k]) return { &own->files->waves[(size_t) k], true }; return { &waves()[wSine], false };
}

struct Osc                                              // a wave, or a list of them
{
    const OwnSet* own = nullptr; std::array<Player, 2> play; int now = 0, step = 0, way = 1; const Sequence* list = nullptr; double clock = 0.0, fade = 0.0, faded = 0.0, semi = 0.0; float level = 0.0f; bool even = false;
    void begin (const Source& s, int start) noexcept
    {
        semi = s.semi + 0.01 * s.cents; level = s.level; for (auto& p : play) p.off(); now = 0; way = 1; clock = faded = fade = 0.0; list = s.index >= kOwnListAt ? &own->lists[(size_t) (s.index - kOwnListAt)] : s.index >= numWaves && s.index < kOwnWaveAt ? &sequences()[(size_t) (s.index - numWaves)] : nullptr;
        if (list == nullptr) { play[0].begin (*waveOf (s.index >= kOwnWaveAt ? numWaves + s.index - kOwnWaveAt : s.index, own).first, semi, 1.0f); return; }
        step = std::clamp (start, 0, (int) list->steps.size() - 1); const auto& q = list->steps[(size_t) step]; const auto [w, there] = waveOf (q.wave, own); play[0].begin (*w, semi + q.semi + 0.01 * q.cents, there ? q.level : 0.0f);
    }
    // One look: how far the list has come, and how loud its two waves are. `unit`: one 24th in samples.
    void look (int samples, double unit, double fadeScale, double rate) noexcept
    {
        if (list == nullptr) return;
        clock += samples; faded += samples; double dur = std::max ((double) kTick, list->steps[(size_t) step].dur * unit);
        for (int guard = 0; clock >= dur && guard < 4; ++guard)
        {
            int next = step + way;
            if (list->loopFrom < 0) { if (next >= (int) list->steps.size()) { clock = 0.0; break; } }
            else if (list->turns) { if (next > list->loopTo) { way = -1; next = step - 1; } else if (next < list->loopFrom && way < 0) { way = 1; next = step + 1; } }
            else if (next > list->loopTo) next = list->loopFrom;
            const auto& was = list->steps[(size_t) step]; const auto& is = list->steps[(size_t) next]; clock -= dur; dur = std::max ((double) kTick, is.dur * unit);
            const auto found = waveOf (is.wave, own); const Wave& w = *found.first; auto& old = play[(size_t) now]; now = 1 - now; auto& fresh = play[(size_t) now];
            fresh.begin (w, semi + is.semi + 0.01 * is.cents, found.second ? is.level : 0.0f); even = old.wave != nullptr && ! w.shot && ! old.wave->shot && w.cycles == old.wave->cycles && was.semi == is.semi && was.cents == is.cents; if (even) fresh.pos = old.pos;
            fade = std::min (std::max (was.fade * unit * fadeScale, 0.0015 * rate), dur); faded = clock; step = next;
        }
    }
    void aim (float weight, int n) noexcept
    {
        float in = 1.0f, out = 0.0f; if (list != nullptr && faded < fade) { const double x = std::clamp (faded / fade, 0.0, 1.0); in = (float) (even ? x : std::sin (0.25 * kTau * x)); out = (float) (even ? 1.0 - x : std::cos (0.25 * kTau * x)); }
        auto& a = play[(size_t) now]; auto& b = play[(size_t) (1 - now)];
        a.step = (weight * level * a.level * in - a.gain) / (float) n; b.step = (weight * level * b.level * out - b.gain) / (float) n;
        if (b.wave != nullptr && out == 0.0f && b.gain < 1e-7f) b.off();
    }
};

struct Low4 { double a = 0, b = 0, c = 0, d = 0; };    // the four memories of the filter, one side

struct Voice
{
    bool on = false, gate = false, held = false, killed = false; int note = 60; long long age = 0; float hard = 0.8f, squeeze = 0.0f; const Recipe* r = nullptr; const OwnSet* own = nullptr; std::array<Osc, 4> osc; std::array<Low4, 2> low; std::array<double, 2> bright {};
    double amp = 0.0, filter = 0.0, kill = 1.0, breathe = 0.0, since = 0.0; int stage = 0, fstage = 0; float gain = 0.0f, step = 0.0f; double g = 0.1, k = 1.4142, d1 = 1.0;
    int from = 0, to = 1, dir = 1; double t = 0.0, x0 = 0.0, y0 = 0.0, x = 0.0, y = 0.0, sx = 0.0, sy = 0.0; bool ending = false, arrived = false; std::array<float, 4> pl {}, pr {};
};

class VectorPath final : public Instrument, public OwnWork, public HasOwnFiles
{
public:
    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            auto next = std::make_shared<OwnFiles>(); std::string say; next->files = readOwnWaves (path, kOwnWaves, 8, 12.0, Short::cycle, say); bool any = path.empty();
            for (size_t i = 0; i < next->files.size(); ++i) { const auto& f = next->files[i]; if (! f.there) continue; Wave& w = next->waves[i]; w.shot = true; w.root = f.root; if (f.loops) { w.from = f.from; w.to = f.to; } for (size_t l = 0; l < f.levels.size(); ++l) w.levels.push_back ({ f.levels[l], f.size[l] }); next->there[i] = any = true; }
            if (! any) { error = say; return false; } remarks_ = say; files_ = std::move (next); hand(); return true;
        }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    bool loadData (const std::string& text, std::string& error) override { WaveLists next; if (! fromText (text, next, error)) return false; lists_ = std::move (next); hand(); return true; }
    std::string remarks() const override { return remarks_; }
    std::vector<OwnFile> ownFiles (int points) const override { return files_ != nullptr ? filesOf (files_->files, points) : std::vector<OwnFile>(); }
    void collectGarbage() override { swap_.reclaim(); }

    void prepare (double rate, int) override
    {
        rate_ = rate; (void) waves(); (void) sequences(); for (auto& d : late_) d.assign ((size_t) (0.05 * rate) + 8, 0.0f);
        static constexpr double ms[] { 31.7, 37.9, 44.3, 53.1 }; for (size_t i = 0; i < 4; ++i) room_[i].assign ((size_t) (ms[i] * 0.001 * rate), 0.0f); reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : v_) v = Voice {}; s_ = p_; left_ = 0; age_ = 0; bend_ = bendTo_ = wheel_ = wheelTo_ = push_ = pushTo_ = breath_ = breathTo_ = 0.0; pedal_ = false; sway_ = 0.0; quiet_ = true; still_ = 0; clearRoom(); out_ = outStep_ = 0.0f; fxGain_ = (float) spaceNow();
        x_.store (0); y_.store (0); step_.store (0);
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < numParams) p_[(size_t) i] = std::isfinite (v) ? v : 0.0f; }
    double tailSeconds() const noexcept override { return 4.0; }
    int numReadouts() const noexcept override { return 6; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Position A-C" : i == 1 ? "Position D-B" : i == 2 ? "Step of A" : i == 3 ? "Step of B" : i == 4 ? "Step of C" : "Step of D"; }
    float readout (int i) const noexcept override { return i == 0 ? x_.load (std::memory_order_relaxed) : i == 1 ? y_.load (std::memory_order_relaxed) : i == 2 ? step_.load (std::memory_order_relaxed) : steps_[(size_t) std::clamp (i - 3, 0, 2)].load (std::memory_order_relaxed); }

protected:
    void begin (const Block& b) noexcept override { const double t = b.transport.bpm; bpm_ = std::isfinite (t) && t > 10.0 && t < 999.0 ? t : 120.0; if (swap_.waiting() || leaving_ != nullptr) takeOver(); }

    // Other recordings: what plays the old ones fades before they go back. Other lists only: a key that is held goes on in them.
    void takeOver() noexcept
    {
        if (leaving_ != nullptr) { for (const auto& v : v_) if (v.on && v.own == leaving_.get()) return; if (! swap_.canRetire()) return; swap_.retire (leaving_.release()); }
        if (! swap_.waiting()) return; OwnSet* next = swap_.take(); if (next == nullptr) return; leaving_ = std::move (own_); own_.reset (next); if (leaving_ == nullptr) return;
        for (auto& v : v_)
        {
            if (! v.on || v.own != leaving_.get()) continue; bool goesOn = leaving_->files == next->files; const Sequence* const first = leaving_->lists.data();
            for (const auto& o : v.osc) if (o.list >= first && o.list < first + kOwnLists && next->lists[(size_t) (o.list - first)].steps.empty()) goesOn = false; if (! goesOn) { v.killed = true; continue; }
            v.own = next; for (auto& o : v.osc) { if (o.own != nullptr) o.own = next; if (o.list >= first && o.list < first + kOwnLists) { o.list = &next->lists[(size_t) (o.list - first)]; o.step = std::min (o.step, (int) o.list->steps.size() - 1); } }
        }
    }

    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          if (e.value > 0.0f) start (e.note, e.value); else letGo (e.note); break;
            case K::off:         letGo (e.note); break;
            case K::bend:        bendTo_ = std::clamp ((double) e.value, -48.0, 48.0); break;
            case K::pressure:    pushTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::keyPressure: for (auto& v : v_) if (v.on && v.note == e.note) v.squeeze = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::modulation:  wheelTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::breath:      breathTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : v_) if (v.on && v.held) release (v); break;
            case K::allOff:      pedal_ = false; for (auto& v : v_) if (v.on && (v.gate || v.held)) release (v); break;
            default: break;
        }
    }

    void render (float* l, float* r, int n) noexcept override
    {
        while (n > 0)
        {
            if (left_ == 0) { control(); left_ = kTick; }
            const int m = std::min (n, left_); if (! quiet_) chunk (l, r, m); l += m; r += m; n -= m; left_ -= m;
        }
    }

private:
    // On the control thread: files and lists together, for the audio thread.
    void hand()
    {
        auto next = std::make_unique<OwnSet>(); next->files = files_;
        for (size_t i = 0; i < kOwnLists; ++i) { const auto& l = lists_[i]; auto& s = next->lists[i]; s.name = "My list"; s.loopFrom = (short) l.from; s.loopTo = (short) l.to; s.turns = l.turns; for (const auto& p : l.steps) s.steps.push_back ({ (short) p.wave, (signed char) p.semi, (signed char) p.cents, (float) p.level, (short) p.length, (short) p.fade }); }
        swap_.reclaim(); swap_.publish (std::move (next));
    }

    int choice (int i) const noexcept { return (int) std::lround (p_[(size_t) i]); }
    double value (int i) const noexcept { return s_[(size_t) i]; }
    static double times (double percent) noexcept { return std::exp2 (percent / 20.0); }     // 100 on the dial: 32 times as long
    const Recipe& recipe() const noexcept { return kRecipes[(size_t) std::clamp (choice (pSound), 0, (int) std::size (kRecipes) - 1)]; }
    double spaceNow() const noexcept { return std::clamp (recipe().space + 0.01 * value (pSpace), 0.0, 1.0); }

    void start (int note, float hard) noexcept
    {
        for (auto& v : v_) if (v.on && ! v.killed && v.note == note && v.held) release (v);      // the pedal does not pile up the same key
        int busy = 0; for (const auto& v : v_) busy += v.on && ! v.killed;
        if (busy >= kVoices) { Voice* w = nullptr; double least = 1e12; for (auto& v : v_) if (v.on && ! v.killed) { const double s = v.gate || v.held ? (v.gate ? 2.0e6 : 1.0e6) + 1.0e-3 * (double) (v.age % 100000000) : v.amp * v.hard; /* what was let go and is quietest, then the oldest */ if (s < least) { least = s; w = &v; } } if (w != nullptr) w->killed = true; }
        Voice* b = nullptr; for (auto& v : v_) if (! v.on) { b = &v; break; } if (b == nullptr) for (auto& v : v_) if (v.killed && (b == nullptr || v.kill < b->kill)) b = &v; if (b == nullptr) b = &v_[0];
        *b = Voice {}; Voice& v = *b; v.on = v.gate = true; v.note = note; v.age = ++age_; v.hard = std::clamp (hard, 0.0f, 1.0f); v.r = &recipe();
        for (int i = 0; i < 4; ++i)
        {
            Source s = v.r->osc[(size_t) i]; const int own = choice (pOscA + i); if (own > 0) s = { std::min (own - 1, numWaves + kNumSequences - 1), 0.0f, i == 1 ? 5.0f : i == 2 ? -5.0f : 0.0f, 1.0f };
            int steps = s.index >= numWaves ? (int) sequences()[(size_t) (s.index - numWaves)].steps.size() : 1;
            if (const int mineIs = choice (pOwnA + i) - 1; mineIs >= 0 && own_ != nullptr)
            {
                const float cents = i == 1 ? 5.0f : i == 2 ? -5.0f : 0.0f; const int which = mineIs - kOwnWaves;
                if (which < 0 ? own_->files != nullptr && own_->files->there[(size_t) mineIs] : which < kOwnLists && ! own_->lists[(size_t) which].steps.empty()) { s = { which < 0 ? kOwnWaveAt + mineIs : kOwnListAt + which, 0.0f, cents, 1.0f }; steps = which < 0 ? 1 : (int) own_->lists[(size_t) which].steps.size(); v.own = own_.get(); }
            }
            v.osc[(size_t) i].own = s.index >= kOwnWaveAt ? own_.get() : nullptr; v.osc[(size_t) i].begin (s, (int) (0.01 * value (pSeqStart) * v.hard * (steps - 1) + 0.5));
        }
        const Point p = point (v, 0); v.x0 = v.sx = p.x; v.y0 = v.sy = p.y; v.arrived = pathOf (v) == nullptr; if (quiet_) fxGain_ = fxAim_ = (float) spaceNow(); quiet_ = false; still_ = 0; look (v, 0, std::max (1, left_));
    }
    void letGo (int note) noexcept { for (auto& v : v_) if (v.on && v.gate && v.note == note) { if (pedal_) { v.gate = false; v.held = true; } else release (v); } }
    void release (Voice& v) noexcept { v.gate = v.held = false; v.stage = 3; if (hasEnd (v)) { v.ending = true; v.arrived = false; v.x0 = v.x; v.y0 = v.y; v.t = 0.0; } }

    // --- the path
    const Way* pathOf (const Voice& v) const noexcept { switch (choice (pPath)) { case 0: return &v.r->way; case 1: return nullptr; case 3: return &kRound; case 4: return &kZigzag; case 5: return &kFall; default: return &v.r->way; } }
    bool mine() const noexcept { return choice (pPath) == 2; }
    bool hasEnd (const Voice&) const noexcept { return ! mine() && choice (pPath) != 1; }
    Point point (const Voice& v, int i) const noexcept
    {
        if (mine() && i < 4) { static constexpr int at[] { p0x, p1x, p2x, p3x }; const int b = at[i]; return { (float) (0.01 * value (b)), (float) (0.01 * value (b + 1)), i == 0 ? 0.0f : (float) value (b + 2) }; }
        const Way* w = pathOf (v); return w != nullptr ? w->p[(size_t) i] : Point { 0, 0, 1 };
    }
    void wander (Voice& v, double dt) noexcept
    {
        if (choice (pPath) == 1) { v.x = v.x0 = v.y = v.y0 = 0.0; return; }
        const bool sync = mine() || choice (pPathSync) == 2 ? choice (pPathSync) == 2 : choice (pPathSync) == 1 ? false : v.r->sync; dt *= sync ? bpm_ / 120.0 : 1.0; dt /= value (pPathTime);
        if (v.ending) { const Point e = point (v, 4); const double T = std::max (0.005, (double) e.t); v.t += dt; const double f = std::min (1.0, v.t / T); v.x = v.x0 + (e.x - v.x0) * f; v.y = v.y0 + (e.y - v.y0) * f; return; }
        if (! v.arrived) v.t += dt;
        const int pick = choice (pLoop), loop = pick > 0 ? pick - 1 : mine() ? zeroThree : pathOf (v)->loop, first = loop == once ? 0 : (loop - 1) % 3; const bool back = loop >= zeroThreeBack;
        for (int guard = 0; ! v.arrived && guard < 8; ++guard)
        {
            // The way between two points takes the time of the later one; straight back to the start of the loop, that of the last.
            const double T = std::max (0.005, (double) point (v, v.to < v.from ? (v.dir < 0 ? v.from : 3) : v.to).t);
            if (v.t < T) { const Point b = point (v, v.to); const double f = v.t / T; v.x = v.x0 + (b.x - v.x0) * f; v.y = v.y0 + (b.y - v.y0) * f; return; }
            v.t -= T; const Point at = point (v, v.to); v.x0 = at.x; v.y0 = at.y; v.from = v.to;
            if (v.dir > 0 && v.to >= 3) { if (loop == once) { v.arrived = true; v.t = 0.0; } else if (back) { v.dir = -1; v.to = 2; } else v.to = first; }
            else if (v.dir < 0 && v.to <= first) { v.dir = 1; v.to = v.from + 1; }
            else v.to += v.dir;
        }
        const Point at = point (v, v.from); v.x = v.arrived ? at.x : v.x0; v.y = v.arrived ? at.y : v.y0; if (v.arrived) { v.x0 = v.x; v.y0 = v.y; }
    }

    // --- every sixteenth sample
    void control() noexcept
    {
        const double dt = kTick / rate_, c = 1.0 - std::exp (-dt / 0.012), q = 1.0 - std::exp (-dt / 0.006); for (size_t i = 0; i < (size_t) numParams; ++i) s_[i] += (float) c * (p_[i] - s_[i]);
        bend_ += q * (bendTo_ - bend_); wheel_ += q * (wheelTo_ - wheel_); push_ += q * (pushTo_ - push_); breath_ += q * (breathTo_ - breath_);
        if (quiet_) return;
        perKey_.glide (q);
        bool any = false; for (auto& v : v_) if (v.on) { look (v, kTick, kTick); any = any || v.on; }
        const float aim = (float) std::pow (10.0, value (pLevel) / 20.0); outStep_ = (aim - out_) / kTick; fxAim_ = (float) spaceNow();
        still_ = any || peak_ > 2.0e-7f ? 0 : still_ + 1; peak_ = 0.0f; if (still_ > (int) (0.12 * rate_ / kTick)) { quiet_ = true; clearRoom(); }
        const Voice* last = nullptr; for (const auto& v : v_) if (v.on && ! v.killed && (last == nullptr || v.age > last->age)) last = &v;
        if (last != nullptr) { x_.store (shownX_, std::memory_order_relaxed); y_.store (shownY_, std::memory_order_relaxed); step_.store ((float) (last->osc[0].list != nullptr ? last->osc[0].step + 1 : 0), std::memory_order_relaxed); for (size_t i = 0; i < 3; ++i) steps_[i].store ((float) (last->osc[i + 1].list != nullptr ? last->osc[i + 1].step + 1 : 0), std::memory_order_relaxed); }
    }

    void look (Voice& v, int samples, int n) noexcept
    {
        const Recipe& r = *v.r; const double dt = samples / rate_; v.since += dt;
        // Loudness: four stages, the second and the last as a share of what is left.
        const double a = r.a * times (value (pAttack)), d = r.d * times (value (pDecay)), rel = std::min (15.0, r.r * times (value (pRelease))), sus = std::clamp (r.s + 0.01 * value (pSustain), 0.0, 1.0);
        if (v.stage == 0) { v.amp += dt / std::max (a, 0.0008); if (v.amp >= 1.0) { v.amp = 1.0; v.stage = 1; } }
        else if (v.stage == 1) v.amp += (sus - v.amp) * (1.0 - std::exp (-4.6 * dt / std::max (d, 0.002)));
        else { v.amp *= std::exp (-6.9 * dt / std::max (rel, 0.004)); if (v.amp < 2.0e-5) { v.on = false; return; } }
        if (v.fstage == 0) { v.filter += dt / std::max (0.001, (double) r.fa); if (v.filter >= 1.0) { v.filter = 1.0; v.fstage = 1; } } else v.filter += ((v.stage == 3 ? 0.0 : (double) r.fs) - v.filter) * (1.0 - std::exp (-4.6 * dt / std::max (0.002, (double) r.fd)));
        if (v.killed) { if (v.kill <= 0.0) { v.on = false; return; } v.kill = std::max (0.0, v.kill - dt / 0.005); }
        // Where the point is: the stick, plus the path, then the wheel towards C and pressure towards B.
        wander (v, dt); const double soft = 1.0 - std::exp (-dt / 0.002); v.sx += soft * (v.x - v.sx); v.sy += soft * (v.y - v.sy); const double depth = 0.01 * value (pDepth), press = std::max (push_, (double) v.squeeze); double x = std::clamp (0.01 * value (pX) + depth * v.sx, -1.0, 1.0), y = std::clamp (0.01 * value (pY) + depth * v.sy, -1.0, 1.0); const bool stick = choice (pWheel) != 1, sings = choice (pWheel) != 0;
        if (stick) { x += wheel_ * (1.0 - x); y += press * (1.0 - y); }
        const double u = std::clamp (x + y, -1.0, 1.0), w = std::clamp (y - x, -1.0, 1.0), up = 0.5 + 0.5 * u, vp = 0.5 + 0.5 * w; const std::array<double, 4> share { (1 - up) * vp, up * vp, up * (1 - vp), (1 - up) * (1 - vp) };
        shownX_ = (float) x; shownY_ = (float) y;
        const double sing = (r.vibrato * std::min (1.0, v.since / 0.7) + (sings ? 0.45 * wheel_ : 0.0)) * std::sin (kTau * (5.1 * v.since + 0.13 * (v.note % 7))), pitch = v.note + bend_ + perKey_.bend (v.note) + sing;
        const bool list = choice (pSeqSync) == 0 ? r.sync : choice (pSeqSync) == 2; const double unit = rate_ * 60.0 / (24.0 * (list ? bpm_ : 105.0)) * 0.01 * value (pSeqTime), fades = 0.01 * value (pSeqFade), wide = 0.01 * value (pWidth);
        for (int i = 0; i < 4; ++i)
        {
            auto& o = v.osc[(size_t) i]; if (samples > 0) o.look (samples, unit, fades, rate_); o.aim ((float) share[(size_t) i], n); for (auto& p : o.play) p.tune (pitch, rate_);
            static constexpr double side[] { -0.8, 0.35, 0.8, -0.35 }; const double at = 0.125 * kTau * (1.0 + wide * side[i]); v.pl[(size_t) i] = (float) (1.4142 * std::cos (at)); v.pr[(size_t) i] = (float) (1.4142 * std::sin (at));
        }
        const double sens = 0.01 * value (pVelocity), note = 36.0 * perKey_.bright (v.note) + r.cutoff + value (pCutoff) + r.track * (v.note - 60) + (r.env + value (pFilterEnv)) * v.filter + 26.0 * sens * (v.hard - 0.8) + 24.0 * breath_ + (sings && ! stick ? 24.0 * press : 0.0);
        v.g = std::tan (0.5 * kTau * std::clamp (hertz (note), 20.0, 0.45 * rate_) / rate_); v.d1 = 1.0 / (1.0 + v.g * (v.g + v.k));
        const double loud = v.amp * v.kill * r.gain * (1.0 - sens + sens * v.hard * v.hard * 1.5) * (1.0 + 0.4 * breath_); v.step = ((float) loud - v.gain) / (float) n;
    }

    void chunk (float* l, float* r, int n) noexcept
    {
        float bl[kTick] {}, br[kTick] {}; const double air = 0.022 * value (pExciter), hg = std::tan (0.5 * kTau * 3200.0 / rate_), hk = hg / (1.0 + hg);
        for (auto& v : v_)
        {
            if (! v.on) continue; float one[kTick], vl[kTick] {}, vr[kTick] {};
            for (size_t i = 0; i < 4; ++i) { std::fill (one, one + n, 0.0f); for (auto& p : v.osc[i].play) p.add (one, n); const float a = v.pl[i], b = v.pr[i]; for (int k = 0; k < n; ++k) { vl[k] += a * one[k]; vr[k] += b * one[k]; } }
            const double g = v.g, k = v.k, d = v.d1; const float g0 = v.gain, gs = v.step;
            for (int side = 0; side < 2; ++side)
            {
                Low4 m = v.low[(size_t) side]; double b = v.bright[(size_t) side]; const float* in = side == 0 ? vl : vr; float* out = side == 0 ? bl : br; float gg = g0;
                for (int i = 0; i < n; ++i)
                {
                    double x = in[i], hp = (x - (g + k) * m.a - m.b) * d, bp = g * hp + m.a, lp = g * bp + m.b; m.a = g * hp + bp; m.b = g * bp + lp; x = lp; hp = (x - (g + k) * m.c - m.d) * d; bp = g * hp + m.c; lp = g * bp + m.d; m.c = g * hp + bp; m.d = g * bp + lp;
                    const double s = (lp - b) * hk, low = b + s; b = low + s; gg += gs; out[i] += gg * (float) (lp + air * (lp - low));
                }
                v.low[(size_t) side] = m; v.bright[(size_t) side] = b;
            }
            v.gain += gs * (float) n;
        }
        space (bl, br, n);
        for (int i = 0; i < n; ++i) { out_ += outStep_; const float a = 1.7f * out_ * bl[i], b = 1.7f * out_ * br[i]; peak_ = std::max ({ peak_, std::abs (a), std::abs (b) }); l[i] += a; r[i] += b; }
    }

    // The effects at the end, kept small: an ensemble of two moving taps, and a room of four lines.
    void space (float* l, float* r, int n) noexcept
    {
        const int size = (int) late_[0].size(); const double slow = 0.43 / rate_;
        for (int i = 0; i < n; ++i)
        {
            fxGain_ += 0.0005f * (fxAim_ - fxGain_); if ((at_ & 7) == 0) { sway_ += 8.0 * slow; if (sway_ >= 1.0) sway_ -= 1.0; const double s = std::sin (kTau * sway_), c = std::cos (kTau * sway_); tapL_ = (0.0125 + 0.0021 * s) * rate_; tapR_ = (0.0152 + 0.0021 * c) * rate_; if (at_ == 0 || moveL_ == 0.0) { moveL_ = tapL_; moveR_ = tapR_; } }
            ++at_; moveL_ += 0.03 * (tapL_ - moveL_); moveR_ += 0.03 * (tapR_ - moveR_); const float dl = l[i], dr = r[i]; late_[0][(size_t) w_] = dl; late_[1][(size_t) w_] = dr;
            const auto tap = [&] (const std::vector<float>& d, double t) { double p = w_ - t; if (p < 0.0) p += size; const int a = (int) p; const float f = (float) (p - a); const float u = d[(size_t) a], v = d[(size_t) (a + 1 < size ? a + 1 : 0)]; return u + f * (v - u); };
            const float cl = tap (late_[0], moveL_), cr = tap (late_[1], moveR_); if (++w_ >= size) w_ = 0;
            float x[4]; for (size_t k = 0; k < 4; ++k) { x[k] = room_[k][(size_t) rw_[k]]; damp_[k] += 0.42f * (x[k] - damp_[k]); x[k] = damp_[k]; } const float h = 0.5f * (x[0] + x[1] + x[2] + x[3]), inL = 0.35f * (dl + cl), inR = 0.35f * (dr + cr);
            for (size_t k = 0; k < 4; ++k) { room_[k][(size_t) rw_[k]] = 0.86f * (h - x[k]) + (k % 2 == 0 ? inL : inR) + 1.0e-20f; if (++rw_[k] >= (int) room_[k].size()) rw_[k] = 0; }
            const float m = fxGain_; l[i] = dl * (1.0f - 0.3f * m) + m * (0.75f * cl + 0.8f * (x[0] - x[3])); r[i] = dr * (1.0f - 0.3f * m) + m * (0.75f * cr + 0.8f * (x[1] - x[2]));
        }
    }
    void clearRoom() noexcept { for (auto& d : late_) std::fill (d.begin(), d.end(), 0.0f); for (auto& d : room_) std::fill (d.begin(), d.end(), 0.0f); damp_ = {}; w_ = 0; rw_ = {}; at_ = 0; moveL_ = moveR_ = 0.0; peak_ = 0.0f; out_ = (float) std::pow (10.0, value (pLevel) / 20.0); outStep_ = 0.0f; }

    double rate_ = 48000.0, bpm_ = 120.0; std::array<float, (size_t) numParams> p_ {}, s_ {}; std::array<Voice, (size_t) kBodies> v_; int left_ = 0; long long age_ = 0;
    double bend_ = 0, bendTo_ = 0, wheel_ = 0, wheelTo_ = 0, push_ = 0, pushTo_ = 0, breath_ = 0, breathTo_ = 0; bool pedal_ = false, quiet_ = true; int still_ = 0; float peak_ = 0.0f, out_ = 1.0f, outStep_ = 0.0f, shownX_ = 0.0f, shownY_ = 0.0f;
    std::array<std::vector<float>, 2> late_; std::array<std::vector<float>, 4> room_; std::array<float, 4> damp_ {}; std::array<int, 4> rw_ {}; int w_ = 0; long long at_ = 0; double sway_ = 0, tapL_ = 0, tapR_ = 0, moveL_ = 0, moveR_ = 0; float fxGain_ = 0.0f, fxAim_ = 0.0f;
    std::atomic<float> x_ { 0.0f }, y_ { 0.0f }, step_ { 0.0f }; std::array<std::atomic<float>, 3> steps_ {};
    file::Swap<OwnSet> swap_; std::unique_ptr<OwnSet> own_, leaving_; std::shared_ptr<const OwnFiles> files_; WaveLists lists_; std::string remarks_;      // the last three on the control thread
};

ParamSpec dial (const char* id, const char* name, Unit u, float lo, float hi, float def, float skew = 1.0f) { ParamSpec p; p.id = id; p.name = name; p.unit = u; p.min = lo; p.max = hi; p.def = def; p.skew = skew; return p; }
ParamSpec pick (const char* id, const char* name, std::vector<std::string> c, int def = 0) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.min = 0.0f; p.max = (float) (c.size() - 1); p.def = (float) def; p.choices = std::move (c); return p; }
} // namespace

WaveList builtInList (int i)
{
    WaveList w; if (i < 0 || i >= kNumSequences) return w; const auto& s = sequences()[(size_t) i]; w.from = s.loopFrom; w.to = s.loopTo; w.turns = s.turns; for (const auto& p : s.steps) w.steps.push_back ({ p.wave, p.semi, p.cents, p.level, p.dur, p.fade }); return w;
}
int wavesOfVectorPath() { return numWaves; }

void addVectorPath (mr::Registry& registry)
{
    EffectInfo i; i.id = "synth.vector-path"; i.name = "Vector Path"; i.category = "Instrument"; i.reference = "Korg Wavestation"; i.method = Method::behavioural; i.instrument = true;
    i.note = "Four sources mixed by a point that walks through a square, and lists of waves that hand over to each other, each on its own clock. All waves are computed for this block and none is the original's; the slope of the filter and the step units follow published descriptions, the two effect processors are reduced to one ensemble and room.";
    std::vector<std::string> sounds, sources { "From the sound" }; for (const auto& r : kRecipes) sounds.push_back (r.name); for (const auto* w : kWaveNames) sources.push_back (w); for (const auto& s : sequences()) sources.push_back (std::string ("List: ") + s.name);
    const auto pc = Unit::percent;
    i.params = {
        pick ("sound", "Sound", sounds), dial ("x", "Joystick A - C", pc, -100, 100, 0), dial ("y", "Joystick D - B", pc, -100, 100, 0),
        pick ("path", "Path", { "From the sound", "Stand still", "My points", "Round", "Zigzag", "Fall from B to D" }), dial ("depth", "Path depth", pc, 0, 100, 100), dial ("path-time", "Path time", Unit::ratio, 0.1f, 10, 1, 0.3f),
        pick ("loop", "Path loop", { "From the path", "Off", "0 to 3", "1 to 3", "2 to 3", "0 to 3 and back", "1 to 3 and back", "2 to 3 and back" }), pick ("path-sync", "Path clock", { "From the sound", "Free", "Tempo" }),
        dial ("p0x", "Point 0 A - C", pc, -100, 100, -100), dial ("p0y", "Point 0 D - B", pc, -100, 100, 0), dial ("p1x", "Point 1 A - C", pc, -100, 100, 0), dial ("p1y", "Point 1 D - B", pc, -100, 100, 100), dial ("p1t", "Time to 1", Unit::seconds, 0.01f, 20, 0.5f, 0.3f),
        dial ("p2x", "Point 2 A - C", pc, -100, 100, 100), dial ("p2y", "Point 2 D - B", pc, -100, 100, 0), dial ("p2t", "Time to 2", Unit::seconds, 0.01f, 20, 0.5f, 0.3f), dial ("p3x", "Point 3 A - C", pc, -100, 100, 0), dial ("p3y", "Point 3 D - B", pc, -100, 100, -100), dial ("p3t", "Time to 3", Unit::seconds, 0.01f, 20, 0.5f, 0.3f),
        pick ("osc-a", "Source A", sources), pick ("osc-b", "Source B", sources), pick ("osc-c", "Source C", sources), pick ("osc-d", "Source D", sources),
        dial ("step-time", "Step duration", pc, 1, 200, 100), dial ("step-fade", "Step crossfade", pc, 0, 200, 100), pick ("step-sync", "Step clock", { "From the sound", "Free", "Tempo" }), dial ("step-start", "Start step by touch", pc, 0, 100, 0),
        dial ("cutoff", "Cutoff", Unit::semitones, -60, 36, 0), dial ("exciter", "Exciter", pc, 0, 99, 0), dial ("filter-env", "Filter envelope", Unit::semitones, -48, 48, 0),
        dial ("attack", "Attack", pc, -100, 100, 0), dial ("decay", "Decay", pc, -100, 100, 0), dial ("sustain", "Sustain", pc, -100, 100, 0), dial ("release", "Release", pc, -100, 100, 0),
        pick ("wheel", "Wheel and pressure", { "Move the joystick", "Vibrato and brightness", "Both" }), dial ("velocity", "Velocity", pc, 0, 100, 60), dial ("space", "Ensemble and room", pc, -100, 100, 0), dial ("width", "Width", pc, 0, 100, 50), dial ("level", "Level", Unit::decibel, -24, 12, 0) };
    std::vector<std::string> mine { "Off" }; for (int k = 1; k <= kOwnWaves; ++k) mine.push_back ("File " + std::to_string (k)); for (int k = 1; k <= kOwnLists; ++k) mine.push_back ("My list " + std::to_string (k));
    for (const char* c : { "a", "b", "c", "d" }) i.params.push_back (pick ((std::string ("own-") + c).c_str(), (std::string ("Own source ") + (char) (c[0] - 32)).c_str(), mine));
    registry.add ({ i, [] { return std::make_unique<VectorPath>(); } });
}
} // namespace mr::synth
