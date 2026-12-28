#pragma once
// For the tests only, no block uses this: a voice made by calculation, because the
// project has no recording of one.
//
// Vowels are glottal pulses with jitter, shimmer and vibrato through five
// resonators; consonants and breath are filtered noise; a plosive is a damped sine.
// Formants of men after Peterson and Barney (1952). It has no consonant-to-vowel
// glides and no room, and it is no proof of how a real voice will sound.

#include "../../core/Dsp.h"

#include <functional>
#include <string>

namespace mr::testvoice
{
using Sound = std::vector<double>;
using dsp::kPi;

inline double rms (const Sound& x, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, x.size());
    double sum = 0.0;
    for (size_t i = from; i < to; ++i) sum += x[i] * x[i];
    return to > from ? std::sqrt (sum / (double) (to - from)) : 0.0;
}
inline Sound scaled (Sound x, double factor) { for (double& v : x) v *= factor; return x; }
inline Sound atLevel (Sound x, double db)    { const double r = rms (x); return scaled (std::move (x), r > 0.0 ? dsp::dbToGain (db) / r : 0.0); }
inline Sound silence (double fs, double seconds) { return Sound ((size_t) std::lround (fs * seconds), 0.0); }

inline Sound join (std::initializer_list<Sound> parts)
{
    Sound all;
    for (const auto& p : parts) all.insert (all.end(), p.begin(), p.end());
    return all;
}
inline void mix (Sound& into, const Sound& x, size_t at = 0) { for (size_t i = 0; i < x.size() && at + i < into.size(); ++i) into[at + i] += x[i]; }
inline Sound faded (Sound x, double fs, double ms)
{
    const auto n = std::min ((size_t) (0.001 * ms * fs), x.size());
    for (size_t i = 0; i < n; ++i) { const double g = (double) i / (double) n; x[i] *= g; x[x.size() - 1 - i] *= g; }
    return x;
}
inline Sound whiteNoise (size_t n, uint32_t seed) { dsp::Noise r (seed); Sound x (n); for (double& v : x) v = r.next(); return x; }
inline void filter (Sound& x, dsp::Biquad q) { q.reset(); for (double& v : x) v = q.process (v); }

// --- vowels -----------------------------------------------------------------------
struct Vowel
{
    std::string name = "a";                     // a, e, i, o ("aw") or u
    double hz = 130.0;
    std::function<double (double)> melody;      // Hz over seconds, instead of `hz`
    double vibratoCents = 0.0, vibratoHz = 5.5;
    double jitter = 0.004, shimmer = 0.03;      // of a period, of the height
    double tract = 1.0;                         // 1.17 for a woman: shorter throat, higher formants
    double level = -18.0;                       // dBFS rms
    uint32_t seed = 77;
    std::vector<double>* pulses = nullptr;      // receives the start of every period, in samples
};

inline std::array<double, 5> formants (const std::string& name)
{
    if (name == "i") return { 270.0, 2290.0, 3010.0, 3300.0, 3750.0 };
    if (name == "u") return { 300.0, 870.0, 2240.0, 3300.0, 3750.0 };
    if (name == "e") return { 530.0, 1840.0, 2480.0, 3300.0, 3750.0 };
    if (name == "o") return { 570.0, 840.0, 2410.0, 3300.0, 3750.0 };
    return { 730.0, 1090.0, 2440.0, 3300.0, 3750.0 };
}
inline const std::array<std::string, 5>& vowelNames() { static const std::array<std::string, 5> names { "a", "e", "i", "o", "u" }; return names; }

// Derivative of the flow through the glottis: open for 60 % of a period.
inline Sound glottis (double fs, double seconds, const Vowel& v)
{
    constexpr int over = 4, reach = 48;
    const double rate = fs * over;
    const auto n = (size_t) (seconds * rate);
    Sound x (n);
    dsp::Noise random (v.seed);
    double phase = 0.0, length = 1.0, height = 1.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate, f = v.melody ? v.melody (t) : v.hz;
        phase += f * std::exp2 (v.vibratoCents * std::sin (2.0 * kPi * v.vibratoHz * t) / 1200.0) * length / rate;
        if (phase >= 1.0)
        {
            phase -= 1.0;
            length = 1.0 + v.jitter * random.next(); height = 1.0 + v.shimmer * random.next();
            if (v.pulses != nullptr) v.pulses->push_back ((double) i / over);
        }
        const double u = phase / 0.6;
        x[i] = u < 1.0 ? height * (2.0 * u - 3.0 * u * u) : 0.0;
    }
    // Down to fs through a windowed sinc.
    std::array<double, 2 * reach + 1> h;
    double sum = 0.0;
    for (int k = -reach; k <= reach; ++k)
    {
        const double c = 0.9 / over, s = (k == 0 ? c : std::sin (kPi * c * k) / (kPi * k)) * (0.5 + 0.5 * std::cos (kPi * k / (reach + 1)));
        h[(size_t) (k + reach)] = s; sum += s;
    }
    Sound y (n / over);
    for (size_t i = 0; i < y.size(); ++i)
    {
        double a = 0.0;
        for (int k = -reach; k <= reach; ++k)
        {
            const long long j = (long long) i * over + k;
            if (j >= 0 && j < (long long) n) a += h[(size_t) (k + reach)] * x[(size_t) j];
        }
        y[i] = a / sum;
    }
    return y;
}

inline Sound vowel (double fs, double seconds, const Vowel& v)
{
    constexpr double widths[5] { 60.0, 90.0, 150.0, 200.0, 200.0 };
    Sound x = glottis (fs, seconds, v);
    const auto places = formants (v.name);
    for (size_t k = 0; k < places.size(); ++k)
    {
        const double r = std::exp (-kPi * widths[k] * v.tract / fs), c = 2.0 * r * std::cos (2.0 * kPi * places[k] * v.tract / fs), d = -r * r;
        double y1 = 0.0, y2 = 0.0;
        for (double& s : x) { const double y = (1.0 - c - d) * s + c * y1 + d * y2; y2 = y1; y1 = y; s = y; }
    }
    return atLevel (std::move (x), v.level);
}

// --- noise -------------------------------------------------------------------------
inline Sound sibilant (double fs, double seconds, bool sharp, double level, uint32_t seed = 5) // sharp: /s/, else /sh/
{
    Sound x = whiteNoise ((size_t) (seconds * fs), seed);
    dsp::Biquad q;
    q.highpass (fs, sharp ? 4500.0 : 2300.0, 0.7); filter (x, q); filter (x, q);
    q.peak (fs, sharp ? 7300.0 : 3800.0, 1.5, 8.0); filter (x, q);
    q.lowpass (fs, sharp ? 11000.0 : 7000.0, 0.7); filter (x, q);
    return atLevel (std::move (x), level);
}
inline Sound breath (double fs, double seconds, double level, uint32_t seed = 9)
{
    Sound x = whiteNoise ((size_t) (seconds * fs), seed);
    dsp::Biquad q;
    q.highpass (fs, 700.0, 0.5); filter (x, q);
    q.peak (fs, 1800.0, 1.0, 6.0); filter (x, q);
    q.lowpass (fs, 4500.0, 0.5); filter (x, q);
    x = atLevel (std::move (x), level);
    for (size_t i = 0; i < x.size(); ++i) x[i] *= std::sin (kPi * (double) i / (double) x.size());
    return x;
}
// The air of a P or B on the membrane. `peak` in dBFS.
inline Sound plosive (double fs, double seconds, double hz, double decayMs, double peak = -6.0)
{
    Sound x = silence (fs, seconds);
    double top = 0.0;
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / fs; x[i] = std::sin (2.0 * kPi * hz * t) * std::exp (-1000.0 * t / decayMs); top = std::max (top, std::abs (x[i])); }
    return scaled (std::move (x), dsp::dbToGain (peak) / top);
}

// --- a string, for guitar and bass ------------------------------------------------------
inline Sound string (double fs, double seconds, double hz, double level, double pick = 0.18)
{
    Sound x = silence (fs, seconds);
    for (int k = 1; k < 64; ++k)
    {
        const double f = hz * k * std::sqrt (1.0 + 4.0e-5 * k * k);
        if (f > 9000.0) break;
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w), fall = std::exp (-(0.9 + 0.0022 * f) / fs);
        double a = 0.0, b = std::sin (kPi * k * pick) / std::pow (k, 1.1);
        for (double& v : x) { v += a; const double n = (a * c + b * s) * fall; b = (b * c - a * s) * fall; a = n; }
    }
    return atLevel (std::move (x), level);
}
} // namespace mr::testvoice
