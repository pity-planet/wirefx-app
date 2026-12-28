#pragma once
// Reads a line backwards, one stretch after the other. A reader starts at what was
// written last and walks towards the past while the pen goes on, so a sound that is
// `a` old when the stretch begins is heard `a` later. Shared by the backward echoes.

#include "Lines.h"

namespace mr::delay
{
class Backward
{
public:
    void prepare (double fs) noexcept { fs_ = fs; clear(); }
    void clear() noexcept
    {
        for (auto& r : readers_) r = {};
        newest_ = 0; left_ = 0; fade_ = 1.0; likeness_ = 1.0; turns_ = 0;
    }
    // Length of the stretches from the next one on.
    void length (double samples) noexcept { length_ = std::max (64, (int) std::lround (samples)); }
    // Leaves out this many of the newest samples when a stretch begins.
    void hold (int samples) noexcept { hold_ = samples; }
    // How much of what is read comes back into the line, 0 to 1. Edges at equal power lift a
    // wave wherever the stretches happen to agree; round a loop that would add up. The more
    // comes back, the more the edges add up to one instead.
    void loop (double share) noexcept { even_ = share * share; }
    // How far back a reader can be at the end, for the size of the line.
    static double reach (double samples, double fs) noexcept { return 2.0 * samples * (1.0 + kOverlap) + 2.0 * 0.0135 * fs + 64.0; }

    // One sample goes by, before the lines are written. True when a new stretch begins. `now`: it begins here.
    bool step (const Line& a, const Line& b, bool now) noexcept
    {
        for (auto& r : readers_) if (r.gain > 0.0) r.delay += 2;
        const bool begins = now || --left_ <= 0;
        if (begins)
        {
            const Reader& old = readers_[newest_];
            int overlap = std::max (32, (int) (kOverlap * length_));
            if (now) overlap = std::min (overlap, (int) (0.030 * fs_)); // is over before the next attack can be heard
            const int start = hold_ + match (a, b, old.gain > 0.0 ? old.delay : -1, overlap);
            for (auto& r : readers_) { r.from = r.gain; }
            newest_ = (newest_ + 1) % readers_.size();
            readers_[newest_] = { start, 0.0, 0.0, ++turns_ & 1 };
            fade_ = 0.0; speed_ = 1.0 / overlap; left_ = length_;
        }
        if (fade_ < 1.0)
        {
            // Cosine edges that add up to one where the two stretches meet in the same
            // phase, and to equal power where they have nothing to do with each other.
            fade_ = std::min (1.0, fade_ + speed_);
            const double in = 0.5 - 0.5 * std::cos (kPi * fade_), out = 1.0 - in, norm = dsp::lerp (1.0 / std::sqrt (in * in + out * out + 2.0 * likeness_ * in * out), 1.0, even_);
            for (size_t k = 0; k < readers_.size(); ++k) readers_[k].gain = k == newest_ ? in * norm : (fade_ >= 1.0 ? 0.0 : readers_[k].from * out * norm);
        }
        return begins;
    }
    // Everything that sounds; `ahead` moves the reading place, in samples.
    double read (const Line& l, double ahead) const noexcept { return read (l, ahead, 0) + read (l, ahead, 1); }
    // Only every other stretch.
    double read (const Line& l, double ahead, int side) const noexcept
    {
        double y = 0.0;
        for (const auto& r : readers_)
        {
            if (r.gain <= 0.0 || r.side != side) continue;
            const double d = r.delay + ahead;
            y += r.gain * (ahead == 0.0 || d < Line::kNearest ? l.at ((int) d) : l.read (d));
        }
        return y;
    }
    // Everything that sounds, but nothing that was written more than `age` samples ago; its beginning is `soft` samples long.
    double since (const Line& l, int age, double soft) const noexcept
    {
        double y = 0.0;
        for (const auto& r : readers_) if (r.gain > 0.0 && r.delay < age) y += r.gain * std::min (1.0, (double) (age - r.delay) / soft) * l.at (r.delay);
        return y;
    }
    int turns() const noexcept { return turns_; }

private:
    static constexpr double kOverlap = 0.12;
    struct Reader { int delay = 0; double gain = 0.0, from = 0.0; int side = 0; };

    // Where a new reader starts so that its wave goes on where the old one leaves off: up
    // to one period of 75 Hz back. In silence, and where nothing fits, it is 0.
    int match (const Line& a, const Line& b, int old, int overlap) noexcept
    {
        likeness_ = 1.0;
        if (old < 0) return 0;
        const int stride = std::max (1, (int) (fs_ / 8000.0)), points = std::min (overlap, (int) (0.012 * fs_)) / stride;
        const int coarse = std::max (1, (int) (fs_ / 16000.0)), range = (int) (fs_ / 75.0);
        const auto at = [&] (int delay) { return a.at (delay) + b.at (delay); };
        std::array<double, 128> was;
        const int count = std::min (points, (int) was.size());
        double aa = 1.0e-14;
        for (int k = 0; k < count; ++k) { was[(size_t) k] = at (old + k * stride); aa += was[(size_t) k] * was[(size_t) k]; }
        const auto likeness = [&] (int start)
        {
            double ab = 0.0, bb = 1.0e-14;
            for (int k = 0; k < count; ++k) { const double v = at (hold_ + start + k * stride); ab += was[(size_t) k] * v; bb += v * v; }
            return ab / std::sqrt (aa * bb);
        };
        // The shortest way that is nearly as good as the best one.
        double top = -1.0;
        int best = 0;
        for (int s = 0; s <= range; s += coarse)
        {
            const double v = likeness (s);
            if (v > top + 0.02) { top = v; best = s; }
        }
        for (int s = std::max (0, best - coarse); s <= best + coarse; ++s) if (const double v = likeness (s); v > top) { top = v; best = s; }
        likeness_ = std::clamp (top, 0.0, 1.0);
        return top > 0.1 ? best : 0;
    }

    std::array<Reader, 3> readers_ {};
    size_t newest_ = 0;
    int length_ = 4800, left_ = 0, hold_ = 0, turns_ = 0;
    double fs_ = 48000.0, fade_ = 1.0, speed_ = 0.01, likeness_ = 1.0, even_ = 0.0;
};
} // namespace mr::delay
