#pragma once
// The room around the hand-written engines of Chert, Loess and Gabbro: volts, oversampling, smooth
// knobs, silent switches, stereo, the blend with the dry input. There is no circuit in here;
// every pedal brings its own, as a class with these members:
//
//   State                          everything that changes from sample to sample, all zero at rest
//   kBlend, kTrimDb                place of the Blend knob; fixed gain behind the circuit, in dB
//   prepare (rate)
//   knobs (distortion, filter, level)     shares of the tracks, 0..1
//   choose (values), differs (values)     switches; an engine without them ignores the call
//   changed (State&)               after choose(): puts the state of new parts where the old ones were
//   settle (State&), tidy (State&)        rest; every now and then: false when the state is no longer finite
//   run (State&, volts)            one step of the raised rate
//
// With it come a few lines of arithmetic and the two parts that all three have: the op-amp as a
// chip, whatever stands around it, and the transistor in front of the volume control.

#include "../../core/CircuitEffect.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

namespace mr::drive::chip
{
// exp() for -700..700, relative error below 1e-9: a power of two times a polynomial.
inline double quickExp (double x) noexcept
{
    constexpr double round = 6755399441055744.0;  // 1.5 * 2^52: the whole part ends up in the last bits
    const double t = x * 1.4426950408889634 + round, f = x - (t - round) * 0.6931471805599453, g = f * f;
    const double p = 1.0 + f + g * ((0.5 + f * (1.0 / 6.0)) + g * ((1.0 / 24.0 + f * (1.0 / 120.0)) + g * (1.0 / 720.0 + f * (1.0 / 5040.0))));
    return p * std::bit_cast<double> ((std::bit_cast<long long> (t) + 1023) << 52);
}

// log() of a positive number to within 0.003: good enough to begin with.
inline double roughLog (double x) noexcept
{
    const auto bits = std::bit_cast<long long> (x);
    const double k = (double) ((bits >> 52) - 1023), m = std::bit_cast<double> ((bits & 0xFFFFFFFFFFFFFll) | 0x3FF0000000000000ll) - 1.0;
    return 0.6931471805599453 * (k + m * (1.0 + (1.0 - m) * (0.4250 - 0.1500 * m)));
}

// log() of a positive number, relative error below 1e-9.
inline double quickLog (double x) noexcept
{
    const auto bits = std::bit_cast<long long> (x) - 0x3FE6A09E667F3BCDll;       // the part that is left lies around 1
    const double k = (double) (bits >> 52), m = std::bit_cast<double> ((bits & 0xFFFFFFFFFFFFFll) + 0x3FE6A09E667F3BCDll);
    const double z = (m - 1.0) / (m + 1.0), g = z * z;
    return k * 0.6931471805599453 + 2.0 * z * (1.0 + g * (1.0 / 3.0 + g * (0.2 + g * (1.0 / 7.0 + g * (1.0 / 9.0 + g * (1.0 / 11.0))))));
}

// log (cosh (x)): what the pair of transistors below adds up to.
inline double logCosh (double x) noexcept
{
    const double a = std::abs (x);
    return a > 10.0 ? a - 0.6931471805599453 : a + quickLog (1.0 + quickExp (-2.0 * a)) - 0.6931471805599453;
}

// An op-amp as these pedals show it: a pair of bipolar transistors that can hand on only so much
// current, a compensation capacitor, and an output that stops short of the supply.
struct Chip
{
    double gbw, up, down;                         // Hz; V/s for a rising and for a falling output
    double dcGain, reach;                         // how far the output comes from its rest, volts
};

// The 100 pF across the feedback sit on a node of 43 ohms: where the output meets its rail, the plain mean of two steps
// would let their current swing to and fro for ever. So the step before counts for half of the one now.
inline constexpr double kLinger = 0.5;

// The op-amp at work. The pedal around it says which share of the output comes back to its input and
// what else is there; this finds the output at the end of a step.
class OpAmp
{
public:
    struct State { double out = 0.0, pace = 0.0, lean = 0.0, z = 0.0; }; // volts, volts per second, volts between the inputs, and those in units of the pair

    // `share`: what comes back at high notes. A step is the mean of the slope at its start and at its end; where
    // the loop is faster than a step the start counts for less, just so much that nothing rings.
    void prepare (const Chip& chip, double rate, double share) noexcept
    {
        chip_ = chip; steep_ = 2.0 * dsp::kPi * chip.gbw;
        const double fast = steep_ * share * 0.5 / rate;
        old_ = fast > 1.0 ? 1.0 / (2.0 * fast - 1.0) : 1.0;
        span_ = 1.0 / (rate * (1.0 + old_)); mean_ = 1.0 / (1.0 + old_); keep_ = 1.0 / (1.0 + span_ * steep_ / chip.dcGain);
        up_ = chip.up / steep_; down_ = chip.down / steep_; // volts between the inputs that ask for all it has
        perUp_ = 1.0 / up_; perDown_ = 1.0 / down_; stride_ = keep_ * span_; carry_ = keep_ * span_ * old_;
        whole_ = keep_ / rate;
    }
    void loop (double share) noexcept { share_ = share; k_ = share * keep_ * steep_ * span_; perK_ = 1.0 / k_; flat_ = 1.0 / (1.0 + k_); }

    // b: the free input; the other one is share * output + foot.
    double run (State& s, double b, double foot) const noexcept
    {
        const double before = keep_ * s.out + carry_ * s.pace, asked = b - foot - share_ * before;
        const bool rises = asked > 0.0;
        const double range = rises ? up_ : down_, most = rises ? chip_.up : chip_.down, w = rises ? asked * perUp_ : -asked * perDown_;
        const double x = balance (w, rises == (s.lean > 0.0) ? s.z : 0.0), t = (w - x) * (rises ? perK_ : -perK_), lean = (rises ? x : -x) * range, bend = 1.0 - t * t;
        double pace = most * t, y = before + stride_ * pace;
        const double rail = std::abs (s.out) >= chip_.reach ? s.out : 0.0, way = lean - s.lean;
        if (rail * lean > 0.0) y = rail;          // still pushed against it
        else if (std::abs (way) > 0.002 || rail * s.lean > 0.0)
        {
            // The pair goes from one side to the other within a few steps, and from the rail the output leaves
            // somewhere between two of them. The mean over the step is exact while the voltage between the inputs
            // runs in a straight line. At a rail only what leads away from it counts.
            const double more = ((sum (lean, rail) - sum (s.lean, rail)) / way - (old_ * s.pace + pace) * mean_) * whole_ / (1.0 + k_ * bend);
            y += more; pace -= steep_ * bend * share_ * more;
        }
        if (std::abs (y) >= chip_.reach) { y = std::copysign (chip_.reach, y); pace = 0.0; }
        s.out = y; s.pace = pace; s.lean = b - foot - share_ * y; s.z = x;
        return y;
    }

private:
    // x + k tanh x = w, for w > 0: the balance between what the pair of transistors is asked for and what
    // the capacitor behind it lets happen within one step. `last` is the answer of the step before.
    double balance (double w, double last) const noexcept
    {
        if (w > k_ + 7.0) return w - k_;          // it gives all it has
        double x = std::min (w, std::max (std::max (last, w * flat_), w - k_));
        for (int n = 0; n < 20; ++n)
        {
            const double e = quickExp (2.0 * x), more = e + 1.0;
            const double step = ((w - x) * more * more - k_ * (e * e - 1.0)) / (more * more + 4.0 * k_ * e);
            x += step;
            if (std::abs (step) < 1.0e-3) break;
            x = std::max (x, 0.0);
        }
        return x;
    }
    // Integral of the pair's slope over the voltage between its inputs.
    double sum (double x, double rail) const noexcept { return x * rail > 0.0 ? 0.0 : x > 0.0 ? chip_.up * up_ * logCosh (x / up_) : chip_.down * down_ * logCosh (x / down_); }

    Chip chip_ {};
    double steep_ = 1.0, old_ = 1.0, span_ = 1.0, mean_ = 0.5, keep_ = 1.0, whole_ = 1.0, up_ = 1.0, down_ = 1.0, share_ = 1.0, k_ = 1.0, perK_ = 1.0, flat_ = 0.5, perUp_ = 1.0, perDown_ = 1.0, stride_ = 1.0, carry_ = 0.0;
};

// The source follower behind the filter: a 2N5458 on 10k, and behind its 1 uF the volume control.
// Square law, with the rise of the drain current with the drain voltage taken at rest.
class Follower
{
public:
    static constexpr double kPinch = 2.9, kBeta = 6.0e-3 / (kPinch * kPinch), kSource = 10.0e3, kTrack = 100.0e3 + 2.0;
    void prepare (double rate, double supply) noexcept
    {
        rest_ = 2.3;
        for (int i = 0; i < 60; ++i)
        {
            beta_ = kBeta * (1.0 + 0.01 * (supply - rest_));
            rest_ = 0.5 * (rest_ + kPinch - std::sqrt (rest_ / (kSource * beta_)));
        }
        drain_ = 1.0 / kSource + 1.0 / kTrack; charge_ = 1.0 / (rate * 1.0e-6 * kTrack);
        half_ = 0.5 / beta_; square_ = drain_ * drain_; four_ = 4.0 * beta_;
    }
    // Volts at the top of the volume track. `held` is what the 1 uF holds beyond its rest.
    double run (double gate, double& held) const noexcept
    {
        const double above = gate + kPinch, asks = drain_ * above - (rest_ + held) * (1.0 / kTrack);
        const double source = above - (std::sqrt (square_ + four_ * std::max (asks, 0.0)) - drain_) * half_;
        const double y = source - rest_ - held;
        held += y * charge_;
        return y;
    }
private:
    double rest_ = 2.3, beta_ = kBeta, drain_ = 1.0, charge_ = 0.0, half_ = 1.0, square_ = 1.0, four_ = 1.0;
};

template <class Engine>
class ChipDrive : public Effect
{
public:
    explicit ChipDrive (const EffectInfo& info) : count_ (std::min (info.params.size(), value_.size()))
    {
        for (size_t i = 0; i < count_; ++i) value_[i] = info.params[i].def;
    }

    void prepare (double sampleRate, int) override
    {
        for (auto& o : over_) o.setFactor (kFactor);
        for (auto& c : couple_) c.set (sampleRate, 2.0);
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        engine_.prepare (sampleRate * kFactor);
        reset();
    }

    void reset() noexcept override
    {
        engine_.choose (value_.data());
        look (true);
        engine_.settle (state_[0]); state_[1] = state_[0];
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) c.reset();
        fade_ = 1.0; count2_ = 0; stereo_ = false;
    }

    void setParameter (int index, float value) noexcept override
    {
        if (index < 0 || (size_t) index >= count_ || ! std::isfinite (value)) return;
        value_[(size_t) index] = value;
    }

    void process (Block& b) noexcept override
    {
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { state_[1] = state_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
        stereo_ = ! same;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count2_ <= 0) { count2_ = kLook; look (false); }
            if (engine_.differs (value_.data()))  // a switch: down to silence, change it, up again
            {
                fade_ = std::max (0.0, fade_ - fadeOut_);
                if (fade_ == 0.0) { engine_.choose (value_.data()); for (auto& s : state_) engine_.changed (s); }
            }
            else if (fade_ < 1.0) fade_ = std::min (1.0, fade_ + fadeIn_);
            const float l = channel (0, b.left[i]), r = stereo_ ? channel (1, b.right[i]) : l;
            b.left[i] = l; b.right[i] = r;
            wet_ += wetStep_;
        }
    }

    double tailSeconds() const noexcept override { return 0.6; } // coupling capacitors finding their rest

    // For tests.
    static constexpr int kFactor = 8;
    const Engine& engine() const noexcept { return engine_; }
    Engine& engine() noexcept { return engine_; }

private:
    static constexpr int kLook = 16;               // samples between two looks at the knobs

    float channel (int c, float x) noexcept
    {
        const double volts = std::abs (x) < 32.0f ? x * kFullScaleVolts : (x > 0.0f ? 32.0 : (x < 0.0f ? -32.0 : 0.0)) * kFullScaleVolts; // and nothing for what is not a number
        auto& s = state_[c];
        const double wet = wet_, y = over_[c].process (volts, [&] (double v) { const double w = engine_.run (s, v); return v + wet * (w - v); });
        return (float) (couple_[c].high (y) * gain_ * fade_);
    }

    void look (bool snap) noexcept
    {
        const int from[4] { 0, 1, 2, Engine::kBlend };
        bool moved = false;
        for (size_t i = 0; i < 4; ++i)
        {
            auto& s = smooth_[i]; s.set (value_[(size_t) from[i]]);
            if (snap) s.snap (s.target()); else if (s.moving()) s.next(); else continue;
            moved = moved || i < 3;
        }
        if (moved) engine_.knobs (track (0), track (1), track (2));
        const double wet = smooth_[3].value() / 100.0;
        if (snap) wet_ = wet;
        wetStep_ = (wet - wet_) / kLook;
        for (int c = 0; c < 2; ++c) if (! engine_.tidy (state_[c])) { engine_.settle (state_[c]); over_[c].reset(); couple_[c].reset(); }
    }
    double track (size_t i) const noexcept { return circuit::taperFraction (circuit::Taper::audio, smooth_[i].value() / 10.0); }

    Engine engine_;
    typename Engine::State state_[2] {};
    dsp::Oversampler over_[2];
    dsp::OnePole couple_[2];                       // the coupling capacitor of whatever comes next
    dsp::Smoother smooth_[4];
    std::array<float, 8> value_ {};
    size_t count_ = 0;
    double gain_ = dsp::dbToGain (Engine::kTrimDb) / kFullScaleVolts, wet_ = 1.0, wetStep_ = 0.0, fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int count2_ = 0;
    bool stereo_ = false;
};
} // namespace mr::drive::chip
