#pragma once
// A whole guitar tuned down, at half the sample rate, in ten bands that are spliced each for itself.
//
// One reading head for a chord has to jump, and no jump is right for all of its notes: the sound trembles. Here the
// sound is cut into ten bands first, about half an octave wide where the strings lie close together. In a band there are
// one or two partials, and for those a good place is found every time.
//
// What keeps the bands together: they are cut so that their sum is the whole again (each band also runs through the
// all-pass of every cut it did not see), after a pick they all start from the same place, and when a band looks for the
// place where its wave goes on it does not listen to itself alone but to both neighbours as well. A partial on the border
// between two bands sounds in both, and this way it stays in step in both.
//
// Order: decimation, bands, heads, sum, interpolation. Everything counts samples, nothing counts blocks.

#include "MonoShifter.h"
#include "SlowRoom.h"

#include <array>

namespace mr::pitch
{
class BandSplicer
{
public:
    static constexpr int kBands = 10;

    void prepare (double sampleRate);
    void reset() noexcept;
    void setSpeed (double ratio) noexcept { speed_ = std::clamp (ratio, 0.25, 1.0); place(); }     // down only
    // From the string to the speaker for the attack of a note above 600 Hz, in milliseconds.
    void setDelay (double ms) noexcept { wanted_ = ms; place(); }
    double process (double x) noexcept    { return room_.process (x, [this] (double v) { return low (v, picks_.push (v)); }); }

    // Delay of the attack in samples of the host.
    double delay() const noexcept         { return std::max (fixed_ + 0.0015 * fs_, 0.001 * wanted_ * fs_); }
    // Splices so far, for the tests.
    long long splices() const noexcept    { return splices_; }

private:
    static constexpr int kCuts = kBands - 1, kPoints = 96;
    // Linkwitz-Riley cut of fourth order and the all-pass its two sides add up to.
    struct Cut { dsp::Biquad low[2], high[2]; };
    struct Band
    {
        History past;
        double at = 0.0, old = 0.0;                      // where the head reads, and where the one reads that is leaving
        double reach = 0.0, match = 1.0, top = 0.0;      // samples of drift between two splices; correlation of the last one; upper edge in Hz
        int fade = 0, length = 1, window = 0, stride = 1, slow = 0;
        float loud = 0.0f;
    };
    // A head that reads at half the speed takes twice the time to a place: it has to start nearer. A pick is a millisecond old when it is known.
    void   place() noexcept { const double way = (delay() - fixed_) / divide_, known = 0.001 * rate_; base_ = known + speed_ * (way - known); }
    double low (double x, bool picked) noexcept;
    void   splice (int band, double from, double to, double fallback, int length) noexcept;

    double fs_ = 48000.0, rate_ = 24000.0, speed_ = 1.0, base_ = 200.0, wanted_ = 12.0, fixed_ = 0.0;
    int divide_ = 2;
    long long splices_ = 0;
    SlowRoom room_;
    std::array<Cut, kCuts> cuts_;
    std::array<std::array<dsp::Biquad, kCuts>, kBands> level_;    // all-passes
    std::array<Band, kBands> bands_;
    PickDetector picks_;
    const ReadKernels* kernels_ = nullptr;
};
} // namespace mr::pitch
