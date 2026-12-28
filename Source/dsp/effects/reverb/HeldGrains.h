#pragma once
// A piece of the last moment that rings on: two overlapping stretches of it, each laid where its
// wave goes on from the other one, so that a low string keeps its pitch and its level. Used where
// a note has to stay while the next one is played: the swelling notes and the held air.

#include "../../core/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mr::reverb
{
class HeldGrains
{
public:
    void prepare (double fs, double seconds)
    {
        fs_ = fs; longest_ = length_ = (int) (seconds * fs); half_ = length_ / 4;
        size_t n = 1024; while ((double) n < length_ + 0.03 * fs) n <<= 1;
        for (auto& r : ring_) r.assign (n, 0.0f);
        for (auto& p : piece_) p.assign ((size_t) length_ + 8, 0.0f);
        clear();
    }
    void clear() noexcept
    {
        for (auto& r : ring_) std::fill (r.begin(), r.end(), 0.0f);
        for (auto& p : piece_) std::fill (p.begin(), p.end(), 0.0f);
        for (auto& v : voices_) v = {};
        w_ = 0; next_ = 0; left_ = 0; there_ = false; noise_ = dsp::Noise (0x71F3u);
    }
    void hear (float l, float r) noexcept { w_ = (w_ + 1) & (ring_[0].size() - 1); ring_[0][w_] = l; ring_[1][w_] = r; }
    // Keeps the last moment, without the newest `skipMs`, which may belong to the next note, and no more
    // of it than `seconds`, before which there was another note. Its fall is taken out, so that it stays even.
    void take (double skipMs, double seconds) noexcept
    {
        length_ = std::clamp ((int) (seconds * fs_), std::min (longest_, (int) (0.08 * fs_)), longest_); half_ = length_ / 4;
        const size_t mask = ring_[0].size() - 1, from = w_ - (size_t) (0.001 * skipMs * fs_) - (size_t) length_ - 7;
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < (size_t) length_ + 8; ++i) piece_[c][i] = ring_[c][(from + i) & mask];
        level();
        for (auto& v : voices_) v = {};
        // The first stretch starts where the piece looks like its own end, one or more periods earlier.
        const int start = match (length_ - (int) (0.017 * fs_), std::max (0, length_ - 2 * half_ - (int) (0.051 * fs_))) + (int) (0.017 * fs_);
        voices_[0] = { (double) std::clamp (start, 1, std::max (1, length_ - 2 * half_ - 4)), 0, true, true };
        next_ = 1; left_ = half_; there_ = true;
    }
    bool there() const noexcept { return there_; }
    // `speed` 1 is the pitch it was played at; 0.5 to 2.
    void play (float& l, float& r, double speed = 1.0) noexcept
    {
        l = r = 0.0f;
        if (! there_) return;
        speed = std::clamp (speed, 0.5, 2.0);
        if (--left_ <= 0)
        {
            const Voice& old = voices_[(size_t) (next_ ^ 1)];
            const int room = std::max (1, length_ - (int) (2.2 * half_ * speed) - (int) (0.034 * fs_) - 6);
            const int wanted = 1 + (int) (0.5 * (1.0 + noise_.next()) * room);
            voices_[(size_t) next_] = { (double) match ((int) old.at, wanted), 0, true, false };
            next_ ^= 1; left_ = half_;
        }
        for (auto& v : voices_)
        {
            if (! v.on) continue;
            const double t = (double) v.age / half_;                          // 0..2, highest at 1
            double w = 0.5 - 0.5 * std::cos (dsp::kPi * t);
            if (v.first && t < 1.0) w = std::min (1.0, v.age / (0.003 * fs_));
            // While the pitch is on its way up a stretch may run out of sound: it turns back one step then.
            if (v.at > length_ + 2) v.at -= 0.034 * fs_;
            const int i = std::max (1, (int) v.at); const float f = (float) (v.at - i), g = (float) w;
            l += g * read (piece_[0].data() + i, f); r += g * read (piece_[1].data() + i, f);
            v.at += speed;
            if (++v.age >= 2 * half_) v.on = false;
        }
    }

private:
    struct Voice { double at = 1.0; int age = 0; bool on = false, first = false; };
    static float read (const float* x, float f) noexcept
    {
        const float a = x[-1], b = x[0], c = x[1], e = x[2], c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    // The end of the piece sets the level; what came before it was louder by so much per second.
    void level() noexcept
    {
        double sum[2] { 1.0e-12, 1.0e-12 }; const int part = length_ / 2;
        for (const auto& p : piece_) for (int i = 0; i < 2 * part; ++i) sum[i / part] += (double) p[(size_t) i] * p[(size_t) i];
        const double fall = std::clamp (0.5 * std::log (sum[1] / sum[0]), -1.2, 0.0) / part, step = std::exp (-fall); double g = std::exp (fall * length_);
        for (int i = 0; i < length_; ++i) { piece_[0][(size_t) i] *= (float) g; piece_[1][(size_t) i] *= (float) g; g *= step; }
    }
    // The place from `wanted` up to one period of 30 Hz later whose wave looks most like the one at `old`.
    int match (int old, int wanted) const noexcept
    {
        constexpr int points = 80;
        const int stride = std::max (1, (int) (fs_ / 5000.0)), coarse = std::max (1, (int) (fs_ / 9000.0)), range = (int) (0.034 * fs_), last = length_ + 6;
        const auto at = [&] (int i) { return i >= 0 && i < last ? piece_[0][(size_t) i] + piece_[1][(size_t) i] : 0.0f; };
        std::array<float, points> was; for (int k = 0; k < points; ++k) was[(size_t) k] = at (old + k * stride);
        const auto like = [&] (int s) { float ab = 0.0f, bb = 1.0e-9f; for (int k = 0; k < points; ++k) { const float v = at (s + k * stride); ab += was[(size_t) k] * v; bb += v * v; } return ab / std::sqrt (bb); };
        int best = wanted; float top = -1.0e30f;
        for (int s = wanted; s < wanted + range; s += coarse) { const float v = like (s); if (v > top) { top = v; best = s; } }
        const int middle = best;
        for (int s = std::max (1, middle - coarse); s <= middle + coarse; ++s) { const float v = like (s); if (v > top) { top = v; best = s; } }
        return std::max (1, best);
    }
    std::array<std::vector<float>, 2> ring_ { std::vector<float> (2, 0.0f), std::vector<float> (2, 0.0f) }, piece_ { std::vector<float> (16, 0.0f), std::vector<float> (16, 0.0f) };
    std::array<Voice, 2> voices_;
    dsp::Noise noise_;
    double fs_ = 48000.0;
    size_t w_ = 0;
    int longest_ = 1, length_ = 1, half_ = 1, next_ = 0, left_ = 0;
    bool there_ = false;
};
} // namespace mr::reverb
