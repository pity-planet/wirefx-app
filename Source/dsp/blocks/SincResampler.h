#pragma once
// Conversion between sample rates with a Kaiser-windowed sinc.
//   SincTable    the filter, one row per fractional position
//   resample     a whole recording at once, for impulse responses
//   RateBridge   runs a process at its own rate inside the host's, block by block,
//                with a fixed delay of a whole number of host samples

#include "../core/Dsp.h"

#include <cstdint>
#include <numeric>
#include <vector>

namespace mr::file
{
inline double besselI0 (double x) noexcept
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 60; ++k)
    {
        const double f = x / (2.0 * k);
        term *= f * f; sum += term;
        if (term < sum * 1.0e-17) break;
    }
    return sum;
}

// Output sample k sits at input position k * step / per.
struct Ratio
{
    int64_t step = 1, per = 1;
    static Ratio of (int inRate, int outRate) noexcept { const int64_t g = std::gcd (inRate, outRate); return { inRate / g, outRate / g }; }
};

// A position on the input's time axis that is advanced without rounding.
struct Position
{
    int64_t whole = 0, part = 0; // whole + part / ratio.per
    void advance (const Ratio& r) noexcept { part += r.step; whole += part / r.per; part %= r.per; }
};

class SincTable
{
public:
    // Passes up to `pass`, is down by `rejectDb` from `stop` on. All in hertz.
    void build (int inRate, int outRate, double pass, double stop, double rejectDb)
    {
        ratio_ = Ratio::of (inRate, outRate);
        const double halfWidth = 0.5 * (rejectDb - 7.95) / (14.36 * (stop - pass)), beta = 0.1102 * (rejectDb - 8.7);
        half_ = (int) std::ceil (halfWidth * inRate);
        exact_ = ratio_.per <= kMaxRows;
        rows_ = exact_ ? (int) ratio_.per : kMaxRows;
        const int taps = 2 * half_;
        table_.assign ((size_t) (rows_ + 1) * (size_t) taps, 0.0);
        const double cutoff = pass + stop, norm = 1.0 / besselI0 (beta); // twice the -6 dB point
        for (int row = 0; row <= rows_; ++row)
        {
            double* c = table_.data() + (size_t) row * (size_t) taps; double sum = 0.0;
            for (int j = 0; j < taps; ++j)
            {
                const double t = (j - half_ + 1 - (double) row / rows_) / inRate, w = t / halfWidth, a = dsp::kPi * cutoff * t;
                c[j] = std::abs (w) >= 1.0 ? 0.0 : (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * besselI0 (beta * std::sqrt (1.0 - w * w)) * norm;
                sum += c[j];
            }
            for (int j = 0; j < taps; ++j) c[j] /= sum; // the same gain at every position
        }
    }

    const Ratio& ratio() const noexcept { return ratio_; }
    int half() const noexcept           { return half_; } // reads whole - half + 1 .. whole + half

    // `first` points at sample whole - half + 1.
    double read (const double* first, int64_t part) const noexcept
    {
        const size_t taps = (size_t) half_ * 2;
        if (exact_) return dot (table_.data() + (size_t) part * taps, first, taps);
        const double p = (double) part * rows_ / (double) ratio_.per;
        const size_t row = (size_t) p; const double f = p - (double) row;
        const double* c = table_.data() + row * taps;
        return (1.0 - f) * dot (c, first, taps) + f * dot (c + taps, first, taps);
    }

private:
    // Every pair of common rates needs 640 rows at most. Others are read between rows,
    // which at this density stays below -115 dB.
    static constexpr int kMaxRows = 1024;

    static double dot (const double* a, const double* b, size_t n) noexcept // n is even
    {
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0; size_t i = 0;
        for (; i + 4 <= n; i += 4) { s0 += a[i] * b[i]; s1 += a[i + 1] * b[i + 1]; s2 += a[i + 2] * b[i + 2]; s3 += a[i + 3] * b[i + 3]; }
        for (; i < n; ++i) s0 += a[i] * b[i];
        return (s0 + s1) + (s2 + s3);
    }

    Ratio ratio_;
    int half_ = 0, rows_ = 0;
    bool exact_ = true;
    std::vector<double> table_;
};

// A steep filter also rings in front of what it passes. When a response starts at once,
// that part would lie before time 0, where nothing can be played. Leaving it out changes
// the level by up to 2.6 dB. This adds to the first samples what comes closest to the
// lost ones (lost[n] belongs to time -1 - n) within the band the filter passes; above
// that it hardly matters. Least squares, so one symmetric system of equations.
inline void foldLostStart (std::vector<float>& out, const std::vector<double>& lost, double bandOfNyquist)
{
    constexpr int kMost = 64;
    const int m = std::min (kMost, (int) out.size());
    // Correlation of two samples k apart, seen through the band, plus a little of everything else.
    const auto seen = [bandOfNyquist] (int k) { return k == 0 ? bandOfNyquist + 1.0e-3 : std::sin (dsp::kPi * bandOfNyquist * k) / (dsp::kPi * k); };
    std::vector<double> l ((size_t) (m * m), 0.0), x ((size_t) m, 0.0);
    const auto at = [&l, m] (int row, int column) -> double& { return l[(size_t) (row * m + column)]; };
    for (int i = 0; i < m; ++i)
        for (int j = 0; j <= i; ++j)
        {
            double v = seen (i - j);
            for (int k = 0; k < j; ++k) v -= at (i, k) * at (j, k);
            at (i, j) = i == j ? std::sqrt (v) : v / at (j, j);
        }
    for (int i = 0; i < m; ++i)
    {
        double v = 0.0;
        for (int n = 0; n < (int) lost.size(); ++n) v += lost[(size_t) n] * seen (i + n + 1);
        for (int k = 0; k < i; ++k) v -= at (i, k) * x[(size_t) k];
        x[(size_t) i] = v / at (i, i);
    }
    for (int i = m; --i >= 0;)
    {
        double v = x[(size_t) i];
        for (int k = i + 1; k < m; ++k) v -= at (k, i) * x[(size_t) k];
        x[(size_t) i] = v / at (i, i);
        out[(size_t) i] += (float) x[(size_t) i];
    }
}

// Keeps the time axis: sample 0 stays at time 0. Control thread.
inline std::vector<float> resample (const std::vector<float>& in, int inRate, int outRate, size_t maxLength)
{
    if (in.empty()) return {};
    if (inRate == outRate) return { in.begin(), in.begin() + (std::ptrdiff_t) std::min (in.size(), maxLength) };
    const double low = std::min (inRate, outRate), pass = 0.46 * low;
    SincTable table;
    table.build (inRate, outRate, pass, 0.5 * low, 100.0);
    const size_t half = (size_t) table.half(), before = 2 * half;
    std::vector<double> padded (before + in.size() + 2 * half + 2, 0.0);
    std::copy (in.begin(), in.end(), padded.begin() + (std::ptrdiff_t) before);
    const double* first = padded.data() + before - half + 1; // for position 0
    const Ratio r = table.ratio();
    const int64_t length = (int64_t) (in.size() + half); // the filter rings on after the last sample
    std::vector<float> out (std::min (maxLength, (size_t) ((length * r.per + r.step - 1) / r.step)));
    Position at;
    for (auto& y : out) { y = (float) table.read (first + at.whole, at.part); at.advance (r); }

    std::vector<double> lost;
    for (int64_t n = 1; n * r.step < (int64_t) half * r.per; ++n)
    {
        const int64_t whole = -((n * r.step + r.per - 1) / r.per);
        lost.push_back (table.read (first + whole, -n * r.step - whole * r.per));
    }
    foldLostStart (out, lost, 2.0 * pass / outRate);
    return out;
}

template <typename Sample>
class RateBridge
{
public:
    void prepare (double hostRate, double innerRate, int maxFrames)
    {
        const int host = (int) std::lround (hostRate), inner = (int) std::lround (innerRate);
        active_ = host != inner;
        latency_ = 0;
        maxInner_ = maxFrames;
        if (! active_) return;

        // Whatever folds back lands above 20 kHz (0.45 of the lower rate if that is less).
        // Allowing it halves the length of the filters, and with it the delay.
        const double low = std::min (host, inner), pass = std::min (20000.0, 0.45 * low);
        down_.build (host, inner, pass, low - pass, 90.0);
        up_.build (inner, host, pass, low - pass, 90.0);
        // With host sample n in, the inner samples up to (n - h1 + 1) / r - 1 exist at least,
        // r = host / inner. Host sample n - latency needs (n - latency) / r + h2 of them.
        latency_ = down_.half() - 1 + (int) std::ceil ((up_.half() + 1) * (double) host / inner - 1.0e-9);
        maxInner_ = (int) ((int64_t) maxFrames * inner / host) + 2;
        hostRing_.prepare (2 * down_.half() + maxFrames);
        innerRing_.prepare (2 * up_.half() + maxInner_ + (int) ((int64_t) latency_ * inner / host) + 2);
        in_.assign ((size_t) maxInner_, Sample (0));
        out_.assign ((size_t) maxInner_, Sample (0));
        reset();
    }

    void reset() noexcept
    {
        if (! active_) return;
        hostRing_.reset(); innerRing_.reset();
        innerAt_ = outAt_ = {};
        waiting_ = latency_;
    }

    bool active() const noexcept   { return active_; }
    int latency() const noexcept   { return latency_; }
    int maxInner() const noexcept  { return maxInner_; } // most frames `run` is asked for

    // run (const Sample* in, Sample* out, int frames) at the inner rate
    template <typename Run>
    void process (const Sample* in, Sample* out, int n, Run&& run) noexcept
    {
        if (! active_) { run (in, out, n); return; }
        for (int i = 0; i < n; ++i) hostRing_.push ((double) in[i]);
        int m = 0;
        for (; innerAt_.whole + down_.half() < hostRing_.count(); innerAt_.advance (down_.ratio()))
            in_[(size_t) m++] = (Sample) down_.read (hostRing_.from (innerAt_.whole - down_.half() + 1), innerAt_.part);
        if (m > 0) run (in_.data(), out_.data(), m);
        for (int i = 0; i < m; ++i) innerRing_.push ((double) out_[(size_t) i]);
        for (int i = 0; i < n; ++i)
        {
            if (waiting_ > 0) { --waiting_; out[i] = Sample (0); continue; }
            out[i] = (Sample) up_.read (innerRing_.from (outAt_.whole - up_.half() + 1), outAt_.part);
            outAt_.advance (up_.ratio());
        }
    }

private:
    // Everything is stored twice, so that any stretch can be read in one piece.
    class Ring
    {
    public:
        void prepare (int length) { size_ = 2; while (size_ < (size_t) length + 2) size_ <<= 1; data_.assign (2 * size_, 0.0); count_ = 0; }
        void reset() noexcept     { std::fill (data_.begin(), data_.end(), 0.0); count_ = 0; }
        void push (double v) noexcept { const size_t i = (size_t) count_ & (size_ - 1); data_[i] = data_[i + size_] = v; ++count_; }
        int64_t count() const noexcept { return count_; }
        const double* from (int64_t index) const noexcept { return data_.data() + ((size_t) index & (size_ - 1)); }
    private:
        std::vector<double> data_;
        size_t size_ = 2;
        int64_t count_ = 0;
    };

    bool active_ = false;
    int latency_ = 0, maxInner_ = 0, waiting_ = 0;
    SincTable down_, up_;       // host to inner, inner to host
    Ring hostRing_, innerRing_;
    Position innerAt_, outAt_;  // next inner sample on the host's axis, next output on the inner axis
    std::vector<Sample> in_, out_;
};
} // namespace mr::file
