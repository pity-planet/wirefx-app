#include "Tuner.h"
#include "../dsp/core/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace mr
{
namespace
{
constexpr double kPi = dsp::kPi;
constexpr double kLowestHz = 25.5;       // a semitone and a bit below the lowest A
constexpr double kHighestHz = 1450.0;
constexpr double kWindowSeconds = 0.11;  // three periods of the lowest note
constexpr double kLagSeconds = 0.08;     // two of its periods
constexpr double kQuietest = 1.0e-3;     // RMS below which there is no note: -60 dBFS
constexpr int    kSincHalf = 14;         // interpolation reach on either side
constexpr int    kPad = kSincHalf + 2;   // so that small lags can be interpolated too

double besselI0 (double x) noexcept
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
    return sum;
}

double sinc (double x) noexcept { return std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x); }

// Blackman-Harris, 1 at the centre and 0 at -1 and 1. Side lobes at -92 dB.
double window (double x) noexcept
{
    const double p = kPi * x;
    return 0.35875 + 0.48829 * std::cos (p) + 0.14128 * std::cos (2.0 * p) + 0.01168 * std::cos (3.0 * p);
}
} // namespace

void Tuner::prepare (double sampleRate)
{
    rate_ = sampleRate;
    decimation_ = std::max (1, (int) (sampleRate / 11025.0));
    low_ = sampleRate / decimation_;
    window_ = (int) std::ceil (kWindowSeconds * low_);
    maxLag_ = (int) std::ceil (kLagSeconds * low_);
    searchLag_ = std::min (maxLag_ - 2, (int) std::ceil (low_ / kLowestHz) + 2);

    // Kaiser low-pass, 80 dB: harmonics above it would fold back as tones that
    // do not belong to the note and pull the reading.
    const double pass = 2600.0, stop = low_ / 2.0, width = 2.0 * kPi * (stop - pass) / sampleRate;
    const int half = (int) std::ceil ((80.0 - 8.0) / (2.285 * width) / 2.0);
    const double centre = (pass + stop) / sampleRate, beta = 7.857; // cutoff in cycles per half sample
    filter_.assign ((size_t) (2 * half + 1), 0.0);
    for (int i = -half; i <= half; ++i)
    {
        const double t = (double) i / (half + 1);
        filter_[(size_t) (i + half)] = centre * sinc (centre * i) * besselI0 (beta * std::sqrt (1.0 - t * t)) / besselI0 (beta);
    }
    const double sum = std::accumulate (filter_.begin(), filter_.end(), 0.0);
    for (double& f : filter_) f /= sum;

    const size_t samples = (size_t) (window_ + maxLag_ + 2 * kPad);
    needed_ = (samples - 1) * (size_t) decimation_ + filter_.size();
    x_.assign (samples, 0.0);
    raw_.assign (needed_, 0.0f);
    cross_.assign ((size_t) (maxLag_ + 2 * kPad), 0.0);
    energy_.assign (cross_.size(), 0.0);
    n_.assign ((size_t) searchLag_ + 1, 0.0);

    // Four times what is read, so the writer cannot catch up with a slow reader.
    size_t size = 1024;
    while (size < 4 * needed_) size <<= 1;
    ring_ = std::make_unique<std::atomic<float>[]> (size);
    for (size_t i = 0; i < size; ++i) ring_[i].store (0.0f, std::memory_order_relaxed);
    mask_ = size - 1;
    written_.store (0, std::memory_order_release);
    start_ = 0;
}

void Tuner::push (const float* left, const float* right, int numSamples) noexcept
{
    if (ring_ == nullptr) return;
    const uint64_t at = written_.load (std::memory_order_relaxed);
    for (int i = 0; i < numSamples; ++i)
        ring_[(size_t) (at + (uint64_t) i) & mask_].store (left[i] + right[i], std::memory_order_relaxed);
    written_.store (at + (uint64_t) numSamples, std::memory_order_release);
}

bool Tuner::fetch()
{
    if (ring_ == nullptr) return false;
    const uint64_t end = written_.load (std::memory_order_acquire);
    if (end < start_ + needed_) return false;

    const uint64_t begin = end - needed_;
    for (size_t i = 0; i < needed_; ++i)
        raw_[i] = ring_[(size_t) (begin + i) & mask_].load (std::memory_order_relaxed);
    // If this thread was held up for so long that the writer came round, the
    // copy mixes two moments in time. The next call gets a clean one. The margin
    // covers samples that are written but not yet announced.
    std::atomic_thread_fence (std::memory_order_acquire);
    if (written_.load (std::memory_order_relaxed) + needed_ > begin + mask_ + 1) return false;

    for (size_t i = 0; i < x_.size(); ++i)
    {
        const float* in = raw_.data() + i * (size_t) decimation_;
        double sum = 0.0;
        for (size_t k = 0; k < filter_.size(); ++k) sum += filter_[k] * in[k];
        x_[i] = sum;
    }
    const double mean = std::accumulate (x_.begin(), x_.end(), 0.0) / (double) x_.size();
    double power = 0.0;
    for (double& v : x_) { v -= mean; power += v * v; }
    return std::isfinite (power) && std::sqrt (power / (double) x_.size()) > kQuietest;
}

// Normalised square difference: 2 sum(a b) / sum(a a + b b), with b the signal
// one lag later. It is exactly 1 when the lag is a whole number of periods,
// whatever the harmonics and wherever the window starts, so it has no bias.
// The cross term is as band-limited as the signal, which makes sinc
// interpolation between whole lags exact enough for hundredths of a cent.
double Tuner::similarity (double lag) const noexcept
{
    const int whole = (int) std::floor (lag);
    const double fraction = lag - whole;
    double cross = 0.0, weights = 0.0;
    for (int k = -kSincHalf + 1; k <= kSincHalf; ++k)
    {
        const double d = fraction - k, w = sinc (d) * window (d / (kSincHalf + 1));
        cross += cross_[(size_t) (whole + k + kPad)] * w;
        weights += w;
    }
    cross /= weights;   // a low note has a very flat top, on which any ripple would count
    const size_t e = (size_t) (whole + kPad);
    const double energy = energy_[(size_t) kPad] + dsp::lerp (energy_[e], energy_[e + 1], fraction);
    return energy > 0.0 ? 2.0 * cross / energy : 0.0;
}

double Tuner::refine (double lag, double period) const noexcept
{
    // Newton steps on a parabola through three points. The curve is symmetric
    // around a period, so they may be as far apart as its flatness asks for.
    const double h = std::clamp (0.01 * period, 0.05, 1.0);
    const double lo = std::max (1.0, lag - 1.0), hi = std::min ((double) maxLag_ - 1.0, lag + 1.0);
    for (int i = 0; i < 8; ++i)
    {
        const double a = similarity (lag - h), b = similarity (lag), c = similarity (lag + h), curve = a - 2.0 * b + c;
        if (curve >= 0.0) break;
        const double move = std::clamp (0.5 * h * (a - c) / curve, -0.5, 0.5);
        lag = std::clamp (lag + move, lo, hi);
        if (std::abs (move) < 1.0e-7) break;
    }
    return lag;
}

double Tuner::findPeriod (double& clarity)
{
    // Lags from -kPad: the interpolation of a short lag reaches below zero.
    const double* x = x_.data() + kPad;
    double energy = 0.0;
    for (int i = 0; i < window_; ++i) energy += x[i - kPad] * x[i - kPad];
    for (int k = 0; k < (int) cross_.size(); ++k)
    {
        const int lag = k - kPad;
        double sum = 0.0;
        for (int i = 0; i < window_; ++i) sum += x[i] * x[i + lag];
        cross_[(size_t) k] = sum;
        energy_[(size_t) k] = energy;
        if (k + 1 < (int) cross_.size())
            energy += x[lag + window_] * x[lag + window_] - x[lag] * x[lag];
    }

    const double zero = energy_[(size_t) kPad];
    for (int lag = 0; lag <= searchLag_; ++lag)
        n_[(size_t) lag] = 2.0 * cross_[(size_t) (lag + kPad)] / std::max (1.0e-30, zero + energy_[(size_t) (lag + kPad)]);

    // The highest point of every positive stretch after the first dip.
    struct Peak { double lag, height; };
    std::array<Peak, 128> peaks;
    size_t count = 0;
    int lag = 1;
    while (lag < searchLag_ && n_[(size_t) lag] > 0.0) ++lag;
    while (lag < searchLag_ && count < peaks.size())
    {
        while (lag < searchLag_ && n_[(size_t) lag] <= 0.0) ++lag;
        int best = 0;
        for (; lag < searchLag_ && n_[(size_t) lag] > 0.0; ++lag)
            if (n_[(size_t) lag] >= n_[(size_t) lag - 1] && n_[(size_t) lag] >= n_[(size_t) lag + 1]
                && (best == 0 || n_[(size_t) lag] > n_[(size_t) best])) best = lag;
        if (best == 0) continue;
        const double at = refine (best, best);
        peaks[count++] = { at, similarity (at) };
    }

    double highest = 0.0;
    for (size_t i = 0; i < count; ++i) highest = std::max (highest, peaks[i].height);
    clarity = highest;
    if (highest < 0.85) return 0.0;

    // Every multiple of the period fits as well as the period itself, so take
    // the first peak that is about as good as the best one.
    double period = 0.0;
    for (size_t i = 0; i < count && period == 0.0; ++i)
        if (peaks[i].height >= 0.94 * highest) { period = peaks[i].lag; clarity = peaks[i].height; }

    // Measuring over many periods divides the remaining error by their number.
    for (int multiple = 2; multiple * period < maxLag_ - 2; multiple *= 2)
    {
        const double at = refine (multiple * period, period);
        if (similarity (at) < 0.9 * clarity) break;
        period = at / multiple;
    }
    return period;
}

TunerReading Tuner::analyse (double referenceHz)
{
    TunerReading reading;
    double clarity = 0.0;
    if (! fetch()) return reading;
    const double period = findPeriod (clarity);
    if (period <= 0.0) return reading;
    const double hz = low_ / period;
    if (hz < kLowestHz || hz > kHighestHz) return reading;

    const double note = 69.0 + 12.0 * std::log2 (hz / referenceHz), nearest = std::round (note);
    reading.valid = true;
    reading.hz = (float) hz;
    reading.midiNote = (int) nearest;
    reading.cents = (float) (100.0 * (note - nearest));
    return reading;
}
} // namespace mr
