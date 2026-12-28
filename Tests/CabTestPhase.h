#pragma once
// Second calculation, part two: turns any magnitude into a response in time, with its
// minimum phase and with whatever arrives later. For what CabTestTheory.h does not have:
// microphones without a cabinet, the tone correction of stored voices.
#include "CabTestTheory.h"

namespace cabtest
{
// Radix 2, in place, after a bit reversal. The inverse is not scaled.
inline void fourier (std::vector<Complex>& x, bool inverse)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (x[i], x[j]);
    }
    for (size_t half = 1; half < n; half *= 2)
        for (size_t k = 0; k < half; ++k)
        {
            const Complex turn = std::polar (1.0, (inverse ? 1.0 : -1.0) * kPi * (double) k / (double) half);
            for (size_t i = k; i < n; i += 2 * half) { const Complex t = turn * x[i + half]; x[i + half] = x[i] - t; x[i] += t; }
        }
}

// On a circle of `n` samples; the blocks use 8192 at 48 kHz, and a longer one changes the phase
// near a low resonance by a degree or two. `magnitude` (Hz) gets its minimum phase and is multiplied by `rest` (Hz).
template <typename Magnitude, typename Rest>
std::vector<double> circleOf (Magnitude&& magnitude, Rest&& rest, double fs = 48000.0, int n = 8192)
{
    const size_t size = (size_t) n, half = size / 2;
    std::vector<Complex> x (size), h (size);
    const auto hertz = [&] (size_t i) { return std::max ((double) i, 0.35) * fs / n; };
    for (size_t i = 0; i <= half; ++i) x[i] = x[(size - i) % size] = std::log (std::max ((double) magnitude (hertz (i)), 1.0e-9)) / n;
    fourier (x, true);
    for (size_t i = 1; i < half; ++i) { x[i] *= 2.0; x[size - i] = 0.0; } // what lies before time zero moves behind it
    fourier (x, false);
    for (size_t i = 0; i <= half; ++i) h[i] = std::exp (x[i]) * Complex (rest (hertz (i))) / (double) n;
    h[0] = h[0].real(); h[half] = h[half].real();
    for (size_t i = 1; i < half; ++i) h[size - i] = std::conj (h[i]);
    fourier (h, true);
    std::vector<double> out (size);
    for (size_t i = 0; i < size; ++i) out[i] = h[i].real();
    return out;
}

inline double levelOf (const std::vector<double>& h, double fs = 48000.0)
{
    return pinkLevel ([&] (double f)
    {
        const Complex step = std::polar (1.0, -2.0 * kPi * f / fs);
        Complex sum = 0.0, turn = 1.0;
        for (double x : h) { sum += x * turn; turn *= step; }
        return std::abs (sum);
    });
}

// Step 14 and step 13 of the specification: 2048 samples, half a cosine over the last quarter, one loudness.
inline std::vector<double> finished (std::vector<double> h)
{
    h.resize (2048);
    for (size_t i = 1536; i < 2048; ++i) h[i] *= 0.5 + 0.5 * std::cos (kPi * ((double) i - 1536.0) / 512.0);
    const double l = levelOf (h);
    for (auto& x : h) x /= l;
    return h;
}

// Energy of the difference against the energy of `want`, dB.
template <typename A, typename B> double apart (const A& got, const B& want)
{
    double off = 0.0, all = 0.0;
    for (size_t i = 0; i < want.size(); ++i) { off += std::pow ((double) got[i] - (double) want[i], 2); all += (double) want[i] * want[i]; }
    return 10.0 * std::log10 (std::max (off, 1.0e-300) / all);
}

inline Signal toSignal (const std::vector<double>& h) { Signal s; for (double x : h) s.push_back ((float) x); return s; }
} // namespace cabtest
