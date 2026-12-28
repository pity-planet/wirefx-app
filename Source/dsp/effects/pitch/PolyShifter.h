#pragma once
// Pitch shifter for chords.
//
// The input is looked at through three windows at once: a long one for the lows,
// where strings lie close together, a medium one, and a short one for the treble,
// where time matters more. In every spectrum the peaks are found, each bin belongs
// to its nearest peak, and the whole region moves together to the new frequency with
// one rotation. The bins of a region keep the phases they were measured with
// (identity phase locking), so a partial stays one solid partial.
//
// Each partial is played by exactly one of the three spectra: the lower one takes it
// first, and the next one skips what is already taken and copies its rotation. So
// the shares of the three always add up to one, and a partial that drifts across a
// border is handed over in phase.
//
// The windows rise slowly and fall quickly. The delay is set by the short falling
// side, a quarter of the long window, not by the window itself.
//
// On a pick the regions that grow louder are set back to the measured phases, which
// puts the attack together again. At a ratio of exactly one the rotations unwind and
// the plain delayed input takes over, sample for sample.

#include "Fft.h"
#include "Tracker.h"

#include <array>

namespace mr::pitch
{
class PolyShifter
{
public:
    enum class Tracking { xFast, fast, stable, xStable };
    static constexpr int kModes = 4, kBands = 3;

    void prepare (double sampleRate, bool stereo);
    void reset() noexcept;
    // Another length of the windows is another delay: the sound fades out, changes over and
    // comes back. latency() tells the new delay at once, delay() the one that is heard.
    void setTracking (Tracking t) noexcept { wanted_ = (int) t; }
    // May change with every sample; the movement inside a hop is followed.
    void setSpeed (double ratio) noexcept { speed_ = std::clamp (ratio, 0.05, 16.0); }
    int  latency() const noexcept         { return (wanted_ + 1) * 512 * scale_; }
    int  delay() const noexcept           { return latency_; }
    double presence() const noexcept      { return fresh_; }

    // Where the long window hands over to the medium one and that to the short one.
    void setBass (bool on) noexcept;
    // `both` false: left and right are the same, and one of them is calculated.
    void process (double& left, double& right, bool both) noexcept;

private:
    // One window: `window` samples long, transformed with `fft` points, four times the
    // `frame` of its last samples that is played. Going in and coming out multiply to a
    // Hann window over the frame.
    // All three spectra look at the same moment: the shorter ones wait for it.
    struct Shape { int window = 0, fft = 0, frame = 0, hop = 0, wait = 0; std::vector<float> in, out; RealFft transform; };
    struct Peak { int bin, first, last; float w, off; double turn; bool mine; };
    struct Partial { double hertz = 0.0, turn = 0.0, walked = 0.0; };
    struct Band
    {
        Shape shapes[kModes];
        std::vector<float> re[2], im[2], lastRe[2], lastIm[2], power, before;
        std::vector<double> turn, nextTurn;             // rotation of the region a bin belongs to
        double from = 0.0, to = 0.0, seen = 0.0;        // Hz: the peaks this spectrum may play, and how far it looks
        double walked = 0.0;                            // the value of walked_ at the last frame
        int count = 0;
        bool first = true, struck = false;              // struck: a pick has not reached the middle yet
        std::array<Partial, 200> played;
        int numPlayed = 0;
    };

    void frame (int band) noexcept;
    void split() noexcept;
    void changeOver() noexcept;
    int  findPeaks (const Band&, const Shape&, int index, int top, float loudest) noexcept;
    const Partial* match (const Band& other, double hertz, double tolerance) const noexcept;

    double fs_ = 48000.0, speed_ = 1.0;
    int scale_ = 1, mode_ = 0, wanted_ = 0, latency_ = 512, most_ = 1, channels_ = 1, apart_ = 0;
    std::array<Band, kBands> bands_;
    History history_[2];
    PickDetector picks_;
    std::vector<Peak> peaks_;
    std::vector<float> time_, yr_[2], yi_[2], sum_[2];
    int at_ = 0;                                        // place in sum_ of the sample that leaves now
    long long now_ = 0, pick_ = 0;                      // samples so far; the time of the last pick
    long long silent_ = -1000000;                       // up to this time there was silence before a pick
    double walked_ = 0.0;                               // integral of (ratio - 1), in samples
    double turned_ = 0.0;                               // largest rotation left in the last frames
    double plain_ = 1.0, fresh_ = 1.0, fade_ = 0.003;
    int still_ = 0;                                     // samples since the last reason not to play the plain input
};
} // namespace mr::pitch
