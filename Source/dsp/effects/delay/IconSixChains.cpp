// Six Chains: the green echo of 1976 without a compander. Treble is lifted by some 20 dB in front of the
// chain and taken back behind it. Four filters of second order stand around the chain, and their
// resistors are chopped by pulses of the clock: the longer the echo, the lower all of them. The repeats go
// back through two diodes, so a loop that feeds itself grows slowly and stays small.
//   in + (repeats > 10k > diodes, 4.7n) > gain 3.2, treble lift > two filters > chain > two filters > treble cut > out, repeats
#include "Bucket.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
// (b0 + b1 s) / (1 + a1 s), times in seconds.
class Corner
{
public:
    void set (double fs, double b0, double b1, double a1) noexcept { const double k = 2.0 * fs, n = 1.0 / (1.0 + a1 * k); p_ = (b0 + b1 * k) * n; q_ = (b0 - b1 * k) * n; r_ = (1.0 - a1 * k) * n; }
    void clear() noexcept { z_ = 0.0; }
    double process (double x) noexcept { const double y = p_ * x + z_; z_ = q_ * x - r_ * y; return y; }

private:
    double p_ = 1.0, q_ = 0.0, r_ = 0.0, z_ = 0.0;
};

// Two diodes against each other over 4.7 nF, fed through `ohms`, loaded by the 30k into the summing node.
class DiodeNode
{
public:
    void prepare (double fs) noexcept { g_ = 2.0 * kFarads * fs; clear(); }
    void clear() noexcept { v_ = held_ = 0.0; }
    double process (double volts, double ohms) noexcept
    {
        constexpr double is = 2.52e-9, nVt = 1.752 * 0.02585;                 // 1N914
        const double gs = 1.0 / ohms, g = gs + 1.0 / kLoad + g_, i = gs * volts + held_;
        double v = v_;
        for (int k = 0; k < 12; ++k)
        {
            const double u = std::clamp (v / nVt, -40.0, 40.0), e = std::exp (u), f = g * v + is * (e - 1.0 / e) - i, d = f / (g + is * (e + 1.0 / e) / nVt);
            v -= std::clamp (d, -0.08, 0.08);
            if (std::abs (d) < 1.0e-9) break;
        }
        held_ = 2.0 * g_ * v - held_;                                         // trapezoidal
        return v_ = v;
    }

private:
    static constexpr double kFarads = 4.7e-9, kLoad = 30.0e3;
    double g_ = 0.0, v_ = 0.0, held_ = 0.0;
};

class SixChains : public EchoBlock
{
public:
    enum Param { mix, regen, time, note, input, noise, level };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (seconds(), back (0.1 * value (regen))); }

private:
    static constexpr int kStages = 4000;                                      // 300 ms at 6.7 kHz per sample
    static constexpr double kLimit = 1.72, kRail = 4.6, kTrim = 172.0e3;      // the chip bends 1 % at 2 V peak to peak; kTrim: the level trimmer, echo as loud as the dry sound
    static double source (double x) noexcept { return 10.0e3 + 50.0e3 * x * (1.0 - x); }
    static double back (double x) noexcept { return x * 150.0 / 30.0 * 30.0e3 / (30.0e3 + source (x)) * 130.0e3 / (240.0e3 + kTrim); }
    double seconds() const noexcept { return 0.001 * timeMs (time, note); }

    void setup() override
    {
        const double fs = sampleRate();
        chain_.prepare (fs, kStages); chain_.setChip (kStages, kLimit, 0.0); diodes_.prepare (fs);
        lift_.set (fs, 1.0, 51.7e3 * 2.2e-9, 4.7e3 * 2.2e-9); close_.set (fs, 1.0, 0.0, 150.0e3 * 62.0e-12 + 2.0e3 * 4.7e-9); cut_.set (fs, 1.0, 0.0, 130.0e3 * 750.0e-12);
        soft_.set (fs, 1.0, 0.0, 1.0e3 * 10.0e-9); block_.set (fs, 0.0, 480.0e3 * 33.0e-9, 480.0e3 * 33.0e-9); couple_.set (fs, 0.0, 30.0e3 * 47.0e-9, 30.0e3 * 47.0e-9);
        rail_.set (-kRail, kRail); last_.set (-kRail, kRail);
        time_.prepare (fs, 45.0);                                             // 47 uF at the timing resistor
        for (auto* g : { &regen_, &dry_, &wet_, &into_ }) g->prepare (fs, 12.0);
    }
    void clear() noexcept override
    {
        chain_.clear(); diodes_.clear(); for (auto* c : { &lift_, &close_, &cut_, &soft_, &block_, &couple_ }) c->clear(); for (auto& f : filter_) f.reset(); rail_.reset(); last_.reset(); echo_ = 0.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        time_.to (seconds(), now); regen_.to (0.1 * value (regen), now); into_.to (dsp::dbToGain (value (input)), now);
        chain_.setChip (kStages, kLimit, 0.6 * Bucket::noise (share (noise)));
        // The mix pot grounds one side while it frees the other: 47k into each end, 150k from each end to the output amplifier.
        const double x = 0.1 * value (mix), a = 1.0 / 47.0e3 + 1.0 / std::max (1.0, 50.0e3 * x), b = 1.0 / 47.0e3 + 1.0 / std::max (1.0, 50.0e3 * (1.0 - x)), c = 1.0 / 300.0e3, det = (a + c) * (b + c) - c * c, g = 5.3 * 0.5 / 47.0e3 / det * dsp::dbToGain (value (level));
        wet_.to (g * (b + 2.0 * c), now); dry_.to (g * (a + 2.0 * c), now);
        if (now) tune();
    }
    void tune() noexcept
    {
        // The pulse is 2.8 us long: 3.75 % of a period at 300 ms, 75 % at 15 ms.
        const double fs = sampleRate(), duty = std::min (0.75, 2.8e-6 * kStages / time_.value()); lag_ = 0.0;
        struct Part { double r1, r2, c1, c2; }; constexpr double on = 300.0;
        constexpr Part parts[4] { { 39.0e3 + on, 6.8e3 + on, 1.0e-9, 62.0e-12 }, { 5.6e3 + on, 3.3e3 + on, 1.0e-9, 470.0e-12 }, { 12.0e3 + on, 10.0e3 + on, 470.0e-12, 300.0e-12 }, { 4.7e3 + on, 4.7e3 + on, 2.2e-9, 150.0e-12 } };
        for (size_t k = 0; k < 4; ++k)
        {
            const auto& p = parts[k]; const double t = std::sqrt (p.r1 * p.r2 * p.c1 * p.c2), q = t / (p.c2 * (p.r1 + p.r2)), w = duty / t;
            filter_[k].set (fs, std::min (w / (2.0 * kPi), 0.45 * fs), q); lag_ += 1.0 / (q * w);
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double t = time_.next(); if (time_.moving() && --count_ <= 0) { count_ = kFilterStep; tune(); }
            const double g = into_.next() * kFullScaleVolts, x = regen_.next(), dry = dry_.next(), wet = wet_.next();
            const double node = couple_.process (diodes_.process (x * soft_.process (echo_), source (x)));
            const double u = block_.process (g * 0.5 * ((double) l[i] + r[i]));
            const double v = rail_.process (close_.process (150.0 / 47.0 * lift_.process (u) + 5.0 * node));
            const double in = filter_[1].process (filter_[0].process (v).low).low;
            const double out = filter_[3].process (filter_[2].process (chain_.process (in, chain_.clockFor (t - lag_))).low).low;
            echo_ = last_.process (130.0e3 / (240.0e3 + kTrim) * cut_.process (out));
            const double w = wet * echo_ / g;
            l[i] = (float) (dry * l[i] + w); r[i] = (float) (dry * r[i] + w);
        }
    }

    Bucket chain_;
    DiodeNode diodes_;
    Corner lift_, close_, cut_, soft_, block_, couple_;
    std::array<dsp::Svf, 4> filter_;
    Rails rail_, last_;
    Glide time_, regen_, dry_, wet_, into_;
    double echo_ = 0.0, lag_ = 0.0;
    int count_ = 0;
};
} // namespace

void addSixChains (Registry& r)
{
    EffectInfo i;
    i.id = "delay.six-chains"; i.name = "Six Chains";
    i.reference = "MXR M-118 Analog Delay"; i.method = Method::circuit;
    i.note = "Second version of the pedal, from published component values: treble lift and cut, the four filters whose resistors are chopped by the clock, the two diodes in the way of the repeats and the mix pot. "
             "The chopped resistors are taken as their mean value, the limits of the chip are those of its sister chips, and the trimmer stands where the echo is as loud as the dry sound. Mono behind the dry sound. Input Level, Noise and Level are added.";
    i.params = {
        knobParam ("mix", "Mix", 2.4), knobParam ("regen", "Regen", 4.5), timeParam ("time", "Delay", 15.0, 300.0, 240.0), noteParam(),
        decibelParam ("input", "Input Level", -18.0, 12.0, -6.0), percentParam ("noise", "Noise", 35.0), levelParam(),
    };
    addBlock<SixChains> (r, i);
}
} // namespace mr::delay
