#pragma once
// Pitch shifters for echoes that have to be in time.
//
// A shifter with two readers is late by an amount that swings by a whole grain, so a
// short note would come back up to 20 ms off, or its attack twice. The one here jumps
// just before its reader comes to an attack, and lands so that the attack is heard
// exactly `latency()` after it was played, once and in one piece.

#include "Lines.h"
#include "Stage.h"
#include "Swell.h"

namespace mr::delay
{
class NoteShifter
{
public:
    // `most`: the largest interval upwards, in semitones. It decides how late the shifter is.
    void prepare (double fs, double grainMs, double most)
    {
        grain_ = (int) (0.001 * grainMs * fs);
        overlap_ = grain_ / 3;
        reach_ = (int) (fs / 75.0);                    // room to look for a landing place: one period of 75 Hz
        lead_ = std::min (overlap_, (int) (0.004 * fs)); guard_ = (int) (0.002 * fs);
        centre_ = std::ceil (Line::kNearest + 8 + reach_ + 0.5 * grain_ + (std::exp2 (most / 12.0) - 1.0) * overlap_);
        line_.prepare (centre_ + 3.0 * grain_ + 2.0 * reach_ + 2.0 * overlap_);
        onset_.prepare (fs); onset_.set (-50.0);
        fs_ = fs;
        pace_.prepare (fs, 3.0); high_.prepare (fs, 5.0);
        pace_.snap (0.0); set (0.0, true);
        clear();
    }
    void clear() noexcept
    {
        line_.clear(); onset_.clear(); edge_.clear();
        at_ = was_ = centre_;
        fade_ = 1.0; blind_ = false;
        ages_.fill (-1);
    }
    void set (double semitones, bool now) noexcept
    {
        const double speed = std::exp2 (semitones / 12.0);
        if (speed != pace_.target()) edge_.set (fs_, 0.42 * fs_ / std::max (speed, 1.0));
        pace_.to (speed, now); high_.to (speed > 1.0 ? 1.0 : 0.0, now);
    }
    double latency() const noexcept { return centre_; }
    // Listens without speaking, to have something to say when its turn comes.
    void listen (double x) noexcept
    {
        store (x);
        pace_.snap (pace_.target());
        at_ = was_ = centre_; fade_ = 1.0; ages_.fill (-1);
    }

    double process (double x) noexcept
    {
        const double speed = pace_.next();
        store (x);
        for (auto& age : ages_) if (age >= 0) ++age;
        if (onset_.step (x)) // an attack is recognised up to 2 ms after it has begun
        {
            if (ages_[2] >= 0) next();
            ages_[ages_[0] < 0 ? 0 : (ages_[1] < 0 ? 1 : 2)] = guard_;
        }
        const double drift = 1.0 - speed;             // change of the delay per sample
        at_ += drift; was_ += drift;
        double free = 1.0e9;                           // samples until the reader comes to an attack
        if (ages_[0] >= 0)
        {
            const double left = centre_ - ages_[0];    // samples until the attack is to be heard
            free = std::min (left, (at_ - ages_[0]) / speed);
            if (free <= lead_)
            {
                const double place = centre_ - drift * left;
                if (left > 0.0 && std::abs (place - at_) > (drift == 0.0 ? 0.0 : lead_ / 8)) jump (place, lead_, true);
                next();
            }
        }
        if (drift != 0.0 && fade_ >= 1.0 && free > overlap_ + lead_ && std::abs (at_ - centre_) >= 0.5 * grain_ && (at_ - centre_) * drift > 0.0)
        {
            bool alike = false;
            const double place = landing (alike);
            jump (place, overlap_, ! alike);
        }
        double y = line_.read (std::max (at_, (double) Line::kNearest));
        if (fade_ < 1.0)
        {
            fade_ = std::min (1.0, fade_ + step_);
            const double old = line_.read (std::max (was_, (double) Line::kNearest));
            const double w = fade_ * fade_ * (3.0 - 2.0 * fade_);
            y = blind_ ? std::sin (0.5 * kPi * w) * y + std::cos (0.5 * kPi * w) * old // two different sounds: equal power
                       : w * y + (1.0 - w) * old;
        }
        return y;
    }

private:
    // Upwards, what would end above half the rate has to go first. At rest and downwards the
    // filter sleeps, so that a loop loses nothing.
    void store (double x) noexcept
    {
        const double high = high_.next();
        if (high > 0.0 || high_.moving()) x += high * (edge_.process (x) - x);
        line_.write (x);
    }
    void next() noexcept { ages_ = { ages_[1], ages_[2], -1 }; }
    void jump (double place, int samples, bool blind) noexcept
    {
        was_ = at_; at_ = place;
        fade_ = 0.0; step_ = 1.0 / samples; blind_ = blind;
    }
    // The place on the other side of the centre where the wave looks most like the one that is left.
    double landing (bool& alike) const noexcept
    {
        const double wanted = 2.0 * centre_ - at_;
        const int stride = std::max (1, grain_ / 180), half = overlap_ / 2, from = (int) at_;
        double old = 1.0e-12;
        for (int k = -half; k < half; k += stride) { const double a = line_.at (from + k); old += a * a; }
        const auto likeness = [&] (int place) noexcept
        {
            double ab = 0.0, bb = 1.0e-12;
            for (int k = -half; k < half; k += stride) { const double b = line_.at (place + k); ab += line_.at (from + k) * b; bb += b * b; }
            return ab / std::sqrt (old * bb);
        };
        const int least = Line::kNearest + 4 + half, first = std::max (least, (int) wanted - reach_), last = (int) wanted + reach_, coarse = std::max (1, reach_ / 90);
        int best = std::max (least, (int) wanted);
        double top = likeness (best);
        for (int p = first; p <= last; p += coarse) if (const double s = likeness (p); s > top + 1.0e-4) { top = s; best = p; }
        for (int p = std::max (least, best - coarse), end = best + coarse; p <= end; ++p) if (const double s = likeness (p); s > top) { top = s; best = p; }
        alike = top > 0.5;
        return best + (at_ - std::floor (at_));        // the same place between two samples
    }

    Line line_;
    Onset onset_;
    Steep edge_;
    Glide pace_, high_;                                // reading speed, share of the filtered sound
    double fs_ = 48000.0, centre_ = 64.0, at_ = 64.0, was_ = 64.0, fade_ = 1.0, step_ = 0.0; // delays in samples: the reader that sounds, the one that fades out
    int grain_ = 480, overlap_ = 160, reach_ = 640, lead_ = 160, guard_ = 96;
    std::array<int, 3> ages_ { -1, -1, -1 };             // of the attacks still to be heard, in samples, the oldest first
    bool blind_ = false;
};

// Long grains sound smoother, short ones are sooner done. The long shifter works while
// the echo leaves it the time, 48 ms for intervals up to an octave; below that one
// with grains of 10 ms takes over, which needs 23 ms. The change happens in a short dip.
class FitShifter
{
public:
    void prepare (double fs, double most)
    {
        shifter_[0].prepare (fs, 40.0, most); shifter_[1].prepare (fs, 10.0, most);
        dip_.prepare (fs);
    }
    void clear() noexcept { for (auto& s : shifter_) s.clear(); }
    void set (double semitones, bool now) noexcept { for (auto& s : shifter_) s.set (semitones, now); }
    // `room`: the delay in samples that is left for the shifter.
    void fit (double room, bool now) noexcept { dip_.to (room >= shifter_[0].latency() ? 0 : 1, now); }
    double latency() const noexcept { return latency ((size_t) dip_.value()); }
    double latency (size_t which) const noexcept { return shifter_[which].latency(); }
    double process (double x) noexcept { return process (x, x); }
    // In front of the shifter a loop reads its line earlier for the slow one than for the fast one.
    double process (double slow, double fast) noexcept
    {
        const double gain = dip_.next();
        const auto now = (size_t) dip_.value();
        shifter_[now ^ 1].listen (now == 0 ? fast : slow);
        return gain * shifter_[now].process (now == 0 ? slow : fast);
    }

private:
    std::array<NoteShifter, 2> shifter_;
    Dip dip_;
};
} // namespace mr::delay
