#pragma once
// What every block of the family has to do, whatever it sounds like.

#include "FuzzTestTools.h"
#include "bench/Signals.h"

namespace fuzztest
{
inline std::vector<float> noise (size_t n, double peak, uint32_t seed = 7)
{
    std::vector<float> v (n);
    uint32_t s = seed;
    for (auto& x : v) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; x = (float) (peak * ((double) s / 2147483648.0 - 1.0)); }
    return v;
}
inline double peak (const std::vector<float>& v, size_t from = 0) { double p = 0.0; for (size_t i = from; i < v.size(); ++i) p = std::max (p, (double) std::abs (v[i])); return p; }

// Strongest folded harmonic of a 1 kHz tone at -20 dBFS against the strongest partial. An
// octave fuzz has hardly any fundamental, so that would be no measure.
inline double folding (Unit& u)
{
    constexpr int n = 32768, bin = 683;
    std::vector<float> in ((size_t) (2 * n));
    for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.1 * std::sin (2.0 * kPi * (double) ((long long) bin * (long long) i % n) / n));
    const auto y = u.defaults().play (in);
    std::vector<Complex> d ((size_t) n);
    for (size_t i = 0; i < d.size(); ++i) d[i] = y[i + (size_t) n];
    mr::bench::Fft::of (n).forward (d);
    double strongest = 0.0, folded = 0.0;
    for (int k = 1; k * bin < n / 2; ++k) strongest = std::max (strongest, std::abs (d[(size_t) (k * bin)]));
    for (int k = n / 2 / bin + 1; k < 800; ++k)
    {
        int at = (int) ((long long) k * bin % n);
        if (at > n / 2) at = n - at;
        if (at < 12 || at > n / 2 - 200 || at % bin < 12 || at % bin > bin - 12) continue;
        // An alias stands alone. What a sweep or a settling capacitor puts around a real
        // harmonic is as strong in the bins beside it.
        double beside = 0.0;
        for (int j = 2; j <= 9; ++j) beside = std::max ({ beside, std::abs (d[(size_t) (at - j)]), std::abs (d[(size_t) (at + j)]) });
        if (const double line = std::abs (d[(size_t) at]); line > 3.0 * beside) folded = std::max (folded, line);
    }
    return db (folded / strongest);
}

// Level of a held 220 Hz, as far as one can hear it: at 96 and 192 kHz a fuzz also puts out
// partials that 48 kHz cannot hold, and those are taken away first, eight poles at 20 kHz.
inline double audible (Unit& u, double fs)
{
    const auto from = (size_t) (0.3 * fs), n = (size_t) std::lround (0.2 * fs);
    std::vector<float> in (from + n);
    for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.3 * std::sin (2.0 * kPi * 220.0 * (double) i / fs) / mr::kFullScaleVolts);
    const auto out = u.play (in);
    std::vector<double> y (out.begin(), out.end());
    if (fs > 50000.0) for (double angle : { 11.25, 33.75, 56.25, 78.75 }) { mr::dsp::Biquad f; f.lowpass (fs, 20000.0, 0.5 / std::cos (angle * kPi / 180.0)); f.reset(); for (auto& v : y) v = f.process (v); }
    double mean = 0.0, sum = 0.0;
    for (size_t i = from; i < y.size(); ++i) mean += y[i] / (double) n;
    for (size_t i = from; i < y.size(); ++i) sum += (y[i] - mean) * (y[i] - mean) / (double) n;
    return std::sqrt (sum);
}

inline void contract (const std::string& id, double foldingLimit = -80.0)
{
    title (id);
    Unit u (id);
    u.defaults();
    const auto hiss = noise (24000, 0.5);
    const auto first = u.play (hiss);
    u.fx().reset();
    const auto second = u.play (hiss);
    double most = 0.0;
    for (size_t i = 0; i < first.size(); ++i) most = std::max (most, (double) std::abs (first[i] - second[i]));
    between ("reset() leaves no memory: difference of two runs", most, 0, 1.0e-6);
    between ("full-band noise at -6 dBFS stays bounded, peak", peak (first), 0.001, 8);

    // Left and right are separate channels, and one of them alone gives the same as both.
    u.fx().reset();
    auto l = hiss; std::vector<float> r (hiss.size(), 0.0f);
    u.run (l, r);
    most = 0.0;
    for (size_t i = 0; i < l.size(); ++i) most = std::max (most, (double) std::abs (l[i] - first[i]));
    between ("signal on the left only: left side against mono", most, 0, 1.0e-6);
    between ("  and the silent right side, peak", peak (r), 0, 2.0e-3);

    // Block sizes make no difference.
    u.fx().reset();
    auto a = hiss, b = hiss;
    u.run (a, b, 7);
    most = 0.0;
    for (size_t i = 0; i < a.size(); ++i) most = std::max (most, (double) std::abs (a[i] - first[i]));
    between ("blocks of 7 against blocks of 64", most, 0, 1.0e-6);

    u.defaults(); u.play (hiss);
    const auto tail = u.play (std::vector<float> (96000 + 4800, 0.0f));
    between ("two seconds after the sound, peak", peak (tail, 96000), 0, 3.0e-3);

    const double here = audible (u.defaults(), 48000.0);
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        Unit other (id, fs);
        near ("level at " + std::to_string ((int) fs) + " Hz against 48 kHz, dB", db (audible (other.defaults(), fs) / here), 0, 0.3);
    }
    between ("strongest folded harmonic of 1 kHz against the strongest partial, dB", folding (u), -200, foldingLimit);

    // Loud noise while someone turns every control at random.
    uint32_t s = 99;
    const auto random = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) s / 4294967296.0; };
    u.defaults();
    double loudest = 0.0;
    for (int k = 0; k < 90; ++k)
    {
        const auto& p = u.info().params[(size_t) (random() * (double) u.info().params.size())];
        double v = random() < 0.4 ? (random() < 0.5 ? p.min : p.max) : p.min + random() * (p.max - p.min);
        if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) v = std::round (v);
        u.turn (p.id.c_str(), v);
        loudest = std::max (loudest, peak (u.play (noise (480, 0.7, (uint32_t) k + 1))));
    }
    // 24 dB of trim and 12 of each equaliser band belong to it.
    between ("random controls under loud noise, peak", loudest, 0, 100);
    between ("solver failures", (double) u.failures(), 0, 0);
}
} // namespace fuzztest
