#pragma once
// Which key a recording was made with. The best match of the recording with itself in up to 24 places; the middle one of the
// answers counts, and only when most of them agree. For every instrument that takes a file of the player's.
#include "Instrument.h"

namespace mr::synth
{
struct FoundKey { double key = 60.0, period = 0.0; };       // period in samples of what was given; 0: no pitch was found

// x: one side, at 24 kHz or less, which is enough for the pitch and quicker.
inline FoundKey findKey (const std::vector<float>& x, double rate)
{
    const FoundKey none;
    const int n = (int) x.size(), longest = std::min ((int) (rate / 27.0), n / 3), window = std::min ((int) (0.09 * rate), n - longest - 1); if (longest < 16 || window < 64) return none;
    const int places = std::min (96, 1 + (n - window - longest) / std::max (1, window / 4)); std::vector<double> power ((size_t) places); std::vector<int> where ((size_t) places); double top = 0.0;
    for (int k = 0; k < places; ++k) { where[(size_t) k] = places > 1 ? (int) ((double) (n - window - longest - 1) * k / (places - 1)) : 0; double s = 0.0; for (int i = 0; i < window; ++i) { const double v = x[(size_t) (where[(size_t) k] + i)]; s += v * v; } power[(size_t) k] = s; top = std::max (top, s); }
    if (top <= 0.0) return none;
    std::vector<int> loud; for (int k = 0; k < places; ++k) if (power[(size_t) k] > 0.03 * top) loud.push_back (k);
    std::vector<double> found; const int step = std::max (1, (int) loud.size() / 24); int asked = 0;
    for (size_t k = 0; k < loud.size(); k += (size_t) step)
    {
        ++asked; const float* a = x.data() + where[(size_t) loud[k]]; std::vector<double> c ((size_t) longest + 1, 0.0); double e = 0.0, e0 = 0.0; for (int i = 0; i < window; ++i) e0 += (double) a[i] * a[i]; e = e0;
        for (int lag = 0; lag <= longest; ++lag) { double s = 0.0; for (int i = 0; i < window; ++i) s += (double) a[i] * a[i + lag]; c[(size_t) lag] = 2.0 * s / (e0 + e + 1.0e-20); e += (double) a[window + lag] * a[window + lag] - (double) a[lag] * a[lag]; }
        int from = 1; while (from < longest && c[(size_t) from] > 0.0) ++from;
        double best = 0.0; for (int i = from; i < longest; ++i) best = std::max (best, c[(size_t) i]); if (best < 0.6) continue;
        const auto peakAt = [&] (int i) { const double p = c[(size_t) i - 1], q = c[(size_t) i], r = c[(size_t) i + 1], d = p - 2.0 * q + r; return i + (std::abs (d) > 1.0e-12 ? 0.5 * (p - r) / d : 0.0); };
        double lag = 0.0; for (int i = std::max (from, 2); i < longest; ++i) if (c[(size_t) i] >= 0.9 * best && c[(size_t) i] >= c[(size_t) i - 1] && c[(size_t) i] >= c[(size_t) i + 1]) { lag = peakAt (i); break; }
        if (lag <= 0.0) continue;
        for (int m = 2; m * lag < longest - 3; ++m)     // the same place several periods on says it more exactly
        {
            int i = (int) std::lround (m * lag); for (int g = 0; g < 3; ++g) { if (c[(size_t) i + 1] > c[(size_t) i]) ++i; else if (c[(size_t) i - 1] > c[(size_t) i]) --i; } i = std::clamp (i, 2, longest - 1);
            if (c[(size_t) i] < 0.8 * best || c[(size_t) i] < c[(size_t) i - 1] || c[(size_t) i] < c[(size_t) i + 1]) break; lag = peakAt (i) / m;
        }
        found.push_back (69.0 + 12.0 * std::log2 (rate / lag / 440.0));
    }
    if (found.empty() || 2 * (int) found.size() < asked) return none;
    std::sort (found.begin(), found.end()); const double middle = found[found.size() / 2]; int near = 0; for (const double v : found) near += std::abs (v - middle) < 0.6 ? 1 : 0;
    if (2 * near < (int) found.size() + 1) return none;
    // Over more and more periods, as long as the sound stays like itself: loops many periods long need it that exact.
    double lag = rate / hertz (middle); int place = loud.front(); for (const int k : loud) if (power[(size_t) k] > power[(size_t) place]) place = k; const float* a = x.data() + where[(size_t) place]; const int room = n - where[(size_t) place] - window - 4;
    for (double many = 8.0; many * lag < std::min ((double) room, 0.6 * rate); many *= 2.0)
    {
        const int i = (int) std::lround (many * lag); std::array<double, 7> c {}; int best = 0;
        for (int g = 0; g < 7; ++g) { double s = 0.0, p = 0.0, q = 0.0; for (int k = 0; k < window; ++k) { const double u = a[k], v = a[k + i + g - 3]; s += u * v; p += u * u; q += v * v; } c[(size_t) g] = s / std::sqrt (p * q + 1.0e-20); if (c[(size_t) g] > c[(size_t) best]) best = g; }
        if (best == 0 || best == 6 || c[(size_t) best] < 0.9) break;
        const double p = c[(size_t) best - 1], q = c[(size_t) best], r = c[(size_t) best + 1], d = p - 2.0 * q + r; lag = (i + best - 3 + (std::abs (d) > 1.0e-12 ? 0.5 * (p - r) / d : 0.0)) / many;
    }
    return { 69.0 + 12.0 * std::log2 (rate / lag / 440.0), lag };
}
} // namespace mr::synth
