#include "TurningHeads.h"

namespace mr::pitch
{
void TurningHeads::prepare (double sampleRate)
{
    fs_ = sampleRate; kernels_ = &ReadKernels::shared();
    divide_ = std::max (1, (int) std::lround (fs_ / 12000.0)); slowRate_ = fs_ / divide_;
    // The manual gives 16 kHz as the upper end of this mode.
    ceiling_[0].lowpass (fs_, 16000.0, 0.5412); ceiling_[1].lowpass (fs_, 16000.0, 1.3066);
    calm_[0].lowpass (fs_, 1100.0, 0.5412); calm_[1].lowpass (fs_, 1100.0, 1.3066); rumble_.highpass (fs_, 24.0, 0.7071);
    every_ = std::max (1, (int) (0.003 * slowRate_)); window_ = (int) (0.018 * slowRate_);
    shortest_ = std::max (4, (int) (slowRate_ / 1400.0)); longest_ = (int) (slowRate_ / 29.0) + 2;
    past_.prepare ((int) (0.16 * fs_)); slow_.prepare (2 * longest_ + window_ + 16);
    curve_.assign ((size_t) longest_ + 4, 0.0f);
    picks_.prepare (fs_);
    base_ = 0.004 * fs_;
    reset();
}

void TurningHeads::reset() noexcept
{
    for (auto& f : ceiling_) f.reset();
    for (auto& f : calm_) f.reset();
    rumble_.reset(); past_.reset(); slow_.reset(); picks_.reset();
    std::fill (curve_.begin(), curve_.end(), 0.0f);
    period_ = 0.009 * fs_; clarity_ = 0.0; lead_ = base_; jumped_ = 0.0; soft_ = 0; softLength_ = 1; count_ = look_ = 0; way_ = 0.0;
    apart_ = travel_ = period_;
}

// The period of what was played last.
void TurningHeads::listen() noexcept
{
    const float* x = slow_.newest();
    double here = 1.0e-9, there = 0.0;
    for (int n = 0; n < window_; ++n) here += (double) x[-n] * x[-n];
    if (here < 1.0e-8 * window_) { clarity_ = 0.0; return; }
    for (int n = 0; n < window_; ++n) there += (double) x[-n - shortest_ + 1] * x[-n - shortest_ + 1];
    float highest = 0.0f;
    for (int lag = shortest_ - 1; lag <= longest_ + 1; ++lag)
    {
        const float* y = x - lag; float xy = 0.0f;
        for (int n = 0; n < window_; ++n) xy += x[-n] * y[-n];
        const float v = (float) (2.0 * xy / (here + there + 1.0e-9));
        curve_[(size_t) lag] = v;
        if (lag >= shortest_ && lag <= longest_) highest = std::max (highest, v);
        there += (double) x[-window_ - lag] * x[-window_ - lag] - (double) y[0] * y[0];
    }
    // The hill around lag 0 is not a note: the curve has to come down first.
    int lag = shortest_; while (lag < longest_ && curve_[(size_t) lag] > 0.35f * highest && curve_[(size_t) lag] <= curve_[(size_t) lag - 1]) ++lag;
    float best = 0.0f; for (int k = lag; k <= longest_; ++k) best = std::max (best, curve_[(size_t) k]);
    for (; lag <= longest_; ++lag)
    {
        const float l = curve_[(size_t) lag - 1], m = curve_[(size_t) lag], r = curve_[(size_t) lag + 1];
        if (m < 0.9f * best || m < l || m < r) continue;
        clarity_ = m;
        if (m > 0.55f) { const double bend = l - 2.0 * m + r; period_ = divide_ * (lag + (bend < -1.0e-9 ? std::clamp (0.5 * (l - r) / bend, -0.5, 0.5) : 0.0)); }
        return;
    }
    clarity_ = 0.0;
}

// The next hand-over: how far the other head stands from the leading one, and how long it takes.
void TurningHeads::turn() noexcept
{
    way_ = 0.0;
    const double side = speed_ > 1.0 ? 1.0 : -1.0;                       // a fast head goes back into the past, a slow one comes nearer
    double apart = period_ * std::ceil (0.005 * fs_ / period_);
    const float* x = past_.newest(); const int window = (int) (0.005 * fs_), here = (int) lead_;
    const auto same = [&] (int d)
    {
        if (d < 1 || d + window >= past_.size()) return -1.0e9;
        float xy = 0.0f, yy = 1.0e-9f; const float *a = x - here, *b = x - d;
        for (int n = 0; n < window; n += 2) { xy += a[-n] * b[-n]; yy += b[-n] * b[-n]; }
        return (double) xy / std::sqrt ((double) yy);
    };
    const int guess = here + (int) std::lround (side * apart), reach = 2 + (int) (0.006 * apart);
    if (clarity_ > 0.55 && guess - reach > 1)
    {
        double top = -1.0e9; int place = guess;
        for (int d = guess - reach; d <= guess + reach; ++d) { const double s = same (d); if (s > top) { top = s; place = d; } }
        const double l = same (place - 1), r = same (place + 1), bend = l - 2.0 * top + r;
        const double fine = place - here + (bend < -1.0e-12 && l <= top && r <= top ? std::clamp (0.5 * (l - r) / bend, -0.5, 0.5) : 0.0);
        apart = std::abs (fine);
    }
    apart_ = side * apart; travel_ = apart;
}

double TurningHeads::process (double x) noexcept
{
    const double v = ceiling_[1].process (ceiling_[0].process (x));
    past_.push ((float) v);
    const double c = calm_[1].process (calm_[0].process (rumble_.process (x)));
    if (++count_ >= divide_) { count_ = 0; slow_.push ((float) c); if (++look_ >= every_) { look_ = 0; listen(); } }

    const double drift = 1.0 - speed_;
    const auto& kernel = kernels_->forSpeed (speed_);
    const double floor = kernel.taps / 2 + 2.0;
    lead_ += drift; jumped_ += drift;
    if (picks_.push (x))
    {
        // A new note is heard from its beginning.
        jumped_ = lead_; softLength_ = soft_ = (int) (0.0015 * fs_); lead_ = std::max (base_, floor); way_ = 0.0;
    }
    const double most = past_.size() - kernel.taps - 4.0;
    if (std::abs (drift) > 1.0e-9)
    {
        if (way_ <= 0.0)
        {
            // Slow: wait until there is room in front. Fast: at once, and quickly when there is little left.
            const double least = std::max (base_, floor);
            if (drift < 0.0 || lead_ - period_ * std::ceil (0.005 * fs_ / period_) > least)
            {
                turn();
                if (drift < 0.0) travel_ = std::clamp (lead_ - floor, 8.0, travel_);
                way_ = 1.0e-9;
            }
        }
        if (way_ > 0.0)
        {
            way_ += std::abs (drift) / travel_;
            // Turned round while handing over: the other head is on the wrong side, but it is as good as the leading one.
            if (way_ >= 1.0) { lead_ += apart_; way_ = 0.0; }
        }
    }
    const float* now = past_.newest();
    const auto read = [&] (double d) { return ReadKernels::read (kernel, now, std::clamp (d, floor - 1.0, most)); };
    double y = read (lead_);
    if (way_ > 0.0)
    {
        const double s = std::sin (0.5 * kPi * std::min (way_, 1.0)), in = s * s;
        y += in * (read (lead_ + apart_) - y);
    }
    if (soft_ > 0) { const double t = (double) soft_-- / (softLength_ + 1); y += t * (read (jumped_) - y); }
    return y;
}
} // namespace mr::pitch
