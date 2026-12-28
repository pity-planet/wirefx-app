#pragma once
// The second loudspeaker of a stereo combo: a bucket-brigade delay whose clock swings,
// and a power section of its own behind it. The first loudspeaker keeps the plain sound,
// the chorus arises between the two in the room. In the vibrato position both play the
// delayed signal.

#include "Network.h"

#include "../modulation/Bucket.h"

#include <stdexcept>

namespace mr::amp
{
class SecondSide
{
public:
    // The line: 1024 stages. Its data sheet ends at a clock of 100 kHz, 5.1 ms; the sweep
    // stays just inside. Speeds and depths of the original are not published: these are ours.
    static constexpr double kStages = 1024.0, kSlowClock = 65.5e3, kFastClock = 98.5e3;
    static constexpr double kChorusHz = 0.8;
    static double vibratoHz (double knob) noexcept { return std::pow (10.0, knob / 10.0); } // 1 to 10 Hz

    void prepare (const BlockData& power, double sampleRate, int factor)
    {
        fs_ = sampleRate;
        Network::Options options;
        options.watch = { power.speaker };
        power_.prepare (power, sampleRate * factor, options);
        speaker_ = power_.node (power.speaker);
        rest_.clear();
        power_.refresh();
        if (! power_.solveDc (rest_)) throw std::runtime_error (std::string (power.id) + ": no operating point behind the chorus");
        over_.setFactor (factor);
        line_.prepare ({ (int) kStages, modulation::Bucket::ceilingAt (15.0), 0.0 }, sampleRate, 1u);
        for (int i = 0; i < 2; ++i) { steep_[i].lowpass (sampleRate, kCorner, 1.0); gentle_[i].set (sampleRate, kCorner); }
        hz_.prepare (sampleRate, 20.0); depth_.prepare (sampleRate, 20.0);
        blocker_ = 1.0 - std::exp (-2.0 * dsp::kPi * 5.0 / sampleRate); // as at the first loudspeaker
        reset();
    }

    void reset() noexcept
    {
        power_.start (rest_);
        over_.reset(); line_.reset();
        for (int i = 0; i < 2; ++i) { steep_[i].reset(); gentle_[i].reset(); }
        phase_ = steady_ = 0.0;
        hz_.snap (hz_.target()); depth_.snap (depth_.target());
    }

    void setSweep (double hz, double depth) noexcept { hz_.set (hz); depth_.set (depth); } // depth: 0 to 1

    // One sample of the preamplifier's output in volts. Returns volts at the loudspeaker,
    // or at the output of the delay when the power section is left out.
    double play (double volts, double master, bool powered) noexcept
    {
        phase_ += hz_.next() / fs_;
        if (phase_ >= 1.0) phase_ -= 1.0;
        const double triangle = phase_ < 0.25 ? 4.0 * phase_ : (phase_ < 0.75 ? 2.0 - 4.0 * phase_ : 4.0 * phase_ - 4.0);
        const double clock = 0.5 * (kFastClock + kSlowClock) + 0.5 * (kFastClock - kSlowClock) * depth_.next() * triangle;
        // The op-amps swing further than the line can carry.
        const double into = gentle_[0].low (steep_[0].process (volts * kPad));
        const double out = gentle_[1].low (steep_[1].process (line_.process (into, clock, 0.0))) / kPad;
        const double y = powered ? over_.process (out * master, [this] (double x) { power_.step (x); return power_.voltage (speaker_); }) : out;
        steady_ += blocker_ * (y - steady_);
        return y - steady_;
    }

private:
    static constexpr double kCorner = 9000.0, kPad = 0.25;   // third-order filters on both sides, typical values

    Network power_;
    std::vector<double> rest_;
    int speaker_ = 0;
    double fs_ = 48000.0, phase_ = 0.0, steady_ = 0.0, blocker_ = 0.0; // steady: slow part of the output
    dsp::Oversampler over_;
    dsp::Biquad steep_[2];
    dsp::OnePole gentle_[2];
    dsp::Smoother hz_, depth_;
    modulation::Bucket line_;
};
} // namespace mr::amp
