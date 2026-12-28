#pragma once
// Turns a netlist into an effect block: volts scaling, oversampling, smoothed
// controls, and a second circuit only while left and right really differ. That is
// longer than the inputs differ: a charged capacitor remembers its own side.

#include "Circuit.h"
#include "Dsp.h"
#include "Effect.h"

#include <cstring>

namespace mr
{
// Digital full scale in volts: +12 dBu, the reference NAM captures use as well.
// A pickup's real level therefore reaches a circuit as it would the pedal.
constexpr double kFullScaleVolts = 4.3629;

class CircuitEffect : public Effect
{
public:
    explicit CircuitEffect (int numParams, int oversampling = 2) : factor_ (oversampling), smooth_ ((size_t) numParams) {}

    void prepare (double sampleRate, int) override
    {
        const double rate = sampleRate * factor_;
        for (auto& ch : channels_)
        {
            ch.over.setFactor (factor_);
            ch.over.reset();
            ch.circuit = circuit::Circuit();
            build (ch.circuit);
            ok_ = ch.circuit.prepare (rate);
        }
        for (auto& s : smooth_) s.prepare (sampleRate / kControlInterval, 12.0);
        applyControls (true);
        settle();
        counter_ = 0;
        stereo_ = false;
        agree_ = 0;
        agreeNeeded_ = (int) (0.25 * sampleRate);
    }

    void reset() noexcept override
    {
        for (auto& ch : channels_) { ch.over.reset(); ch.circuit.reset(); }
        applyControls (true);
        stereo_ = false;
        agree_ = 0;
    }

    void setParameter (int index, float value) noexcept override { smooth_[(size_t) index].set (value); }

    void process (Block& b) noexcept override
    {
        if (! ok_) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) channels_[1] = channels_[0]; // same sizes: copies state without allocating
        if (! same) { stereo_ = true; agree_ = 0; }

        float apart = 0.0f;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kControlInterval; applyControls (false); }
            const float l = run (channels_[0], b.left[i]);
            const float r = stereo_ ? run (channels_[1], b.right[i]) : l;
            apart = std::max (apart, std::abs (l - r));
            b.left[i] = l;
            b.right[i] = r;
        }

        // Back to one circuit once both sides have given the same answer for a while.
        if (stereo_ && same)
        {
            agree_ = apart < 1.0e-6f ? agree_ + b.numSamples : 0;
            if (agree_ >= agreeNeeded_) { stereo_ = false; agree_ = 0; }
        }
    }

    const circuit::SolverStats& solverStats() const noexcept { return channels_[0].circuit.stats(); }
    bool solved() const noexcept { return ok_; }

protected:
    // Describe the circuit: one input, one output.
    virtual void build (circuit::Circuit&) = 0;
    // Map a control in ParamSpec units to a pot position or component value.
    virtual void control (circuit::Circuit&, int index, double value) noexcept = 0;
    // Gain after the circuit, for a level control that is not part of it.
    virtual double outputGain() const noexcept { return 1.0; }

private:
    static constexpr int kControlInterval = 32;
    struct Channel { circuit::Circuit circuit; dsp::Oversampler over; };

    float run (Channel& ch, float x) noexcept
    {
        const double y = ch.over.process (x * kFullScaleVolts, [&ch] (double v) { return ch.circuit.process (v); });
        return (float) (y * outputGain() / kFullScaleVolts);
    }

    void applyControls (bool snap) noexcept
    {
        for (size_t i = 0; i < smooth_.size(); ++i)
        {
            auto& s = smooth_[i];
            if (snap) s.snap (s.target()); else if (! s.moving()) continue; else s.next();
            for (auto& ch : channels_) control (ch.circuit, (int) i, s.value());
        }
    }

    // Lets coupling capacitors settle to the current control positions.
    void settle()
    {
        for (auto& ch : channels_)
            for (int i = 0; i < 4096; ++i) ch.circuit.process (0.0);
    }

    int factor_, counter_ = 0, agree_ = 0, agreeNeeded_ = 0;
    bool ok_ = false, stereo_ = false;
    std::array<Channel, 2> channels_;
    std::vector<dsp::Smoother> smooth_;
};
} // namespace mr
