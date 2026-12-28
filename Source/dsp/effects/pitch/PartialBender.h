#pragma once
// Bends for whole chords: the partials of the sound are followed one by one and played by oscillators, and it is the
// oscillators that bend.
//
// Nothing is read faster or slower and nothing is spliced, so a bend has no seams however fast it is, and two octaves up are
// no harder than a step. What it costs is everything that is no partial: the scratch of the pick would be lost, and is
// therefore let through from the string itself, above 2.5 kHz and for some milliseconds.
//
// The ear is the filter bank that this family has for chords; none of its octaves is used. Every millisecond and a third it
// names the partials that sound. Each goes to the oscillator that played it last, or to a free one, and what is no longer
// heard fades out. Where two strings lie close together the bank is off by a fraction of a hertz, and two octaves up that
// is four times as much; so every oscillator has an ear of its own as well: it holds the partial against itself and sees
// it turn. All of it runs at half the rate of the rig.

#include "OctaveBank.h"
#include "SlowRoom.h"

#include <array>

namespace mr::pitch
{
class PartialBender
{
public:
    static constexpr int kVoices = 128;

    void prepare (double sampleRate);
    void reset() noexcept;
    void setSpeed (double ratio) noexcept { speed_ = std::clamp (ratio, 0.2, 4.2); }     // may move with every sample
    double process (double x) noexcept    { return room_.process (x, [this] (double v) { return play (v); }); }
    // Until half of a note above 1 kHz is there, in samples of the rig.
    double delay() const noexcept         { return room_.delay() + 0.0065 * fs_; }
    int    playing() const noexcept       { return playing_; }

private:
    double play (double x) noexcept;
    void   follow() noexcept;
    void   tune() noexcept;

    using Lane = std::array<float, kVoices>;
    alignas (32) Lane re_ {}, im_ {}, c_ {}, s_ {}, amp_ {}, step_ {};       // what is played: pointer, its turn, strength
    alignas (32) Lane hr_ {}, hi_ {}, hc_ {}, hs_ {}, near_[4] {};           // the ear: pointer at the partial's own place, what is left when it is held against the string
    std::array<double, kVoices> hertz_ {}, goal_ {}, seen_ {}, off_ {};      // from the bank; the last angle of the ear; what the ear adds, in Hz
    float ease_ = 0.005f;
    std::array<bool, kVoices> used_ {}, heard_ {};
    double fs_ = 48000.0, rate_ = 24000.0, speed_ = 1.0, tuned_ = 0.0, scratch_ = 0.0, fall_ = 0.99;
    int tick_ = 0, top_ = 0, playing_ = 0;                      // top_: above this one no oscillator is in use
    SlowRoom room_;
    OctaveBank ear_;
    PickDetector picks_;
    dsp::Biquad edge_[2];
    dsp::DelayLine late_;
};
} // namespace mr::pitch
