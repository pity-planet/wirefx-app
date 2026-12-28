#pragma once
// Test signals and spectra for the bench. Everything is deterministic.

#include "../../Source/dsp/core/Dsp.h"

#include <complex>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>

namespace mr::bench
{
using dsp::kPi;
using Complex = std::complex<double>;

struct Stereo
{
    std::vector<float> l, r;
    Stereo() = default;
    explicit Stereo (int n) : l ((size_t) n, 0.0f), r ((size_t) n, 0.0f) {}
    int size() const noexcept { return (int) l.size(); }
};

inline double power (const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, x.size());
    if (to <= from) return 0.0;
    double sum = 0.0;
    for (size_t i = from; i < to; ++i) sum += (double) x[i] * x[i];
    return sum / (double) (to - from);
}
// Never minus infinity: -200 dB stands for "nothing at all".
inline double powerDb (double p) { return p > 1.0e-20 ? 10.0 * std::log10 (p) : -200.0; }
inline double loudestSideDb (const Stereo& s) { return powerDb (std::max (power (s.l), power (s.r))); }

// Radix-2 transform, in place, length a power of two.
class Fft
{
public:
    explicit Fft (int size) : n_ ((size_t) size), twiddle_ (n_ / 2), swap_ (n_)
    {
        for (size_t i = 0; i < n_ / 2; ++i) twiddle_[i] = std::polar (1.0, -2.0 * kPi * (double) i / (double) n_);
        for (size_t i = 1, j = 0; i < n_; ++i)
        {
            size_t bit = n_ >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            swap_[i] = j;
        }
    }
    void forward (std::vector<Complex>& d) const { run (d, false); }
    void inverse (std::vector<Complex>& d) const { run (d, true); for (auto& v : d) v /= (double) n_; }

    // One table per length, shared by all threads.
    static const Fft& of (int size)
    {
        static std::mutex mutex;
        static std::map<int, std::unique_ptr<Fft>> all;
        const std::lock_guard<std::mutex> lock (mutex);
        auto& f = all[size];
        if (! f) f = std::make_unique<Fft> (size);
        return *f;
    }

private:
    void run (std::vector<Complex>& d, bool inverse) const
    {
        for (size_t i = 1; i < n_; ++i) if (i < swap_[i]) std::swap (d[i], d[swap_[i]]);
        for (size_t len = 2; len <= n_; len <<= 1)
        {
            const size_t half = len / 2, step = n_ / len;
            for (size_t i = 0; i < n_; i += len)
                for (size_t k = 0; k < half; ++k)
                {
                    const Complex w = inverse ? std::conj (twiddle_[k * step]) : twiddle_[k * step];
                    const Complex a = d[i + k], b = d[i + k + half];
                    const Complex t (b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                    d[i + k] = a + t; d[i + k + half] = a - t;
                }
        }
    }
    size_t n_;
    std::vector<Complex> twiddle_;
    std::vector<size_t> swap_;
};

struct Spectra { std::vector<Complex> l, r; }; // bins 0 .. n / 2

// Both sides with one transform. `n` samples from `offset`; past the end counts as silence.
inline Spectra spectra (const Stereo& s, int offset, int n, const std::vector<double>* window = nullptr)
{
    std::vector<Complex> d ((size_t) n);
    const int count = std::min (n, s.size() - offset);
    for (int i = 0; i < count; ++i)
    {
        const double w = window != nullptr ? (*window)[(size_t) i] : 1.0;
        d[(size_t) i] = { s.l[(size_t) (offset + i)] * w, s.r[(size_t) (offset + i)] * w };
    }
    Fft::of (n).forward (d);
    Spectra out;
    out.l.resize ((size_t) n / 2 + 1); out.r.resize ((size_t) n / 2 + 1);
    for (size_t k = 0; k <= (size_t) n / 2; ++k)
    {
        const Complex a = d[k], b = std::conj (d[((size_t) n - k) % (size_t) n]);
        out.l[k] = 0.5 * (a + b);
        out.r[k] = Complex (0.0, -0.5) * (a - b);
    }
    return out;
}

// --- guitar -------------------------------------------------------------------
// A plucked string as a sum of decaying partials: the upper ones die first and are
// slightly sharp, and the plucking point leaves some of them out. A hand stops the
// string at `until`.
inline void addPluck (std::vector<double>& out, double fs, double at, double until, double hz, double level, double pickPosition)
{
    const auto start = (size_t) std::lround (at * fs), stop = (size_t) std::lround (until * fs);
    const double damping = std::exp (-1.0 / (0.006 * fs));
    for (int k = 1; k < 64; ++k)
    {
        const double f = hz * k * std::sqrt (1.0 + 4.0e-5 * k * k);
        if (f > 9000.0) break;
        double amp = level * std::sin (kPi * k * pickPosition) / std::pow (k, 1.1);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w), fall = std::exp (-(0.9 + 0.0022 * f) / fs);
        double x = 0.0, y = amp; // x is a sine that starts at zero
        for (size_t i = start; i < out.size(); ++i)
        {
            out[i] += x;
            const double g = i < stop ? fall : damping;
            const double nx = (x * c + y * s) * g; y = (y * c - x * s) * g; x = nx;
        }
    }
    dsp::Noise noise ((uint32_t) (hz * 1000.0) | 1u);
    const auto pick = (size_t) (0.004 * fs);
    for (size_t i = 0; i < pick && start + i < out.size(); ++i) out[start + i] += 0.06 * level * noise.next() * (1.0 - (double) i / (double) pick);
}

constexpr double kPhraseSeconds = 2.2, kPhraseSounding = 1.75;
constexpr double kPlayingLevelDb = -18.0; // rms of the phrase while it sounds

// A strum, two single notes, a soft chord, a quiet note, then silence for the tails.
// Short rests in between give gates, envelope filters and releases something to do.
// `variant` changes the plucking point: two of them make a stereo signal.
inline std::vector<float> guitarPhrase (double fs, int variant = 0)
{
    std::vector<double> x ((size_t) (kPhraseSeconds * fs), 0.0);
    const double p = variant == 0 ? 0.18 : 0.31;
    for (double hz : { 82.41, 123.47, 164.81 }) addPluck (x, fs, hz * 1.2e-4, 0.38, hz, 0.8, p);
    addPluck (x, fs, 0.46, 0.67, 329.63, 0.6, p);
    addPluck (x, fs, 0.70, 0.90, 440.00, 0.5, p);
    for (double hz : { 110.0, 164.81, 220.0, 277.18, 329.63 }) addPluck (x, fs, 0.96 + hz * 6.0e-5, 1.36, hz, 0.4, p);
    addPluck (x, fs, 1.44, kPhraseSounding, 196.0, 0.12, p);

    double sum = 0.0;
    const size_t end = (size_t) (kPhraseSounding * fs), fade = (size_t) (0.03 * fs);
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i >= end) x[i] = 0.0; else if (i + fade > end) x[i] *= (double) (end - i) / (double) fade;
        sum += x[i] * x[i];
    }
    const double gain = dsp::dbToGain (kPlayingLevelDb) / std::sqrt (sum / (double) end);
    std::vector<float> out (x.size());
    for (size_t i = 0; i < x.size(); ++i) out[i] = (float) (gain * x[i]);
    return out;
}

// --- everything else ------------------------------------------------------------
inline Stereo noiseSignal (double fs, double seconds, double peak, uint32_t seed = 0x5EEDu)
{
    Stereo s ((int) (fs * seconds));
    dsp::Noise a (seed), b (seed * 31u + 7u);
    for (size_t i = 0; i < s.l.size(); ++i) { s.l[i] = (float) (peak * a.next()); s.r[i] = (float) (peak * b.next()); }
    return s;
}

// Logarithmic sweep from 20 Hz to just below half the sample rate.
inline Stereo sweepSignal (double fs, double seconds, double peak)
{
    Stereo s ((int) (fs * seconds));
    const double lo = 20.0, ratio = std::log (0.45 * fs / lo);
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        const double t = (double) i / fs, ph = 2.0 * kPi * lo * seconds / ratio * (std::exp (ratio * t / seconds) - 1.0);
        s.l[i] = s.r[i] = (float) (peak * std::sin (ph));
    }
    return s;
}

inline Stereo impulseSignal (double fs, double seconds)
{
    Stereo s ((int) (fs * seconds));
    const auto gap = (size_t) (0.03 * fs);
    float sign = 1.0f;
    for (size_t i = 10; i < s.l.size(); i += gap) { s.l[i] = s.r[i] = sign; sign = -sign; }
    return s;
}

// Full scale, low and high: the first half at 110 Hz, the second at 5 kHz.
inline Stereo squareSignal (double fs, double seconds)
{
    Stereo s ((int) (fs * seconds));
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        const double t = (double) i / fs, f = t < 0.5 * seconds ? 110.0 : 5000.0;
        s.l[i] = std::fmod (t * f, 1.0) < 0.5 ? 1.0f : -1.0f;
        s.r[i] = -s.l[i];
    }
    return s;
}
} // namespace mr::bench
