#pragma once
// The swept filter of the jet block: summing amplifier, eight all-pass stages with a
// JFET as variable resistor in each, dry and phased signal mixed, and a resonance path
// around everything. All of it is linear between two positions of the sweep, so the
// loop is solved exactly instead of putting a delay into it.

#include "../../core/Dsp.h"

namespace mr::fuzz
{
class JetPhaser
{
public:
    void prepare (double rate) noexcept
    {
        fs_ = rate;
        charge_ = 0.5 / (rate * 22.0e-9);                // 22 nF into the summing input
        treble_ = tpt (1.0 / (56.0e3 * 100.0e-12));      // feedback capacitor of the summing amplifier
        block_  = tpt (1.0 / (10.0e3 * 10.0e-6));        // 10 uF in front of the resonance control
        setDrain (5.0e3); setResonance (0.0);
        reset();
    }
    void reset() noexcept { state_.fill (0.0); in_ = amp_ = back_ = 0.0; }

    // Channel resistance of the eight JFETs. In parallel: 100 k, and 800 k of gate network.
    void setDrain (double ohms) noexcept
    {
        g_ = tpt ((1.0 / ohms + 1.0 / 100.0e3 + 1.0 / 800.0e3) / 10.0e-9);
        inverse_ = 1.0 / (1.0 + g_);
    }

    // 0..1 along the track of the resonance control.
    void setResonance (double track) noexcept
    {
        // Two nodes: the input of the amplifier, and the middle of its two 10 k resistors
        // to ground, where the resonance arrives through 100 k.
        const double source = 10.0e3 * track * (1.0 - track) + 100.0e3, link = 1.0 / 10.0e3;
        const double foot = 2.0 * link + 1.0 / source;
        series_ = 1.0 / (100.0e3 + charge_);
        const double scale = 1.0 / ((series_ + link) * foot - link * link);
        forward_ = series_ * foot * scale;
        resonance_ = kDiode * track / source * link * scale;
    }

    // `volts` in front of the coupling capacitor; returns the signal at the output jack.
    double tick (double volts) noexcept
    {
        const double p = forward_ * (volts - in_);

        // Every stage is a gain on its input plus something it remembers, so the chain
        // is too: last = gain * first + rest.
        double gain = 1.0, rest = 0.0;
        for (size_t n = 0; n < 8; ++n)
        {
            const double up = n == 7 ? 4.3 : 2.0, through = up * inverse_ - (up - 1.0);
            rest = through * rest - up * inverse_ * state_[n];
            gain *= through;
        }
        // first = a * (p + r * (last - back)) + b, with the filters of the loop in a, b and r.
        const double lift = 56.0 / 27.0, share = treble_ / (1.0 + treble_);
        const double a = 1.0 + lift * share, b = lift * amp_ / (1.0 + treble_);
        const double h = 1.0 / (1.0 + block_), r = resonance_ * h;
        const double first = (a * (p + r * (rest - back_)) + b) / (1.0 - a * r * gain);

        double x = first;
        for (size_t n = 0; n < 8; ++n)
        {
            const double up = n == 7 ? 4.3 : 2.0;
            const double across = (g_ * x + state_[n]) * inverse_; // on the capacitor
            state_[n] = 2.0 * across - state_[n];
            x = up * (x - across) - (up - 1.0) * x;
        }
        const double heldBack = (block_ * x + back_) * h;
        const double plus = p + resonance_ * (x - heldBack);
        back_ = 2.0 * heldBack - back_;
        const double filtered = (treble_ * plus + amp_) / (1.0 + treble_);
        amp_ = 2.0 * filtered - amp_;
        in_ += 2.0 * charge_ * series_ * (volts - in_ - plus);

        // 5.6 k from the dry side, 10 k from the phased side, 100 k behind.
        return (first / 5.6e3 + x / 10.0e3) / (1.0 / 5.6e3 + 1.0 / 10.0e3 + 1.0 / 100.0e3);
    }

private:
    double tpt (double omega) const noexcept { return 0.5 * omega / fs_; }

    static constexpr double kDiode = 10.0e3 / (10.0e3 + 150.0); // conducting diode in the resonance path

    double fs_ = 48000.0, charge_ = 0.0, treble_ = 0.0, block_ = 0.0, g_ = 0.0, inverse_ = 1.0;
    double series_ = 0.0, forward_ = 0.0, resonance_ = 0.0;
    double in_ = 0.0, amp_ = 0.0, back_ = 0.0;
    std::array<double, 8> state_ {};
};
} // namespace mr::fuzz
