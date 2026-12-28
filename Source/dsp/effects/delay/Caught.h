#pragma once
// For blocks that catch a piece of what is played: a memory that always listens, the
// piece taken out of it, and the switch between the live sound and the caught one.

#include "Lines.h"

#include <cstring>

namespace mr::delay
{
// Stereo ring that is written all the time.
class Listener
{
public:
    void prepare (int samples)
    {
        size_t n = 64; while ((int) n < samples) n <<= 1;
        for (auto& d : data_) d.assign (n, 0.0f);
        w_ = 0;
    }
    void clear() noexcept { for (auto& d : data_) std::fill (d.begin(), d.end(), 0.0f); w_ = 0; }
    void write (float l, float r) noexcept { data_[0][w_] = l; data_[1][w_] = r; w_ = (w_ + 1) & (data_[0].size() - 1); }
    // The last `count` samples, oldest first.
    void copy (int channel, int count, float* to) const noexcept
    {
        const auto& d = data_[(size_t) channel];
        const size_t from = (w_ - (size_t) count) & (d.size() - 1), first = std::min ((size_t) count, d.size() - from);
        std::memcpy (to, d.data() + from, first * sizeof (float));
        std::memcpy (to + first, d.data(), ((size_t) count - first) * sizeof (float));
    }

private:
    std::array<std::vector<float>, 2> data_ { std::vector<float> (64, 0.0f), std::vector<float> (64, 0.0f) };
    size_t w_ = 0;
};

// A piece that ends where the switch was pressed. Place 0 is its first sample; readers
// may run over both ends by `margin` samples.
class Piece
{
public:
    void prepare (int longest, int margin)
    {
        margin_ = margin + 16;
        for (auto& d : data_) d.assign ((size_t) (longest + 2 * margin_), 0.0f);
    }
    void take (const Listener& from, int length) noexcept
    {
        length_ = length; after_ = 0;
        for (int c = 0; c < 2; ++c)
        {
            float* d = data_[(size_t) c].data();
            from.copy (c, length + margin_, d);
            std::memset (d + length + margin_, 0, (size_t) margin_ * sizeof (float));
        }
    }
    // The sound after the switch, for the end of the first step.
    void follow (float l, float r) noexcept
    {
        if (after_ >= margin_) return;
        const auto n = (size_t) (margin_ + length_ + after_++);
        data_[0][n] = l; data_[1][n] = r;
    }
    int length() const noexcept { return length_; }
    double read (int channel, double place) const noexcept
    {
        const double p = std::clamp (place + margin_, 8.0, length_ + 2.0 * margin_ - 9.0), up = std::ceil (p);
        const float* d = data_[(size_t) channel].data() + (int) up;
        return up == p ? (double) *d : Kernel<16>::get().read (d - 8, up - p);
    }
    float at (int channel, int place) const noexcept { return data_[(size_t) channel][(size_t) std::clamp (place + margin_, 0, length_ + 2 * margin_ - 1)]; }

private:
    std::array<std::vector<float>, 2> data_;
    int length_ = 0, margin_ = 16, after_ = 0;
};

// Straight line from here to there.
class Ramp
{
public:
    void prepare (double fs, double ms) noexcept { step_ = 1000.0 / (ms * fs); }
    void to (double target, bool now) noexcept { target_ = target; if (now) value_ = target; }
    double value() const noexcept { return value_; }
    double next() noexcept
    {
        value_ = value_ < target_ ? std::min (target_, value_ + step_) : std::max (target_, value_ - step_);
        return value_;
    }

private:
    double step_ = 0.01, value_ = 0.0, target_ = 0.0;
};

// What the hold effects of this family do with the live sound while they are on.
enum class Operation { muteAll, dryKill, normal };
inline ParamSpec operationParam (int def) { return choiceParam ("operation", "Operation", { "Mute All", "Dry Kill", "Normal" }, def); }
inline ParamSpec holdParam()              { return switchParam ("hold", "Hold", false); }
inline ParamSpec effectParam (double def) { return decibelParam ("effect", "Effect Level", -60.0, 12.0, def); }
} // namespace mr::delay
