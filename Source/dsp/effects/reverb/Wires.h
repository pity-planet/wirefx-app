#pragma once
// Elementary parts for springs that are built one by one: the way to a low rate and back,
// a wire that remembers, a row of all-passes that turns a click into a chirp, and what a
// wire loses. How a pan joins them is its own affair; no structure lives in here.

#include "Block.h"

namespace mr::reverb::wire
{
// From the host's rate to the one nearest above `least`, and from there back for each output.
template <int Outs>
class LowRate
{
public:
    void prepare (double fs, double least = 11000.0) noexcept { stages_ = 0; while (stages_ < 4 && fs / (double) (2 << stages_) >= least) ++stages_; rate_ = fs / (double) (1 << stages_); clear(); measure (fs); clear(); }
    // How late low tones come back from the way there and back, in samples of the host.
    double lag() const noexcept { return lag_; }
    void clear() noexcept
    {
        for (auto& row : sharp_) row.reset();
        for (auto& row : soft_) for (auto& h : row) h.reset();
        gather_.fill (0.0f); for (auto& p : play_) p.fill (0.0f);
        at_ = 0;
    }
    double rate() const noexcept { return rate_; }
    // Heard before anything is fed: one sample of every output.
    float next (int out) const noexcept { return play_[(size_t) out][(size_t) at_]; }
    // `x` at the host's rate. True when `slow` holds a new sample; the answers go into give().
    bool feed (float x, float& slow) noexcept
    {
        gather_[(size_t) at_] = x;
        if (++at_ < 1 << stages_) return false;
        at_ = 0;
        std::array<double, 16> v {};
        for (size_t i = 0; i < (size_t) 1 << stages_; ++i) v[i] = gather_[i];
        for (int s = stages_ - 1; s >= 0; --s)
            for (size_t i = 0; i < (size_t) 1 << s; ++i) v[i] = s == 0 ? sharp_[(size_t) Outs].down (v[2 * i], v[2 * i + 1]) : soft_[(size_t) Outs][(size_t) s].down (v[2 * i], v[2 * i + 1]);
        slow = (float) v[0];
        return true;
    }
    void give (int out, float y) noexcept
    {
        std::array<double, 16> v {}, w {}; v[0] = y;
        for (int s = 0; s < stages_; ++s)
        {
            for (size_t i = 0; i < (size_t) 1 << s; ++i)
                if (s == 0) sharp_[(size_t) out].up (v[i], w[2 * i], w[2 * i + 1]); else soft_[(size_t) out][(size_t) s].up (v[i], w[2 * i], w[2 * i + 1]);
            v = w;
        }
        for (size_t i = 0; i < (size_t) 1 << stages_; ++i) play_[(size_t) out][i] = (float) v[i];
    }

private:
    void measure (double fs) noexcept
    {
        const double w = 2.0 * kPi * 400.0 / fs; double re = 0.0, im = 0.0;
        for (int t = 0; t < 4096; ++t)
        {
            const double y = next (0); float slow;
            if (feed (t == 0 ? 1.0f : 0.0f, slow)) give (0, slow);
            re += y * std::cos (w * t); im -= y * std::sin (w * t);
        }
        lag_ = -std::atan2 (im, re) / w;
    }
    struct Sharp : dsp::HalfBand<12> { Sharp() : HalfBand (0.02) {} };
    struct Soft : dsp::HalfBand<5> { Soft() : HalfBand (0.13) {} };
    std::array<Sharp, (size_t) Outs + 1> sharp_;
    std::array<std::array<Soft, 4>, (size_t) Outs + 1> soft_;
    std::array<float, 16> gather_ {};
    std::array<std::array<float, 16>, (size_t) Outs> play_ {};
    double rate_ = 12000.0, lag_ = 0.0;
    int stages_ = 2, at_ = 0;
};

class Wire
{
public:
    void prepare (double longest) { size_t n = 64; while ((double) n < longest + 16.0) n <<= 1; data_.assign (n, 0.0f); mask_ = (uint32_t) n - 1; at_ = 0; }
    void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); }
    void push (float x) noexcept { data_[++at_ & mask_] = settled (x); }
    float at (int back) const noexcept { return data_[(at_ - (uint32_t) back) & mask_]; }
    float read (double back) const noexcept
    {
        const double d = std::clamp (back, 1.0, (double) mask_ - 4.0); const int i = (int) d; const float f = (float) (d - i);
        const float b = at (i); if (f == 0.0f) return b;
        const float a = at (i - 1), c = at (i + 1), e = at (i + 2), c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
private:
    std::vector<float> data_ = std::vector<float> (64, 0.0f);
    uint32_t mask_ = 63, at_ = 0;
};

// How far one pass through a coil is stretched: a row of equal all-passes, `Ways` rows side
// by side, each cut into `Per` pieces that run at the same time and hand over one sample later.
// Every section also loses `keep` per sample of its delay, so that a decay is the same for all tones.
template <int Ways, int Per, int Steps>
class Chirps
{
public:
    static constexpr int kLanes = Ways * Per, kSections = Per * Steps;
    static_assert (kLanes % 8 == 0);
    void clear() noexcept { for (auto& r : z1_) for (float& v : r) v = 0.0f; for (auto& r : z2_) for (float& v : r) v = 0.0f; for (float& v : hand_) v = 0.0f; }
    void set (int way, double angle, double radius, double keep) noexcept
    {
        const double k = -2.0 * radius * std::cos (angle), q = radius * radius;
        for (int l = way * Per; l < (way + 1) * Per; ++l) { q_[l] = (float) q; kg_[l] = (float) (k * keep); gg_[l] = (float) (keep * keep); qgg_[l] = (float) (q * keep * keep); }
    }
    void run (const float* in, float* out) noexcept
    {
        alignas (32) float x[kLanes];
        for (int l = 0; l < kLanes; ++l) x[l] = hand_[l];
        for (int w = 0; w < Ways; ++w) x[w * Per] = in[w];
        for (int s = 0; s < Steps; ++s)
        {
            float* const __restrict a = z1_[s]; float* const __restrict b = z2_[s];
            for (int l = 0; l < kLanes; ++l)
            {
                const float y = q_[l] * x[l] + a[l];
                a[l] = settled (kg_[l] * (x[l] - y) + b[l]);
                b[l] = settled (gg_[l] * x[l] - qgg_[l] * y);
                x[l] = y;
            }
        }
        for (int w = 0; w < Ways; ++w) out[w] = x[w * Per + Per - 1];
        for (int l = kLanes - 1; l > 0; --l) hand_[l] = x[l - 1];
    }
private:
    alignas (32) float q_[kLanes] {};
    alignas (32) float kg_[kLanes] {};
    alignas (32) float gg_[kLanes] {};
    alignas (32) float qgg_[kLanes] {};
    alignas (32) float z1_[Steps][kLanes] {};
    alignas (32) float z2_[Steps][kLanes] {};
    alignas (32) float hand_[kLanes] {};
};

// One stretch of wire, worked out: what the row and the plain delay have to be so that low
// tones need `samples` and those near the transition as much longer as in a real coil.
struct Stretch
{
    double samples = 400.0, angle = 2.0, radius = 0.6, plain = 300.0, keep = 1.0, held = 1.0; // held: of the plain part
    int sections = 48;
    static double section (double r, double a, double w) noexcept
    {
        const auto half = [&] (double b) { return (1.0 - r * r) / (1.0 + r * r - 2.0 * r * std::cos (w - b)); };
        return half (a) + half (-a);
    }
    // `chirp`: how much longer the slow tones take, 1 as in a coil.
    void fit (double wanted, double transition, double rate, int rows, int per, double chirp = 1.0) noexcept
    {
        samples = wanted; sections = rows; angle = 2.0 * kPi * std::min (transition / rate, 0.47);
        const double late = 1.30 * chirp * wanted / rows;
        double lo = 0.02, hi = 0.93;
        for (int i = 0; i < 40; ++i) { const double r = 0.5 * (lo + hi); (section (r, angle, 0.9 * angle) - section (r, angle, 0.0) < late ? lo : hi) = r; }
        radius = lo;
        plain = std::max (3.0, wanted - rows * section (radius, angle, 0.0) - (per - 1));
    }
    void last (double decaySamples) noexcept { keep = std::pow (10.0, -3.0 / decaySamples); held = std::pow (keep, plain); }
    double delay (double w) const noexcept { return plain + sections * section (radius, angle, w) + 0.0; }
};
} // namespace mr::reverb::wire
