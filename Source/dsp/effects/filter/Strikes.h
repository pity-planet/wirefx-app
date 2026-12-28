#pragma once
// When a string is struck: after silence, over a note that still rings, and again on the same
// note, where the level hardly rises but the pick itself is heard in the treble.

#include "Attack.h"
#include "../pitch/Tracker.h"

namespace mr::filter
{
class Strikes
{
public:
    void prepare (double fs) { watch_.prepare (fs); picks_.prepare (fs); gap_ = (int) (0.05 * fs); reset(); }
    void reset() noexcept { watch_.reset(); picks_.reset(); since_ = 1 << 28; }
    void setThreshold (double db) noexcept { watch_.setThreshold (db); picks_.setFloor (dsp::dbToGain (db)); }
    // True once per note, one to three milliseconds after it began.
    bool process (double x) noexcept
    {
        const bool rise = watch_.process (x), pick = picks_.push (x);
        if (since_ < (1 << 28)) ++since_;
        if (! (rise || pick) || since_ < gap_) return false;
        since_ = 0; return true;
    }
    bool alive() const noexcept { return watch_.alive() || since_ < gap_; }    // until 6 dB under the threshold
    int  since() const noexcept { return since_; }                             // samples since the last one
private:
    voicing::NoteWatch watch_;
    pitch::PickDetector picks_;
    int gap_ = 2400, since_ = 1 << 28;
};
} // namespace mr::filter
