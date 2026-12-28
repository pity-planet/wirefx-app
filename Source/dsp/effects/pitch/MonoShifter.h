#pragma once
// Pitch shifter for single notes.
//
// Two read positions move through the history of the string at the wanted speed.
// When one runs out of room the other starts a whole number of periods away, and
// because the wave is the same there the change-over cannot be heard. The step is
// measured on the signal itself to a fraction of a sample: at the top of the neck a
// whole sample would already be out of tune.
//
// The base delay of 5 ms is the room an upward shift needs during a change-over.

#include "Tracker.h"

namespace mr::pitch
{
// Interpolation kernels (sinc under a Kaiser window) for reading speeds up to 16.
// Faster reading takes a longer kernel with a lower cutoff, so that nothing above
// half the sample rate divided by the speed is read and nothing folds.
class ReadKernels
{
public:
    static const ReadKernels& shared();          // built once, call it from prepare()
    struct Kernel { int taps; std::vector<float> data; };
    static constexpr int kPhases = 128;
    const Kernel& forSpeed (double speed) const noexcept
    {
        if (speed < 1.03) return kernels_[0];
        const int i = (int) std::ceil (4.0 * std::log2 (speed) - 1.0e-9);
        return kernels_[(size_t) std::clamp (i, 1, (int) kernels_.size() - 1)];
    }
    // `newest` as from History, `delay` in samples; needs taps / 2 samples of delay.
    static double read (const Kernel& k, const float* newest, double delay) noexcept
    {
        const int whole = (int) std::ceil (delay);
        const double phase = (whole - delay) * kPhases;   // the position lies this far after sample -whole
        const int p = std::min ((int) phase, kPhases - 1);
        const Vec f ((float) (phase - p));
        const float* x = newest - whole - k.taps / 2 + 1;
        const float *a = k.data.data() + (size_t) (p * k.taps), *b = a + k.taps;
        Vec s;
        for (int i = 0; i < k.taps; i += kLanes)
        {
            const Vec c = Vec::load (a + i);
            s = mulAdd (Vec::load (x + i), mulAdd (f, Vec::load (b + i) - c, c), s);
        }
        return sum (s);
    }
private:
    ReadKernels();
    std::vector<Kernel> kernels_;
};

class MonoVoice
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setSpeed (double ratio) noexcept        { speed_ = std::clamp (ratio, 0.05, 16.0); }
    double speed() const noexcept                { return speed_; }
    // Longer search for the splice, for signals that are not one clean note.
    void setSearch (double shortestMs, double longestMs) noexcept { from_ = 0.001 * shortestMs * fs_; to_ = 0.001 * longestMs * fs_; }
    // For material that is not one clean note: do not trust the detector, and make the
    // change-overs longer.
    void setLoose (bool ignorePeriod, double fadeMs) noexcept { loose_ = ignorePeriod; longestFade_ = 0.001 * fadeMs * fs_; }
    // Keeps repeating what was played up to `age` samples ago, a wave with this period,
    // until release().
    void hold (int age, double period) noexcept  { held_ = age; heldPeriod_ = period; }
    void release() noexcept                      { held_ = -1; }
    bool holding() const noexcept                { return held_ >= 0; }
    // Moves to the base delay, or up to a period behind it, where the wave goes on as the
    // ear expects, with a change-over of this many samples.
    void home (const Tracker& t, int length) noexcept
    {
        double quality = 0.0;
        const double way = t.search (active_, base_ - active_, base_ + t.period() - active_, quality);
        fade_ = 0;
        start (std::max ((double) base_, active_ + way), length, quality);
    }
    // Call after Tracker::push() of the same sample.
    double next (const Tracker& t) noexcept;

    int    baseDelay() const noexcept            { return base_; }
    double delay() const noexcept                { return active_; }

private:
    void splice (const Tracker& t) noexcept;
    void start (double delay, int length, double quality) noexcept;

    const ReadKernels* kernels_ = nullptr;
    double fs_ = 48000.0, speed_ = 1.0, active_ = 240.0, old_ = 240.0, match_ = 1.0, from_ = 240.0, to_ = 1200.0;
    double longestFade_ = 288.0, heldPeriod_ = 480.0;
    int base_ = 240, fade_ = 0, fadeLength_ = 1, wait_ = 0, held_ = -1;
    bool loose_ = false;
};
} // namespace mr::pitch
