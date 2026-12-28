#include "BandSplicer.h"

namespace mr::pitch
{
namespace
{
constexpr double kEdges[BandSplicer::kBands - 1] { 120.0, 190.0, 290.0, 430.0, 640.0, 950.0, 1450.0, 2300.0, 4000.0 };
constexpr double kTop = SlowRoom::kTop;         // both manuals give this as the upper end
} // namespace

void BandSplicer::prepare (double sampleRate)
{
    fs_ = sampleRate;
    room_.prepare (fs_); divide_ = room_.divide(); rate_ = fs_ / divide_;
    kernels_ = &ReadKernels::shared();
    for (int c = 0; c < kCuts; ++c)
    {
        for (auto& f : cuts_[(size_t) c].low) f.lowpass (rate_, kEdges[c], std::sqrt (0.5));
        for (auto& f : cuts_[(size_t) c].high) f.highpass (rate_, kEdges[c], std::sqrt (0.5));
        for (int b = 0; b < kBands; ++b) level_[(size_t) b][(size_t) c].allpass (rate_, kEdges[c], std::sqrt (0.5));
    }
    for (int b = 0; b < kBands; ++b)
    {
        Band& band = bands_[(size_t) b];
        const double bottom = b == 0 ? 31.0 : kEdges[b - 1], top = b == kCuts ? kTop : kEdges[b];
        band.top = top;
        // Long enough for a whole period of the lowest string and for the beat of two neighbours, short where picks are heard.
        band.reach = rate_ * std::clamp (7.2 / bottom, 0.018, 0.060);
        band.window = (int) (rate_ * std::clamp (3.0 / bottom, 0.004, 0.026));
        band.stride = std::max (1, (int) (rate_ / (7.0 * top)));
        band.stride = std::max (band.stride, (band.window + kPoints - 1) / kPoints);
        band.slow = (int) (rate_ * std::clamp (2.5 / bottom, 0.003, 0.012));
        band.past.prepare ((int) (rate_ * 0.24));
    }
    picks_.prepare (rate_);
    // Both filters, and what the cuts above 600 Hz add.
    fixed_ = room_.delay() + 0.0009 * fs_;
    place();
    reset();
}

void BandSplicer::reset() noexcept
{
    room_.reset(); picks_.reset();
    for (auto& c : cuts_) { for (auto& f : c.low) f.reset(); for (auto& f : c.high) f.reset(); }
    for (auto& b : level_) for (auto& f : b) f.reset();
    for (auto& b : bands_) { b.past.reset(); b.at = b.old = base_; b.fade = 0; b.length = 1; b.match = 1.0; b.loud = 0.0f; }
    splices_ = 0;
}

// Moves the head of a band to the place between two delays where the sound goes on best.
void BandSplicer::splice (int index, double from, double to, double fallback, int length) noexcept
{
    Band& b = bands_[(size_t) index];
    const float* x = b.past.newest();
    const int stride = b.stride, points = std::min (kPoints, b.window / stride), room = b.past.size() - b.window - 4;
    from = std::clamp (from, 1.0, (double) room); to = std::clamp (to, from, (double) room);

    // What sounds now, from this band and from both of its neighbours.
    std::array<float, kPoints> now {}, own {};
    double energy = 1.0e-12;
    const auto listen = [&] (const Band& o, float share, std::array<float, kPoints>& into)
    {
        const double place = std::clamp (o.at, 1.0, (double) room);
        const int whole = (int) place; const float part = (float) (place - whole);
        const float* y = o.past.newest() - whole;
        for (int n = 0; n < points; ++n) { const float* p = y - n * stride; into[(size_t) n] += share * (p[0] + part * (p[-1] - p[0])); }
    };
    listen (b, 1.0f, own);
    now = own;
    if (index > 0) listen (bands_[(size_t) index - 1], 3.0f, now);        // the lower one leads
    if (index < kCuts) listen (bands_[(size_t) index + 1], 1.5f, now);
    for (int n = 0; n < points; ++n) energy += (double) own[(size_t) n] * own[(size_t) n];

    // As good as it gets, and among equals the longer way.
    const double span = std::max (to - from, 1.0);
    const auto score = [&] (int delay, const std::array<float, kPoints>& with, double& size)
    {
        const float* y = x - delay; float xy = 0.0f, yy = 1.0e-12f;
        for (int n = 0; n < points; ++n) { const float v = y[-n * stride]; xy += v * with[(size_t) n]; yy += v * v; }
        size = yy;
        return (double) xy / std::sqrt ((double) yy);
    };
    const double root = std::sqrt (energy);
    double best = -1.0e30, size = 0.0; int place = (int) std::lround (fallback);
    for (int d = (int) std::ceil (from); d <= (int) to; d += stride)
    {
        const double away = std::abs (d - b.at) / (std::abs (d - b.at) + span);
        const double s = score (d, now, size) + 0.04 * root * away;
        if (s > best) { best = s; place = d; }
    }
    if (stride > 1)
    {
        const int middle = place; best = -1.0e30;
        for (int d = std::max (1, middle - stride); d <= middle + stride; ++d) { const double s = score (d, now, size); if (s > best) { best = s; place = d; } }
    }
    double goal = place;
    if (place > 1)
    {
        const double l = score (place - 1, now, size), m = score (place, now, size), r = score (place + 1, now, size), bend = l - 2.0 * m + r;
        if (bend < -1.0e-12 && l <= m && r <= m) goal += std::clamp (0.5 * (l - r) / bend, -0.5, 0.5);
    }
    if (index > 0)
    {
        // The border with the band below: a partial on it has to arrive in both at the same moment. What is missing is made good
        // in steps of no more than an eighth of a turn at the upper edge, one with each splice, and nobody hears it.
        std::array<float, kPoints> under {};
        listen (bands_[(size_t) index - 1], 1.0f, under);
        const int half = (int) (0.5 * rate_ / kEdges[index - 1]), here = (int) std::lround (goal), hop = std::max (1, half / 12);
        double top = 0.0; int shift = 0;
        for (int s = -half; s <= half; s += hop) { if (here + s < 1) continue; const double v = score (here + s, under, size); if (v > top) { top = v; shift = s; } }
        // Only what really cancels: a border that is nearly in step is left alone.
        const double as = score (here, under, size), step = rate_ / (8.0 * b.top);
        if (as < 0.6 * top) { goal = std::max (1.0, goal + std::clamp ((double) shift, -step, step)); place = std::max (1, (int) std::lround (goal)); }
    }
    b.match = std::clamp (score (place, own, size) / root, 0.0, 1.0);
    b.old = b.at; b.at = goal;
    b.length = std::max (length, 2); b.fade = b.length;
    ++splices_;
}

double BandSplicer::low (double x, bool picked) noexcept
{
    // The bands. Each cut takes the lowest part away from what the ones before it left.
    double rest = x;
    for (int b = 0; b < kBands; ++b)
    {
        double v = rest;
        if (b < kCuts)
        {
            Cut& c = cuts_[(size_t) b];
            v = c.low[1].process (c.low[0].process (rest));
            rest = c.high[1].process (c.high[0].process (rest));
            for (int k = b + 1; k < kCuts; ++k) v = level_[(size_t) b][(size_t) k].process (v);
        }
        bands_[(size_t) b].past.push ((float) v);
    }

    const double drift = 1.0 - speed_;                      // > 0: the heads fall behind
    const auto& kernel = kernels_->forSpeed (1.0);
    const double floor = kernel.taps / 2 + 1.0, base = std::max (base_, floor + 1.0);
    double sum = 0.0;
    // All heads at once: a band that looks for its place compares them.
    for (auto& b : bands_) { b.at += drift; if (b.fade > 0) b.old += drift; }
    for (int i = 0; i < kBands; ++i)
    {
        Band& b = bands_[(size_t) i];
        if (picked)
        {
            // All start again from the same place, and in step.
            if (std::abs (b.at - base) > 1.0e-6) { b.old = b.at; b.at = base; b.length = b.fade = (int) (0.0025 * rate_); b.match = 0.0; ++splices_; }
        }
        else if (b.fade == 0 && b.at > base + b.reach) splice (i, base, b.at - 0.3 * b.reach, base, b.slow);

        double y = ReadKernels::read (kernel, b.past.newest(), std::max (b.at, floor));
        if (b.fade > 0)
        {
            const double t = (double) (b.length - b.fade + 1) / (b.length + 1), in = 0.5 - 0.5 * std::cos (kPi * t), out = 1.0 - in;
            y = (in * y + out * ReadKernels::read (kernel, b.past.newest(), std::max (b.old, floor))) / std::sqrt (in * in + out * out + 2.0 * in * out * b.match);
            --b.fade;
        }
        sum += y;
    }
    return sum;
}

} // namespace mr::pitch
