#pragma once
// Pitch from a memory that is read at another speed than it is written: the oldest way, with its seams.
//
// One reading head moves away from the writing point or towards it. Before it runs out of memory a second one
// starts a piece of sound further on and takes over. How that is done is what one hears:
//
//   hard    at once, within two milliseconds, wherever the wave happens to be
//   soft    a long, even fade from one to the other: no knock, but both heads sound together most of the time
//   smart   the second head first looks for a place where the wave looks the same, then takes over quickly
//
// It does not know notes and does not wait for one; there is no delay but the one asked for.

#include "MonoShifter.h"

namespace mr::pitch
{
class SpliceReader
{
public:
    enum class Seam { hard, soft, smart };
    void prepare (double sampleRate) { fs_ = sampleRate; kernels_ = &ReadKernels::shared(); setSegment (0.025); reset(); }
    void reset() noexcept { from_ = to_ = base_ + guard(); fade_ = 0; }
    void setSpeed (double ratio) noexcept    { speed_ = std::clamp (ratio, 0.05, 8.0); }
    void setSeam (Seam s) noexcept           { seam_ = s; }
    void setSegment (double seconds) noexcept { segment_ = std::max (64.0, seconds * fs_); }
    void setBase (double samples) noexcept   { base_ = std::max (0.0, samples); }
    double speed() const noexcept            { return speed_; }
    double delay() const noexcept            { return to_; }
    static constexpr double guard() noexcept { return 40.0; }
    // `newest` as from History. It has to hold base + 2 segments + 300 samples.
    double next (const float* newest) noexcept
    {
        const auto& kernel = kernels_->forSpeed (speed_);
        const double low = base_ + std::max (guard(), kernel.taps * 0.5 + 2.0), high = low + segment_;
        to_ += 1.0 - speed_; from_ += 1.0 - speed_;
        if (fade_ <= 0)
        {
            // Another base delay is a jump as well, with the same seam.
            const double length = fade(), room = length * std::abs (1.0 - speed_);
            if (to_ > high + 8.0 || to_ < low - 8.0) jump (newest, low + 0.5 * segment_ - to_, false);
            else if (speed_ > 1.0 && to_ - room < low) jump (newest, segment_ - room, true);
            else if (speed_ < 1.0 && to_ + room > high) jump (newest, room - segment_, true);
        }
        const double lowest = kernel.taps * 0.5 + 1.0, y = ReadKernels::read (kernel, newest, std::max (to_, lowest));
        if (fade_ <= 0) return y;
        const double t = 1.0 - (double) fade_-- / (double) length_, a = seam_ == Seam::smart ? smoothStep (t) : t;
        return a * y + (1.0 - a) * ReadKernels::read (kernel, newest, std::max (from_, lowest));
    }
private:
    // A fast head runs through its piece while it is being handed over: the hand-over may take two fifths of the way.
    double fade() const noexcept { return std::min (wish(), 0.4 * segment_ / std::max (0.01, std::abs (1.0 - speed_))); }
    double wish() const noexcept { return seam_ == Seam::hard ? 0.002 * fs_ : seam_ == Seam::soft ? 0.45 * segment_ : std::min (0.006 * fs_, 0.3 * segment_); }
    void jump (const float* newest, double by, bool look) noexcept
    {
        length_ = std::max (16, (int) fade()); fade_ = length_; from_ = to_;
        if (look && seam_ == Seam::smart) by = match (newest, by);
        to_ += by;
    }
    // The way of about this length after which the wave goes on as it was: normalised correlation, every fourth lag first.
    double match (const float* newest, double by) const noexcept
    {
        const int here = (int) to_, window = (int) (0.007 * fs_), most = (int) std::abs (by), least = most / 4, sign = by > 0.0 ? 1 : -1, stride = 4;
        const auto score = [&] (int way, int step)
        {
            const float *a = newest - here, *b = newest - here - sign * way; double xy = 0.0, yy = 1.0e-9;
            for (int i = 0; i < window; i += step) { xy += (double) a[-i] * b[-i]; yy += (double) b[-i] * b[-i]; }
            return xy > 0.0 ? xy * xy / yy : 0.0;
        };
        int best = most; double top = 0.0;
        for (int w = least; w <= most; w += stride) { if (here + sign * w < 8) continue; const double s = score (w, 3) * (1.0 + 0.1 * w / most); if (s > top) { top = s; best = w; } }
        const int middle = best; top = 0.0;
        for (int w = middle - stride; w <= middle + stride; ++w) { if (here + sign * w < 8) continue; const double s = score (w, 1); if (s > top) { top = s; best = w; } }
        return sign * best;
    }
    const ReadKernels* kernels_ = nullptr;
    double fs_ = 48000.0, speed_ = 1.0, segment_ = 1200.0, base_ = 0.0, from_ = 40.0, to_ = 40.0;
    int fade_ = 0, length_ = 1;
    Seam seam_ = Seam::soft;
};

// Pieces played from their end to their beginning, one fading into the next. A new length or speed begins with the next
// piece, while it is silent: nothing jumps under a sounding one.
class ReverseReader
{
public:
    void prepare (double sampleRate) noexcept { ease_ = 1.0 - std::exp (-1.0 / (0.010 * sampleRate)); reset(); }
    void reset() noexcept { at_ = span_ = 0.0; }
    // speed: 1 for the pitch as it was. A piece reaches (1 + speed) times its length into the memory of `room` samples.
    double next (const float* newest, double segment, double speed, int room) noexcept
    {
        segment = std::max (std::min (segment, (room - 16.0) / (1.0 + speed)), 256.0);
        if (span_ <= 0.0) { span_ = segment; for (auto& p : piece_) p = { segment * (1.0 + speed), 0.0 }; }
        span_ += ease_ * (segment - span_); at_ += 1.0 / span_; if (at_ >= 1.0) at_ -= 1.0;
        double y = 0.0;
        for (int k = 0; k < 2; ++k)
        {
            auto& p = piece_[k]; double t = at_ + 0.5 * k; t -= std::floor (t); if (t < p.last) p.reach = segment * (1.0 + speed); p.last = t;
            const double place = 8.0 + t * p.reach; const int i = (int) place; const double f = place - i;
            y += (0.5 - 0.5 * std::cos (2.0 * kPi * t)) * ((1.0 - f) * newest[-i] + f * newest[-i - 1]);
        }
        return y;
    }
private:
    struct Piece { double reach, last; };
    Piece piece_[2] {}; double ease_ = 0.002, at_ = 0.0, span_ = 0.0;
};
} // namespace mr::pitch
