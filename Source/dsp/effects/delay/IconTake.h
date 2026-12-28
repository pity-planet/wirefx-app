#pragma once
// A stretch of tape in the memory of a delay pedal: record, play, play over it, half speed, backwards.
// One reel for two channels. It knows nothing of the echo around it.
#include "EchoBlock.h"

namespace mr::delay
{
class LoopTake
{
public:
    enum State { stopped, recording, playing, overdub };
    void prepare (double fs, double seconds) { fs_ = fs; for (auto& t : reel_) t.assign ((size_t) (seconds * fs) + 8, 0.0f); fade_ = 1.0 / (0.006 * fs); clear(); }
    void clear() noexcept { at_ = edge_ = 0.0; length_ = 0; state_ = asked_ = stopped; } // what is on the reel is heard no more: its length is nothing
    void ask (int state) noexcept
    {
        if (state == asked_) return;
        asked_ = state;
        if (state == recording) { at_ = 0.0; length_ = 0; }
        else if (state_ == recording) { length_ = std::max ((int) (0.05 * fs_), (int) at_); at_ = 0.0; }
        else if (state_ == stopped) at_ = 0.0;
        state_ = state;
    }
    bool running() const noexcept { return state_ != stopped; }
    // `l`, `r`: what goes onto the reel. Returns what comes off it in `outL`, `outR`.
    void step (double l, double r, bool slow, bool backward, double keep, double& outL, double& outR) noexcept
    {
        outL = outR = 0.0;
        edge_ = std::clamp (edge_ + (state_ != stopped ? fade_ : -fade_), 0.0, 1.0);
        const double pace = slow ? 0.5 : 1.0; const auto room = (int) reel_[0].size() - 4;
        if (state_ == recording)
        {
            const double from = at_; at_ += pace;
            for (int k = (int) std::ceil (from); k < at_ && k < room; ++k) { reel_[0][(size_t) k] = (float) (edge_ * l); reel_[1][(size_t) k] = (float) (edge_ * r); }
            if (at_ >= room) { length_ = room; at_ = 0.0; state_ = playing; }
            return;
        }
        if (length_ == 0 || (state_ == stopped && edge_ <= 0.0)) return;
        const double place = backward ? std::max (0.0, length_ - 1.0 - at_) : at_; const int i = std::min ((int) place, length_ - 1), j = i + 1 < length_ ? i + 1 : 0; const double f = place - i;
        const double seam = std::min ({ 1.0, at_ * fade_ + 0.02, (length_ - at_) * fade_ + 0.02 }); // the ends meet softly
        const auto read = [&] (const std::vector<float>& t) { const double a = t[(size_t) i], b = t[(size_t) j]; return edge_ * seam * (a + f * (b - a)); };
        outL = read (reel_[0]); outR = read (reel_[1]);
        if (state_ == overdub && f < pace)
        {
            const auto put = [&] (float& cell, double x) { const double v = loopLimit (keep * cell + x); cell = std::abs (v) < 1.0e-18 ? 0.0f : (float) v; };
            put (reel_[0][(size_t) i], l); put (reel_[1][(size_t) i], r);
        }
        at_ += pace; if (at_ >= length_) at_ -= length_;
    }

private:
    std::array<std::vector<float>, 2> reel_;
    double fs_ = 48000.0, at_ = 0.0, edge_ = 0.0, fade_ = 0.01;
    int length_ = 0, state_ = stopped, asked_ = stopped;
};
} // namespace mr::delay
