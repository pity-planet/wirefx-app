#pragma once
// Memory of the early digital units. It is filled at the converter's own rate, and
// what is stored comes out at the speed the clock has when it is read.
//
// Every word carries the place it was written at. Places count passes through the
// memory: the clock moves on by 1 / time per second, and a word leaves when it has
// come one pass further. A clock that swings or a time that moves therefore bends
// what is already inside, for one pass.

#include "Lines.h"

#include <cstdint>

namespace mr::delay
{
// What a step at any instant between two samples lacks when it is drawn on the
// sample grid: the difference to a step whose spectrum ends below half the rate.
class StepShape
{
public:
    static constexpr int kPoints = 32, kPlaces = 512, kAhead = kPoints / 2; // it begins this many samples early
    static const StepShape& get() { static const StepShape s; return s; }

    // A step of `jump` at the fraction `t` (above 0, up to 1) of the interval that ends
    // with the present sample. `ring[at]` is the sample kAhead before the present one.
    void add (std::array<double, 64>& ring, size_t at, double t, double jump) const noexcept
    {
        const double p = t * kPlaces;
        const int i = std::min ((int) p, kPlaces - 1);
        const double f = p - i;
        const float* a = table_.data() + (size_t) i * kPoints;
        const float* b = a + kPoints;
        for (size_t j = 0; j < (size_t) kPoints; ++j) ring[(at + j) & 63] += jump * (a[j] + f * (b[j] - a[j]));
    }

private:
    StepShape()
    {
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= x / (2.0 * k); s += t * t; } return s; };
        // Running sum of a windowed sine kernel at 512 places per sample.
        constexpr int half = kPoints / 2, cells = kPoints * kPlaces;
        std::vector<double> sum ((size_t) cells + 1, 0.0);
        for (int i = 0; i < cells; ++i)
        {
            const double u = (i + 0.5) / kPlaces - half, r = u / half;
            sum[(size_t) i + 1] = sum[(size_t) i] + std::sin (kPi * u) / (kPi * u) * bessel (9.0 * std::sqrt (1.0 - r * r));
        }
        table_.resize ((size_t) (kPlaces + 1) * kPoints);
        for (int i = 0; i <= kPlaces; ++i)
            for (int j = 0; j < kPoints; ++j)
                table_[(size_t) (i * kPoints + j)] = (float) (sum[(size_t) ((j + 1) * kPlaces - i)] / sum[(size_t) cells] - (j >= half ? 1.0 : 0.0));
    }
    std::vector<float> table_;
};

class Words
{
public:
    static constexpr double kIn = 7.0;                       // samples between the input and the newest place
    static constexpr double kAhead = StepShape::kAhead;      // samples held() has to look ahead for its edges
    static constexpr int kNearest = 17;                      // words that have to lie behind the reading place

    void prepare (double words)
    {
        Kernel<16>::get(); Kernel<kPoints>::get(); StepShape::get();
        size_t n = 128;
        while ((double) n < words + 2 * kPoints) n <<= 1;
        data_.assign (n + kPoints, 0.0f);
        place_.assign (n, 0.0);
        mask_ = n - 1;
        clear();
    }
    void clear() noexcept
    {
        std::fill (data_.begin(), data_.end(), 0.0f);
        in_.fill (0.0f); raw_.fill (0.0); edge_.fill (0.0);
        pos_ = phase_ = last_ = place_[0] = 0.0; pen_ = read_ = step_ = 0; now_ = 0; follows_ = false;
    }
    double position() const noexcept { return pos_; }

    // One sample of the host: the clock ticks `words` times and the medium moves on by
    // `step` passes. The input is sampled at the instants of the ticks, without a filter;
    // `code` turns each sample into what is stored.
    template <typename Code>
    void write (double x, double words, double step, Code&& code) noexcept
    {
        for (size_t k = 0; k + 1 < 16; ++k) in_[k] = in_[k + 1]; // sixteen values: cheaper than a ring
        in_[15] = (float) x;
        double at = (1.0 - phase_) / words;
        const double gap = 1.0 / words;
        while (at <= 1.0 + 1.0e-12)
        {
            const double v = at > 1.0 - 1.0e-9 ? (double) in_[8] : Kernel<16>::get().read (in_.data(), 1.0 - at);
            const size_t i = (size_t) ++pen_ & mask_;
            data_[i] = (float) code (v);
            if (i < (size_t) kPoints) data_[mask_ + 1 + i] = data_[i];
            place_[i] = pos_ + at * step;
            at += gap;
        }
        phase_ = 1.0 - (at - 1.0) * words;
        pos_ += step;
    }

    // What has come `distance` passes further, as a band-limited line through the words.
    double smooth (double distance) noexcept
    {
        const double c = pos_ - distance;
        const int64_t newest = pen_ - kNearest, oldest = std::max<int64_t> (1, pen_ - (int64_t) mask_ + 2 * kPoints);
        if (newest <= oldest || c < place (oldest)) return 0.0;
        int64_t i = std::clamp (read_, oldest, newest);
        while (i < newest && place (i + 1) <= c) ++i;
        while (i > oldest && place (i) > c) --i;
        read_ = i;
        const double a = place (i), b = place (i + 1), f = b > a ? std::clamp ((c - a) / (b - a), 0.0, 1.0) : 0.0;
        if (f < 1.0e-6) return at (i);                       // on a word: nothing to fill in, and nothing lost
        if (f > 1.0 - 1.0e-6) return at (i + 1);
        return Kernel<kPoints>::get().read (data_.data() + ((size_t) (i + 1 - kPoints / 2) & mask_), 1.0 - f);
    }

    // The same as steps: every word is held until the clock ticks again. The edges lie
    // half way between the places, so the steps are not late. The steps keep the images
    // of the converter; what would fold at the host's rate is left out.
    double held (double distance) noexcept
    {
        const double c = pos_ - distance;
        const int64_t oldest = std::max<int64_t> (0, pen_ - (int64_t) mask_ + 2 * kPoints);
        const auto edge = [this] (int64_t k) { return 0.5 * (place (k) + place (k + 1)); };
        now_ = (now_ + 1) & 63;
        edge_[(now_ + 31) & 63] = 0.0;                       // the place furthest ahead has just become free
        if (! follows_ || step_ < oldest || step_ > pen_)
        {
            step_ = std::clamp (step_, oldest, pen_);
            while (step_ < pen_ && edge (step_) <= c) ++step_;
            follows_ = true;
        }
        for (int crossed = 0; step_ < pen_; ++crossed)
        {
            const double e = edge (step_);
            if (e > c) break;
            const double jump = at (step_ + 1) - at (step_);
            // A clock that runs hundreds of times too fast makes noise anyway.
            if (jump != 0.0 && crossed < 6) StepShape::get().add (edge_, now_, c > last_ ? std::clamp ((e - last_) / (c - last_), 1.0e-9, 1.0) : 1.0, jump);
            ++step_;
        }
        last_ = c;
        raw_[now_] = at (step_);
        return raw_[(now_ - StepShape::kAhead) & 63] + edge_[now_];
    }
    void rest() noexcept { follows_ = false; edge_.fill (0.0); raw_.fill (0.0); } // held() is not called for a while

private:
    static constexpr int kPoints = 32;
    double place (int64_t i) const noexcept { return place_[(size_t) i & mask_]; }
    double at (int64_t i) const noexcept    { return data_[(size_t) i & mask_]; }

    std::vector<float> data_ = std::vector<float> (128 + kPoints, 0.0f);
    std::vector<double> place_ = std::vector<double> (128, 0.0);
    std::array<float, 16> in_ {};
    std::array<double, 64> raw_ {}, edge_ {};
    size_t mask_ = 127, now_ = 0;
    int64_t pen_ = 0, read_ = 0, step_ = 0;
    double pos_ = 0.0, phase_ = 0.0, last_ = 0.0;
    bool follows_ = false;
};
} // namespace mr::delay
