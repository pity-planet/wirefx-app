#pragma once
// Finds pitch and picks in the sound of one string, and keeps the last fraction of
// a second of it for the shifter and the waveshaping voices to read from.
//
// The detector works on a copy without rumble and without high partials. Lags are
// compared at a quarter of the sample rate first; the first dip of the normalised
// difference that is nearly as deep as the deepest wins, so that the fundamental is
// preferred to the octave below it. The winner is measured again at the full rate,
// over several periods where the note is old enough, and to a fraction of a sample.

#include "PitchBlock.h"
#include "Simd.h"

namespace mr::pitch
{
// The newest n samples as one contiguous piece of memory.
class History
{
public:
    void prepare (int samples) { size_t n = 64; while ((int) n < samples) n <<= 1; data_.assign (2 * n, 0.0f); n_ = n; w_ = 0; }
    void reset() noexcept      { std::fill (data_.begin(), data_.end(), 0.0f); }
    void push (float x) noexcept { w_ = (w_ + 1) & (n_ - 1); data_[w_] = data_[w_ + n_] = x; }
    // newest()[0] is the last sample, newest()[-k] the one k samples earlier, k < size().
    const float* newest() const noexcept { return data_.data() + n_ + w_; }
    int size() const noexcept            { return (int) n_; }
private:
    std::vector<float> data_ = std::vector<float> (2, 0.0f);
    size_t n_ = 1, w_ = 0;
};

// Picks: the level of one millisecond against the loudest of the 40 before it, once
// for the whole band and once for the treble, where a pick shows even on a ringing
// string. 40 ms is longer than a period of the lowest string, so the note's own
// pulses do not count as picks.
class PickDetector
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    bool push (double x) noexcept;               // true once per pick
    void setFloor (double gain) noexcept         { floor_ = gain; }
    double strength() const noexcept             { return strength_; } // loudest sample in the 8 ms after the pick
    bool   strengthKnown() const noexcept        { return since_ == 8; }
    double level() const noexcept                { return level_; }    // peak over the last 40 ms
    double before() const noexcept               { return before_; }   // the same just before the last pick
private:
    static constexpr int kHold = 40, kGap = 3;
    double hold (const std::array<double, 64>& ring) const noexcept;
    dsp::Biquad high_;
    std::array<double, 64> wide_ {}, bright_ {};
    double peakWide_ = 0, peakBright_ = 0, lastWide_ = 0, lastBright_ = 0, floor_ = 1.0e-3, strength_ = 0, level_ = 0, before_ = 0;
    int length_ = 48, count_ = 0, at_ = 0, since_ = 1 << 20;
};

struct NoteRange
{
    double low = 60.0, high = 1400.0, cutoff = 1200.0; // Hz
    static NoteRange guitar() noexcept { return { 60.0, 1400.0, 1200.0 }; }
    static NoteRange bass() noexcept   { return { 29.0, 500.0, 500.0 }; }
    static NoteRange full() noexcept   { return { 29.0, 1400.0, 1200.0 }; }
};

class Tracker
{
public:
    void prepare (double sampleRate);            // allocates
    void reset() noexcept;
    void setRange (const NoteRange& r) noexcept;
    void push (double x) noexcept;

    // --- about the sample pushed last ---
    bool   picked() const noexcept    { return picked_; }   // a note has just been struck
    bool   fresh() const noexcept     { return fresh_; }    // period() was measured with this sample
    bool   locked() const noexcept    { return locked_; }
    bool   sure() const noexcept      { return locked_ && agreed_ >= 2; }
    double period() const noexcept    { return period_; }   // samples; the last known one while not locked
    double hertz() const noexcept     { return fs_ / period_; }
    int    age() const noexcept       { return age_; }      // samples since the pick
    double clarity() const noexcept   { return clarity_; }  // 1: perfectly periodic
    const PickDetector& picks() const noexcept { return picks_; }

    const History& raw() const noexcept    { return raw_; }
    const History& smooth() const noexcept { return smooth_; }
    double sampleRate() const noexcept     { return fs_; }
    int    longest() const noexcept        { return longest_; }

    // The step nearest to `guess` by which the reading position `delay` can move so
    // that the wave continues as if nothing had happened. Fractions of a sample.
    // `quality` is the correlation of the two places, 1 for a perfect match.
    double step (double delay, double guess, double radius, double& quality) const noexcept;
    // The same without any idea of the period: the best step between two limits.
    double search (double delay, double from, double to, double& quality) const noexcept;

private:
    void analyse() noexcept;
    double refine (double lag, int radius, int window, double& quality) const noexcept;

    double fs_ = 48000.0;
    int divide_ = 4, hop_ = 128, longest_ = 1608;
    History raw_, smooth_, slow_;
    PickDetector picks_;
    dsp::Biquad rumble_, low1_, low2_;
    std::vector<float> energy_, match_;
    int minLag_ = 8, maxLag_ = 200, shortWindow_ = 60;
    int divideCount_ = 0, hopCount_ = 0, age_ = 0, agreed_ = 0, waiting_ = 0;
    double period_ = 480.0, waitingPeriod_ = 0.0, clarity_ = 0.0;
    bool picked_ = false, fresh_ = false, locked_ = false;
};
} // namespace mr::pitch
