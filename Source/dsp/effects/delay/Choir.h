#pragma once
// Holds a piece of sound for ever with overlapping grains. Grains that overlap have to
// agree in phase, and no place in a chord suits all of its notes at once. So the piece is
// taken apart into ten bands with one strong partial each, and the grains of every
// band find their own places.

#include "Caught.h"

#include <complex>

namespace mr::delay
{
// What has to be known about the last 400 ms at the moment of the switch, collected while
// they are played: the sum of the sides and the level of every 10 ms.
class Ear
{
public:
    static constexpr int kFrames = 40;

    void prepare (double fs)
    {
        by_ = std::max (1, (int) std::lround (fs / 12000.0));
        frame_ = std::max (1, (int) std::lround (0.010 * fs) / by_) * by_;
        size_t n = 64; while (n < (size_t) (kFrames * frame_ + 64)) n <<= 1;
        full_.assign (n, 0.0f);
        clear();
    }
    void clear() noexcept
    {
        std::fill (full_.begin(), full_.end(), 0.0f);
        frames_.fill (0.0); w_ = at_ = 0; in_ = 0; sum_ = 0.0;
    }
    int by() const noexcept       { return by_; }      // full samples per slow one, 12 kHz
    int samples() const noexcept  { return kFrames * frame_; }
    int frame() const noexcept    { return frame_; }
    void write (double x) noexcept
    {
        full_[w_] = (float) x; w_ = (w_ + 1) & (full_.size() - 1);
        sum_ += x * x;
        if (++in_ >= frame_) { frames_[at_] = sum_ / frame_; at_ = (at_ + 1) % kFrames; sum_ = 0.0; in_ = 0; }
    }
    // Oldest first. The levels end with the last whole frame.
    void copy (float* full, std::array<double, kFrames>& levels) const noexcept
    {
        const auto n = (size_t) samples();
        for (size_t i = 0; i < n; ++i) full[i] = full_[(w_ - n + i) & (full_.size() - 1)];
        for (size_t k = 0; k < kFrames; ++k) levels[k] = frames_[(at_ + k) % kFrames];
    }

private:
    std::vector<float> full_;
    std::array<double, kFrames> frames_ {};
    size_t w_ = 0, at_ = 0;
    int by_ = 4, frame_ = 480, in_ = 0;
    double sum_ = 0.0;
};

// Fourier transform done one pass at a time, so that no block of audio has to wait for it.
class SlowFourier
{
public:
    using Complex = std::complex<float>;
    void prepare (int size)
    {
        size_ = size; passes_ = 0; while ((1 << passes_) < size) ++passes_;
        data.assign ((size_t) size, {}); turn_.resize ((size_t) size / 2);
        for (size_t k = 0; k < turn_.size(); ++k) turn_[k] = std::polar (1.0f, (float) (-2.0 * kPi * (double) k / size));
        pass_ = 0;
    }
    int size() const noexcept { return size_; }
    void start() noexcept     { pass_ = 0; }
    // True when the transform is done. Forward; the inverse is its mirror image.
    bool step() noexcept
    {
        if (pass_ == 0)
            for (int i = 1, j = 0; i < size_; ++i)
            {
                int bit = size_ >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (data[(size_t) i], data[(size_t) j]);
            }
        else
        {
            const int half = 1 << (pass_ - 1), stride = size_ / (2 * half);
            for (int i = 0; i < size_; i += 2 * half)
                for (int k = 0; k < half; ++k)
                {
                    const Complex w = turn_[(size_t) (k * stride)], a = data[(size_t) (i + k)], b = data[(size_t) (i + k + half)];
                    const Complex c (b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                    data[(size_t) (i + k)] = a + c; data[(size_t) (i + k + half)] = a - c;
                }
        }
        return ++pass_ > passes_;
    }
    std::vector<Complex> data;

private:
    std::vector<Complex> turn_;
    int size_ = 1, passes_ = 0, pass_ = 0;
};

// Takes a piece apart: nine bands at 12 kHz with their edges in the valleys between the
// strongest partials, and one at full rate above 3.5 kHz. All ten together are the piece
// again. The work is spread over some 50 ms.
class Partials
{
public:
    static constexpr int kLow = 9;
    void prepare (double fs, int by, int samples)
    {
        by_ = by; samples_ = samples; slowRate_ = fs / by;
        reach_ = 32 * by_;                           // half the length of the filter: 257 taps at 48 kHz
        filter_.resize ((size_t) (2 * reach_ + 8));
        double sum = 0.0;
        for (int k = -reach_; k <= reach_; ++k)
        {
            const double t = k / (double) by_, x = 2.0 * 0.3 * t, r = (double) k / (reach_ + 1); // half gain at 0.3 of the slow rate
            const double s = (k == 0 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * (0.42 + 0.5 * std::cos (kPi * r) + 0.08 * std::cos (2.0 * kPi * r));
            filter_[(size_t) (k + reach_)] = (float) s; sum += s;
        }
        for (auto& v : filter_) v = (float) (v / sum);
        const int slow = samples_ / by_;
        int size = 256; while (size < slow + slow / 2) size <<= 1;
        fourier_.prepare (size);
        spectrum_.assign ((size_t) size / 2 + 1, {}); height_.assign ((size_t) size / 2 + 1, 0.0f);
        slow_.assign ((size_t) slow, 0.0f);
        high.assign ((size_t) samples_ + 16, 0.0f);
        for (auto& l : low) l.assign ((size_t) slow + 16, 0.0f);
        stage_ = Stage::idle;
    }
    int slowSamples() const noexcept { return samples_ / by_; }
    double strongest (int band) const noexcept { return partial_[(size_t) band]; } // Hz
    double energy (int band) const noexcept    { return energy_[(size_t) band]; }
    double top (int band) const noexcept       { return edge_[(size_t) band + 1] * slowRate_ / fourier_.size(); }
    bool empty (int band) const noexcept       { return band > 0 && edge_[(size_t) band] > fourier_.size() / 2; }
    void start() noexcept { stage_ = Stage::split; at_ = 0; count_ = 0; }
    bool ready() const noexcept { return stage_ == Stage::ready; }
    void stop() noexcept { stage_ = Stage::idle; }
    // One sample of audio goes by. `x` has 2 x reach samples of silence around it.
    void work (const float* x) noexcept
    {
        if (stage_ == Stage::split)
        {
            for (int k = 0; k < 16 && at_ < samples_; ++k, ++at_)
            {
                float s[8] {}, p[8];
                const float* from = x + at_ - reach_; const float* h = filter_.data();
                for (int i = 0; i < 2 * reach_ + 8; i += 8) { for (int j = 0; j < 8; ++j) p[j] = from[i + j] * h[i + j]; for (int j = 0; j < 8; ++j) s[j] += p[j]; }
                const float l = ((s[0] + s[1]) + (s[2] + s[3])) + ((s[4] + s[5]) + (s[6] + s[7]));
                high[(size_t) at_] = x[at_] - l;
                if (at_ % by_ == 0) slow_[(size_t) (at_ / by_)] = l;
            }
            if (at_ >= samples_) { load(); stage_ = Stage::look; }
            return;
        }
        if (stage_ != Stage::look && stage_ != Stage::part) return;
        if (++count_ < 16) return;
        count_ = 0;
        if (! fourier_.step()) return;
        if (stage_ == Stage::look) { cut(); pair_ = 0; fill(); stage_ = Stage::part; return; }
        store();
        if (++pair_ * 2 < kLow) fill(); else stage_ = Stage::ready;
    }
    int margin() const noexcept { return reach_ + 8; }

    std::array<std::vector<float>, kLow> low;
    std::vector<float> high;

private:
    enum class Stage { idle, split, look, part, ready };
    // Two real signals in one transform: the piece, and the piece under a Hann window for a
    // clear view of its partials.
    void load() noexcept
    {
        const int n = slowSamples();
        std::fill (fourier_.data.begin(), fourier_.data.end(), SlowFourier::Complex());
        for (int i = 0; i < n; ++i) fourier_.data[(size_t) i] = { slow_[(size_t) i], slow_[(size_t) i] * (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n)) };
        fourier_.start();
    }
    void cut() noexcept
    {
        const int size = fourier_.size(), half = size / 2;
        for (int k = 0; k <= half; ++k)
        {
            const auto a = fourier_.data[(size_t) k], b = std::conj (fourier_.data[(size_t) ((size - k) % size)]);
            spectrum_[(size_t) k] = 0.5f * (a + b);
            height_[(size_t) k] = std::norm (0.5f * (a - b));
        }
        // The strongest peaks first; a new one has to stand 15 Hz and a semitone from the others.
        const double hz = slowRate_ / size;
        const int apart = (int) (15.0 / hz), from = std::max (2, (int) (40.0 / hz));
        float top = 0.0f; for (int k = from; k < half; ++k) top = std::max (top, height_[(size_t) k]);
        std::array<int, kLow> peak {};
        std::array<int, 256> hill;                   // the tops; a piece full of noise has more, but not among the strongest
        int found = 0, hills = 0;
        const float floor = top * 1.0e-6f;
        for (int k = from; k < half - 1 && hills < (int) hill.size(); ++k)
        {
            const float h = height_[(size_t) k];
            if (h > floor && h >= height_[(size_t) k - 1] && h > height_[(size_t) k + 1]) hill[(size_t) hills++] = k;
        }
        while (found < kLow)
        {
            int best = 0; float most = floor;
            for (int i = 0; i < hills; ++i)
            {
                const int k = hill[(size_t) i];
                const float h = height_[(size_t) k];
                if (h <= most) continue;
                bool alone = true;
                for (int j = 0; j < found; ++j) alone = alone && std::abs (k - peak[(size_t) j]) > std::max (apart, (int) (0.06 * std::min (k, peak[(size_t) j])));
                if (alone) { best = k; most = h; }
            }
            if (best == 0) break;
            peak[(size_t) found++] = best;
        }
        std::sort (peak.begin(), peak.begin() + found);
        // Edges in the valleys. Bands without a partial of their own stay empty.
        edge_[0] = 0;
        for (int j = 0; j < kLow; ++j)
        {
            partial_[(size_t) j] = j < found ? peak[(size_t) j] * hz : 500.0;
            int low_ = half + 1;
            if (j + 1 < found)
            {
                low_ = peak[(size_t) j];
                for (int k = peak[(size_t) j]; k < peak[(size_t) j + 1]; ++k) if (height_[(size_t) k] < height_[(size_t) low_]) low_ = k;
            }
            edge_[(size_t) j + 1] = low_;
            energy_[(size_t) j] = 0.0;
            for (int k = std::max (from, edge_[(size_t) j]); k < std::min (low_, half); ++k) energy_[(size_t) j] += height_[(size_t) k];
        }
    }
    // Share of a bin that belongs below an edge: a slope of 12 bins, 18 Hz.
    static float below (int k, int edge, int half) noexcept
    {
        if (edge > half) return 1.0f;
        const float t = std::clamp ((float) (edge - k) / 12.0f + 0.5f, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    void fill() noexcept // two bands: one becomes the real part, the other the imaginary one
    {
        const int size = fourier_.size(), half = size / 2, a = 2 * pair_, b = a + 1;
        for (int k = 0; k <= half; ++k)
        {
            // The shares of all bands add up to one whatever the edges are.
            const auto share = [&] (int band) noexcept { return below (k, edge_[(size_t) band + 1], half) - (band == 0 ? 0.0f : below (k, edge_[(size_t) band], half)); };
            const auto x = share (a) * spectrum_[(size_t) k], y = b < kLow ? share (b) * spectrum_[(size_t) k] : SlowFourier::Complex();
            // Conjugated on the way in, the forward transform is the inverse one.
            const SlowFourier::Complex i (0.0f, 1.0f);
            fourier_.data[(size_t) k] = std::conj (x + i * y);
            if (k > 0 && k < half) fourier_.data[(size_t) (size - k)] = std::conj (std::conj (x) + i * std::conj (y));
        }
        fourier_.start();
    }
    void store() noexcept
    {
        const float scale = 1.0f / (float) fourier_.size();
        for (int i = 0; i < slowSamples(); ++i)
        {
            const auto z = fourier_.data[(size_t) i];
            low[(size_t) (2 * pair_)][(size_t) i] = scale * z.real();
            if (2 * pair_ + 1 < kLow) low[(size_t) (2 * pair_ + 1)][(size_t) i] = -scale * z.imag();
        }
    }

    SlowFourier fourier_;
    std::vector<SlowFourier::Complex> spectrum_;
    std::vector<float> filter_, slow_, height_;
    std::array<int, kLow + 1> edge_ {};
    std::array<double, kLow> partial_ {}, energy_ {};
    double slowRate_ = 12000.0;
    int by_ = 4, samples_ = 19200, reach_ = 128, at_ = 0, count_ = 0, pair_ = 0;
    Stage stage_ = Stage::idle;
};

// The kernels of Lines.h at 128 places instead of 512. Forty grains look into the table at
// the same time, and this one stays in the fastest cache. 100 dB below the sound it makes
// no difference. Four points are a cubic: enough below a twelfth of the rate, where it
// loses less than 0.02 dB and its images lie 60 dB down.
template <int Points>
class GrainKernel
{
public:
    static const GrainKernel& get() noexcept { return built; }
    double read (const float* x, double f) const noexcept
    {
        const double p = f * kPlaces;
        const int i = std::min ((int) p, kPlaces - 1);
        const float t = (float) (p - i);
        const float* a = at_[(size_t) i].data(); const float* d = step_[(size_t) i].data();
        float m[Points];
        for (int k = 0; k < Points; ++k) m[k] = x[k] * (a[k] + t * d[k]);
        for (int j = 8; j < Points; j += 8) for (int k = 0; k < 8; ++k) m[k] += m[j + k];
        return (double) (((m[0] + m[1]) + (m[2] + m[3])) + ((m[4] + m[5]) + (m[6] + m[7])));
    }

private:
    static constexpr int kPlaces = 128;
    using Row = std::array<float, Points>;
    GrainKernel()
    {
        // A sine under a Kaiser window, as in Kernel, which may not be there yet when this is built.
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= x / (2.0 * k); s += t * t; } return s; };
        for (int i = 0; i <= kPlaces; ++i)
        {
            std::array<double, Points> row {};
            double sum = 0.0;
            for (int k = 0; k < Points; ++k)
            {
                const double d = k - Points / 2 + (double) i / kPlaces, r = d / (Points / 2);
                const double s = std::abs (d) < 1.0e-12 ? 1.0 : std::sin (kPi * d) / (kPi * d);
                row[(size_t) k] = std::abs (r) >= 1.0 ? 0.0 : s * bessel (6.5 * std::sqrt (1.0 - r * r)) / bessel (6.5);
                sum += row[(size_t) k];
            }
            for (size_t k = 0; k < Points; ++k) at_[(size_t) i][k] = (float) (row[k] / sum);
        }
        for (size_t i = 0; i < kPlaces; ++i) for (size_t k = 0; k < Points; ++k) step_[i][k] = at_[i + 1][k] - at_[i][k];
    }
    alignas (32) std::array<Row, kPlaces + 1> at_ {};
    alignas (32) std::array<Row, kPlaces> step_ {};
    static const GrainKernel built;                  // while the program loads
};
template <int Points>
const GrainKernel<Points> GrainKernel<Points>::built;


template <>
class GrainKernel<4>
{
public:
    static GrainKernel get() noexcept { return {}; }
    double read (const float* x, double f) const noexcept
    {
        const float t = (float) (1.0 - f), a = x[0], b = x[1], c = x[2], e = x[3];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return (double) (((c3 * t + c2) * t + c1) * t + b);
    }
};

// One held sound: forty grains, four in each of ten bands.
class Choir
{
public:
    static constexpr int kBands = Partials::kLow + 1, kOverlap = 4;
    static constexpr double kGrain = 0.180;          // seconds

    void prepare (const Ear& ear, double fs)
    {
        fs_ = fs; samples_ = ear.samples();
        parts_.prepare (fs, ear.by(), samples_);
        pad_ = std::max (64, parts_.margin());
        full_.assign ((size_t) (samples_ + 2 * pad_), 0.0f);
        for (int b = 0; b < kBands; ++b)
        {
            auto& q = band_[(size_t) b];
            const bool slow = b < Partials::kLow;
            q.by = slow ? ear.by() : 1;
            q.count = slow ? parts_.slowSamples() : samples_;
            q.window = (int) ((slow ? 0.030 : 0.010) * fs / q.by) / 8 * 8;
        }
        for (int i = 0; i <= kShape; ++i) shape_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / kShape));
        clear();
    }
    void clear() noexcept { for (auto& q : band_) for (auto& g : q.grain) g.left = 0; parts_.stop(); awake_ = apart_ = false; }
    bool awake() const noexcept { return awake_; }

    // Takes the piece, levels it out and looks for its steadiest stretch.
    // False when there is nothing but silence.
    bool take (const Ear& ear, double rate) noexcept
    {
        clear();
        constexpr int frames = Ear::kFrames, wide = 20;
        std::array<double, frames> levels, smooth;
        ear.copy (full_.data() + pad_, levels);
        double top = 0.0;
        for (double p : levels) top = std::max (top, p);
        if (top < 1.0e-9) return false;              // below -90 dBFS
        for (int k = 0; k < frames; ++k)
        {
            double sum = 0.0; int n = 0;
            for (int j = std::max (0, k - 2); j <= std::min (frames - 1, k + 2); ++j, ++n) sum += levels[(size_t) j];
            smooth[(size_t) k] = std::sqrt (sum / n);
        }
        // Steady: the level moves little from frame to frame. Loud counts too, silence never wins.
        double least = 1.0e9;
        int from = frames - wide;
        for (int k = frames - wide; k >= 0; --k)
        {
            double change = 0.0, mean = 0.0;
            for (int j = k; j < k + wide; ++j)
            {
                mean += 10.0 * std::log10 (levels[(size_t) j] + 1.0e-12) / wide;
                if (j > k) change += std::abs (10.0 * std::log10 ((levels[(size_t) j] + 1.0e-3 * top) / (levels[(size_t) j - 1] + 1.0e-3 * top)));
            }
            const double score = change + 0.7 * std::max (0.0, 10.0 * std::log10 (top) - mean);
            if (score < least - 1.0e-9) { least = score; from = k; }
        }
        const double frame = ear.frame();
        home_ = (from + 0.5 * wide) * frame;
        // A note that dies away is held at the level it has there.
        double hold = 0.0;
        for (int k = from; k < from + wide; ++k) hold += smooth[(size_t) k] / wide;
        const auto lift = [&] (int k) noexcept // from the middle of one frame to the middle of the next in a straight line
        {
            return (float) std::clamp (hold / std::max (smooth[(size_t) std::clamp (k, 0, frames - 1)], 1.0e-9), 0.1, 4.0);
        };
        const int half = ear.frame() / 2;
        for (int k = 0, i = 0; k <= frames; ++k)
        {
            const int end = std::min (samples_, half + k * ear.frame());
            const float here = lift (k - 1), slope = (lift (k) - here) / (float) ear.frame();
            const int begin = half + (k - 1) * ear.frame();
            float* x = full_.data() + pad_;
            for (; i < end; ++i) x[i] *= here + slope * (float) (i - begin);
        }
        // Until the bands are there, the piece itself is played; it has to last for 60 ms.
        start_ = std::clamp (home_ - 0.5 * wide * frame, 16.0, std::max (16.0, samples_ - 0.060 * fs_ * rate - 16.0));
        parts_.start();
        return awake_ = true;
    }
    // Auto EQ: every partial moves towards the mean of all that lie within 30 dB of the
    // strongest, by `share` of 60 % of its distance. The loudness stays.
    void even (double share) noexcept { share_ = share; if (apart_) level(); }
    // The next kChunk samples at reading speed `rate`. `spread` 0..1: how far the grains leave
    // the steadiest spot, `lean` -1..1: where they go together.
    static constexpr int kChunk = 16;
    void render (double* out, double rate, double spread, double lean, dsp::Noise& noise) noexcept
    {
        if (! apart_)
        {
            const float* full = full_.data() + pad_;
            for (int i = 0; i < kChunk; ++i) { out[i] = sound (full, samples_, start_); start_ += rate; parts_.work (full); }
            if (parts_.ready()) divide();
            return;
        }
        std::fill (out, out + kChunk, 0.0);
        // A fast grain runs out of sound, so it is shorter. Its windows add up to a constant.
        const int quarter = (int) (std::min (kGrain * fs_, 0.6 * samples_ / rate) / (kOverlap * kChunk)); // chunks between two grains
        for (auto& q : band_)
        {
            if (q.x == nullptr) continue;            // no partial of its own
            const double step = rate / q.by;
            q.gain += 0.02 * (q.want - q.gain);      // 17 ms
            if (--q.due < 0) { q.due = quarter - 1; born (q, step, kOverlap * quarter, spread, lean, noise); }
            double before = 0.0, after = 0.0;        // sum of the windows at both ends of the chunk
            std::array<double, kChunk> part {};
            for (auto& g : q.grain)
            {
                if (g.left <= 0) continue;
                // The speed may have gone up since it was born. At the end of the piece the guide takes over.
                if (g.at + kChunk * step + 10.0 > q.count) { g.left = 0; continue; }
                const double w0 = window (g.age), w1 = window (g.age + g.step);
                if (q.points == 4) read<4> (q, g, step, w0, w1, part); else if (q.points == 8) read<8> (q, g, step, w0, w1, part); else read<16> (q, g, step, w0, w1, part);
                before += w0; after += w1;
                g.at += kChunk * step; g.age += g.step; --g.left;
            }
            // At the beginning, and when the speed changes, the guide fills what the windows leave open.
            constexpr double all = 0.5 * kOverlap;
            for (int i = 0; i < kChunk; ++i)
            {
                const double sum = before + (after - before) * i / kChunk;
                if (sum < all - 0.02) part[(size_t) i] += (all - sum) * guide (q);
                out[i] += q.gain * part[(size_t) i] / std::max (sum, all);
                q.ref += step; q.other += step; q.fade = std::min (1.0, q.fade + 1.0 / (0.010 * fs_));
            }
            if (q.ref + q.window + 4.0 + (0.012 * fs_ + kChunk) * step >= q.count)
            {
                // The guide has walked through the piece and jumps back to a place that sounds the
                // same. New grains are laid beside it, so all grains of a band agree in phase.
                const double to = beside (q, q.ref, std::max (home_ / q.by - 0.25 * q.count, (double) q.reach + 12.0));
                q.other = q.ref; q.ref = to; q.fade = 0.0;
            }
        }
    }

private:
    struct Grain { double at = 0.0, age = 0.0, step = 0.0, gain = 1.0; int left = 0; }; // left and step count chunks
    struct Band
    {
        const float* x = nullptr;
        int by = 1, count = 0, window = 0, reach = 0, due = 0; // in samples of the band; due in chunks
        int points = 16;                                       // of the kernel its sound needs
        double ref = 0.0, other = 0.0, fade = 1.0, gain = 1.0, want = 1.0;
        std::array<Grain, kOverlap> grain {};
    };

    void level() noexcept
    {
        std::array<double, Partials::kLow> db {}, lift {};
        double top = -300.0, mean = 0.0, before = 1.0e-30, after = 1.0e-30;
        int n = 0;
        for (int b = 0; b < Partials::kLow; ++b) top = std::max (top, db[(size_t) b] = 10.0 * std::log10 (parts_.energy (b) + 1.0e-30));
        for (double x : db) if (x > top - 30.0) { mean += x; ++n; }
        for (size_t b = 0; b < db.size(); ++b)
        {
            lift[b] = db[b] > top - 30.0 ? dsp::dbToGain (share_ * std::clamp (0.6 * (mean / std::max (n, 1) - db[b]), -12.0, 9.0)) : 1.0;
            before += parts_.energy ((int) b); after += lift[b] * lift[b] * parts_.energy ((int) b);
        }
        const double same = std::sqrt (before / after);
        for (int b = 0; b < kBands; ++b) band_[(size_t) b].want = same * (b < Partials::kLow ? lift[(size_t) b] : 1.0);
    }
    double window (double age) const noexcept { return shape_[(size_t) std::clamp ((int) std::lround (age * kShape), 0, kShape)]; }
    template <int Points>
    static void read (const Band& q, const Grain& g, double step, double w0, double w1, std::array<double, kChunk>& part) noexcept
    {
        const auto& kernel = GrainKernel<Points>::get(); // the cubic has no table
        const double slope = g.gain * (w1 - w0) / kChunk;
        double at = g.at, w = g.gain * w0;
        for (auto& p : part)
        {
            const int up = (int) at + 1;
            p += w * kernel.read (q.x + up - Points / 2, up - at);
            at += step; w += slope;
        }
    }
    static double sound (const float* x, int count, double at) noexcept
    {
        const double p = std::clamp (at, 8.0, count - 10.0);
        const int up = (int) p + 1;
        return Kernel<16>::get().read (x + up - 8, up - p);
    }
    double guide (const Band& q) const noexcept
    {
        if (q.fade >= 1.0) return sound (q.x, q.count, q.ref);
        const double w = q.fade * q.fade * (3.0 - 2.0 * q.fade);
        return w * sound (q.x, q.count, q.ref) + (1.0 - w) * sound (q.x, q.count, q.other);
    }
    void divide() noexcept // from here on the bands go their own ways
    {
        for (int b = 0; b < kBands; ++b)
        {
            auto& q = band_[(size_t) b];
            const bool slow = b < Partials::kLow;
            q.x = slow ? (parts_.empty (b) ? nullptr : parts_.low[(size_t) b].data()) : parts_.high.data();
            q.points = ! slow || parts_.top (b) > 2000.0 ? 16 : (parts_.top (b) > 1000.0 ? 8 : 4);
            // One period of the band's partial is enough to find its phase.
            q.reach = slow ? (int) (std::clamp (0.6 / parts_.strongest (b), 0.001, 0.012) * fs_ / q.by) + 1 : (int) (0.0012 * fs_);
            q.ref = q.other = start_ / q.by; q.fade = 1.0; q.gain = 1.0;
            q.due = (int) (kGrain * fs_ / (kOverlap * kChunk)) * b / kBands;
        }
        apart_ = true;
        level();
    }
    // Place near `wanted` where the sound goes on like it does at `here`: the best normalised
    // correlation over the window.
    static double beside (const Band& q, double here, double wanted) noexcept
    {
        const int window = q.window, reach = q.reach, a = std::clamp ((int) here, 0, q.count - window - 1);
        const int middle = std::clamp ((int) wanted, reach + 10, q.count - window - reach - 2);
        const auto product = [window] (const float* u, const float* v) noexcept
        {
            float s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
            for (int i = 0; i < window; i += 8)
            {
                s0 += u[i] * v[i];         s1 += u[i + 1] * v[i + 1]; s2 += u[i + 2] * v[i + 2]; s3 += u[i + 3] * v[i + 3];
                s4 += u[i + 4] * v[i + 4]; s5 += u[i + 5] * v[i + 5]; s6 += u[i + 6] * v[i + 6]; s7 += u[i + 7] * v[i + 7];
            }
            return (double) ((s0 + s1) + (s2 + s3)) + (double) ((s4 + s5) + (s6 + s7));
        };
        const float* x = q.x + a;
        const float* y = q.x + middle - reach - 1;
        double energy = product (y, y), before = -1.0, last = -1.0, top = -1.0e9, side[2] {};
        int best = middle;
        for (int k = -reach - 1; k <= reach + 1; ++k, ++y)
        {
            const double now = product (x, y) / std::sqrt (std::max (energy, 1.0e-16));
            // `last` belongs to the lag before this one: a peak if both sides are lower.
            if (k > -reach && last >= before && last >= now && last > top) { top = last; best = middle + k - 1; side[0] = before; side[1] = now; }
            before = last; last = now;
            energy += (double) y[window] * y[window] - (double) y[0] * y[0];
        }
        const double bend = side[0] - 2.0 * top + side[1], fine = top > -1.0e8 && bend < 0.0 ? 0.5 * (side[0] - side[1]) / bend : 0.0;
        return best + fine + (here - a);
    }
    void born (Band& q, double step, int chunks, double spread, double lean, dsp::Noise& noise) noexcept
    {
        Grain* free = nullptr;
        for (auto& g : q.grain) if (g.left <= 0) { free = &g; break; }
        const double u = noise.next(), v = noise.next();
        if (free == nullptr) return;                 // the speed has just changed: the next one will do
        const double run = chunks * kChunk * step, least = q.reach + 10.0, most = std::max (least, q.count - run - q.reach - 14.0);
        const double wanted = std::clamp (home_ / q.by - 0.5 * run + spread * 0.25 * q.count * (0.6 * lean + 0.4 * u), least, most);
        free->at = std::clamp (beside (q, q.ref, wanted), 8.0, std::max (8.0, q.count - run - 10.0));
        free->age = 0.0; free->step = 1.0 / chunks; free->left = chunks;
        free->gain = dsp::dbToGain (3.0 * spread * v);
    }

    std::vector<float> full_;
    Partials parts_;
    std::array<Band, kBands> band_ {};
    static constexpr int kShape = 2048;
    std::array<float, kShape + 1> shape_ {};
    double fs_ = 48000.0, home_ = 0.0, start_ = 0.0, share_ = 0.0;
    int samples_ = 19200, pad_ = 64;
    bool awake_ = false, apart_ = false;
};
} // namespace mr::delay
