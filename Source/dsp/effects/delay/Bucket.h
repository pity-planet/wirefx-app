#pragma once
// Bucket brigade and the compander that goes with it.

#include "EchoBlock.h"

namespace mr::delay
{
// A chain of N stages holds N / 2 samples and moves them on once per clock period,
// so its delay is N / (2 f). The chain is worked at its own clock:
//   - the input is sampled at the clock's instants, wherever they fall between two
//     samples of the host. Whatever lies above half the clock folds back, as it does
//     in the chip; the filter in front is there to prevent it;
//   - a sample keeps its place in the chain. When the clock changes, what is already
//     inside comes out at the new speed and bends in pitch;
//   - the output is held for a clock period. The host sees the mean of these steps
//     under a triangle two samples wide, which keeps the edges from aliasing.
// The hold alone costs 1.9 dB at 0.36 of the clock. The rest of the 3 dB of the data
// sheet is charge left behind in the buckets: 0.0774 of a sample arrives one clock late.
class Bucket
{
public:
    void prepare (double sampleRate, int longestStages)
    {
        fs_ = sampleRate;
        size_t n = 64;
        while (n < (size_t) longestStages / 2 + 8) n <<= 1;
        data_.assign (n, 0.0f);
        mask_ = n - 1;
        clear();
    }
    void clear() noexcept
    {
        std::fill (data_.begin(), data_.end(), 0.0f);
        w_ = 0; phase_ = 0.0; held_ = pending_ = 0.0; late1_ = late2_ = 0.0;
        x1_ = x2_ = x3_ = 0.0; noise_ = dsp::Noise (0x2545F491u);
    }
    // `limit` in volts: 1 % third harmonic at 0.58 of it, 2.5 % at 0.74, never more
    // than the limit itself. The chip's data sheet at 15 V gives 1 % at 1.1 V and
    // 2.5 % at 1.41 V, which is a limit of 1.9 V. `chips` in series share the clock;
    // each one clips, smears and adds its noise.
    void setChip (int stages, double limit, double noiseVolts, int chips = 1) noexcept
    {
        samples_ = stages / 2; inverse_ = 1.0 / limit; noiseGain_ = noiseVolts * std::sqrt (3.0); chips_ = chips;
        const double l = 0.0774 * chips;
        k0_ = std::exp (-l); k1_ = k0_ * l; k2_ = 1.0 - k0_ - k1_;
        smear_ = k1_ + 2.0 * k2_;
    }
    // Noise of one chip per stored sample. The data sheet has 0.4 mV rms, A-weighted, with a
    // 100 kHz clock: the ear's filter keeps 13.5 of the 50 kHz it is spread over, so a sample
    // carries 0.77 mV, and with a slow clock all of that falls into the audible band.
    // Half of the dial is the data sheet, the end is 30 dB more, a tired chip.
    static double noise (double share) noexcept { const double x = 2.0 * share; return 0.77e-3 * x * x * x * x * x; }
    int stages() const noexcept { return 2 * samples_; }

    // Clock for a delay from sample to centre of the held step, host's own steps included.
    double clockFor (double seconds) const noexcept
    {
        return std::clamp ((samples_ + 0.5 + smear_) / std::max (seconds - 2.0 / fs_, 1.0e-4), 1000.0, 16.0 * fs_);
    }

    double process (double x, double clock) noexcept
    {
        // Sampling between the host's samples x2 and x1 (four-point Hermite): one sample late.
        const double x0 = x, c1 = 0.5 * (x1_ - x3_), c2 = x3_ - 2.5 * x2_ + 2.0 * x1_ - 0.5 * x0, c3 = 0.5 * (x0 - x3_) + 1.5 * (x2_ - x1_);
        const double step = clock / fs_;
        double from = 0.0, now = pending_, later = 0.0;
        const auto hold = [&] (double to) // the held value from `from` to `to` of this interval
        {
            const double late = 0.5 * (to * to - from * from);
            later += held_ * late; now += held_ * (to - from - late);
            from = to;
        };
        double next = (1.0 - phase_) / step;
        while (next <= 1.0)
        {
            hold (next);
            tick (((c3 * next + c2) * next + c1) * next + x2_);
            next += 1.0 / step;
        }
        phase_ = 1.0 - (next - 1.0) * step;
        hold (1.0);
        x3_ = x2_; x2_ = x1_; x1_ = x0;
        pending_ = later;
        return now;
    }

private:
    double bend (double v) const noexcept // v / (1 + v^4)^(1/4)
    {
        const double u = v * inverse_, u2 = u * u;
        return v / std::sqrt (std::sqrt (1.0 + u2 * u2));
    }
    void tick (double in) noexcept
    {
        double v = in;
        for (int c = 0; c < chips_; ++c) v = bend (v) + noiseGain_ * noise_.next();
        const double smeared = k0_ * v + k1_ * late1_ + k2_ * late2_;
        late2_ = late1_; late1_ = v;
        w_ = (w_ + 1) & mask_;
        data_[w_] = (float) smeared;
        held_ = data_[(w_ - (size_t) samples_) & mask_];
    }

    std::vector<float> data_ = std::vector<float> (64, 0.0f);
    size_t mask_ = 63, w_ = 0;
    double fs_ = 48000.0, phase_ = 0.0, held_ = 0.0, pending_ = 0.0;
    double x1_ = 0.0, x2_ = 0.0, x3_ = 0.0, late1_ = 0.0, late2_ = 0.0;
    double inverse_ = 1.0, noiseGain_ = 0.0, k0_ = 1.0, k1_ = 0.0, k2_ = 0.0, smear_ = 0.0;
    int samples_ = 16, chips_ = 1;
    dsp::Noise noise_;
};

// The two halves of an NE570 class compander. A rectifier with 10k and an outside
// capacitor measures the mean of the level; a current cell multiplies by it:
//     cell current = cell voltage x mean / 14000 V        (10k x 20k x 140 uA / 2)
// In the expander the cell feeds the output amplifier, in the compressor it is the
// feedback of the amplifier. The compressor's loop has no delay: its law is a
// quadratic equation and is solved exactly.
class Compander
{
public:
    static constexpr double kCell = 14000.0;
    // The bias current of the rectifier. It stops the compressor at 47 dB of gain.
    static constexpr double kLeast = 0.003;

    void prepare (double sampleRate, double capacitor) noexcept { a_ = 1.0 - std::exp (-1.0 / (sampleRate * 10.0e3 * capacitor)); clear(); }
    void clear() noexcept { mean_ = 0.0; }
    double mean() const noexcept { return mean_; }

    // Current into the summing node, volts out. The real part inverts.
    double compress (double amps) noexcept
    {
        const double target = kCell * std::abs (amps), b = (1.0 - a_) * mean_ + kLeast;
        const double y = 2.0 * target / (b + std::sqrt (b * b + 4.0 * a_ * target)); // root of a y^2 + b y = target
        mean_ += a_ * (y - mean_);
        return std::copysign (y, amps);
    }
    // Volts in, volts out across `load`, the feedback resistor of the output amplifier.
    double expand (double volts, double load) noexcept
    {
        mean_ += a_ * (std::abs (volts) - mean_);
        return volts * (mean_ + kLeast) * load / kCell;
    }

private:
    double a_ = 1.0, mean_ = 0.0;
};
} // namespace mr::delay
