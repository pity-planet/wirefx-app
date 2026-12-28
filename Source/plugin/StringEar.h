#pragma once
// One string of a guitar or bass as a source of notes. The pitch tracker of the pitch family (Source/dsp/effects/pitch)
// says how high and how surely; what is decided here is when that is a note, when it is a bend and when it is over.
//
//   a pick       waits until the pitch is known and sure enough, then strikes the nearest key
//   a bend       moves with the string for as long as it goes there continuously
//   a hammer-on  is a jump without a pick: the next key is struck before the last one is let go
//   the end      when the string is quiet, or has had no pitch for a while
// One note at a time. A chord has no single pitch and gives none, or the wrong one.
#include "../dsp/effects/pitch/Voice.h"

#include <atomic>

namespace keys
{
class StringEar
{
public:
    struct Note { enum class What : unsigned char { on, off, bend }; What what = What::on; int note = 60; float value = 0.0f; int offset = 0; };      // value: how hard, or semitones
    enum Range { guitar, bass, both };

    void prepare (double sampleRate);                                       // allocates
    void reset() noexcept;
    void set (Range, float sure, bool bends) noexcept;                      // sure 0.7..0.99: how alike two periods have to be
    int  listen (const float* x, int n, Note* out, int room) noexcept;      // returns how many

    // Any thread.
    int   note() const noexcept  { return shown_.load (std::memory_order_relaxed); }        // -1: silent
    float cents() const noexcept { return cents_.load (std::memory_order_relaxed); }
    float sure() const noexcept  { return clear_.load (std::memory_order_relaxed); }        // 0..1
    float level() const noexcept { return level_.load (std::memory_order_relaxed); }
    float delay() const noexcept { return delay_.load (std::memory_order_relaxed); }        // ms from the pick to the key, of the last note
private:
    static float bent (double away) noexcept;
    double alike (double period, double least) const noexcept;             // the newest stretch against the one a period earlier
    double check (double period) const noexcept;                            // the period, or a multiple of it that fits better; 0: neither is sure
    mr::pitch::Follower follow_; double fs_ = 48000.0, last_ = 0.0, sent_ = 0.0, newer_ = 0.0; Range range_ = guitar; float least_ = 0.90f; bool bends_ = true;
    int now_ = -1, asked_ = 0, blind_ = 0, jump_ = 0, sincePick_ = 1 << 24;
    std::atomic<int> shown_ { -1 }; std::atomic<float> cents_ { 0.0f }, clear_ { 0.0f }, level_ { 0.0f }, delay_ { 0.0f };
};
}
