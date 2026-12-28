// Bucket-brigade manner without a named original: compander, a clocked chain between
// two low-pass filters that close as the time gets longer, and a soft ceiling.
#include "Bucket.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
class AmberLine : public EchoBlock
{
public:
    enum Param { time, feedback, mix, highcut, modrate, moddepth, ducksens, duckpre, duckpost, output, note, stages, level };
    enum Routing { mono, directEffect, stereo };
    static constexpr double kDepth = 0.004;      // seconds at 100 %
    static constexpr int    kChain = 16384;      // stages: long enough for 2 s without folding
    static constexpr double kCeiling = 1.6;      // volts in the chain, -6 dBFS behind the expander
    static constexpr double kNoise = 0.98e-4;    // volts rms: 72 dB below 0 VU, which is -18 dBFS (0.39 V rms)
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        dsp::Svf in, out;                         // together a fourth-order Butterworth
        Compander press, open;
        Bucket chain;
        Cut high { Cut::Kind::high };
        double back = 0.0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.press.prepare (fs, 0.5e-6); c.open.prepare (fs, 0.5e-6); // 5 ms
            c.chain.prepare (fs, kChain); c.chain.setChip (kChain, kCeiling, kNoise);
            c.high.prepare (fs);
        }
        delay_.prepare (fs, 60.0); corner_.prepare (fs / kFilterStep, 60.0);
        fb_.prepare (fs, 10.0); balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
        split_.prepare (fs, 10.0);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.in.reset(); c.out.reset(); c.press.clear(); c.open.clear(); c.chain.clear(); c.high.clear(); c.back = 0.0; }
        sweep_.clear(); duck_.reset(); gate_.reset(); count_ = 0;
    }
    void tune() noexcept
    {
        // The compander doubles what the filters take, so 1.5 dB here are 3 dB in the repeat.
        const double f = std::exp (corner_.value()) / 0.9;
        for (auto& c : ch_) { c.in.set (sampleRate(), f, 0.54119610); c.out.set (sampleRate(), f, 1.30656296); }
        lag_ = 0.60 / f; // energy centre of the two filters, seconds
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note), depth = std::min (share (moddepth) * kDepth, 0.2 * seconds);
        delay_.to (seconds, now);
        corner_.to (std::log (std::clamp (900.0 / seconds, 1200.0, 6000.0) * std::exp2 (choice (stages) - 1)), now);
        tune();
        for (auto& c : ch_) c.high.set (value (highcut), ! atMax (highcut), now);
        // The current into the compressor's summing node: 20k from the input. At 100 % the
        // repeat arrives as loud as it left; the chain and the filters are flat at low frequencies.
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), depth, now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost));
        split_.to (choice (output) == directEffect ? 1.0 : 0.0, now);
    }
    double echo (Channel& c, double x, double seconds) noexcept
    {
        const double pressed = c.press.compress ((x + c.back) * kFullScaleVolts / 20.0e3);
        const double chained = c.chain.process (c.in.process (pressed).low, c.chain.clockFor (seconds));
        const double opened = c.open.expand (c.out.process (chained).low, 20.0e3) / kFullScaleVolts;
        return c.high.process (opened);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const bool wide = choice (output) == stereo;
        if (gate_.step (l, l, n, wide, 1.0)) ch_[1] = ch_[0];
        for (int i = 0; i < n; ++i)
        {
            if (corner_.moving() && --count_ <= 0) { count_ = kFilterStep; corner_.next(); tune(); }
            const double fb = fb_.next(), split = split_.next();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), dry = balance_.dry.value();
            const double seconds = delay_.next() + sweep_.sine() - lag_, middle = 0.5 * ((double) l[i] + r[i]);
            const double wl = echo (ch_[0], pre * (wide ? l[i] : middle), seconds);
            ch_[0].back = fb * wl;
            double wr = wl;
            if (wide) { wr = echo (ch_[1], pre * r[i], seconds); ch_[1].back = fb * wr; }
            l[i] = (float) (dry * (l[i] + split * (middle - l[i])) + wet * wl * (1.0 - split));
            r[i] = (float) (dry * r[i] * (1.0 - split) + wet * wr);
        }
    }

    std::array<Channel, 2> ch_;
    Glide delay_, corner_, fb_, split_;
    Balance balance_;
    Sweep sweep_;
    Ducker duck_;
    StereoGate gate_;
    double lag_ = 0.0;
    int count_ = 0;
};
} // namespace

void addAmberLine (Registry& r)
{
    EffectInfo i;
    i.id = "delay.amber"; i.name = "Amber Line";
    i.note = "Our own design of a common type. No particular unit is modelled. The low-pass closes with the time, with the smallest chip 1.4 kHz at 330 ms.";
    i.params = {
        timeParam ("time", "Time", 10.0, 2000.0, 330.0), feedbackParam (58.0), mixParam (46.0), highCutParam (3000.0), modRateParam(), modDepthParam (20.0),
        duckSensParam(), duckPreParam(), duckPostParam(), choiceParam ("output", "Output", { "Mono", "Direct / Effect", "Stereo" }, 0),
        noteParam(), choiceParam ("stages", "Chip Size", { "4096", "8192", "16384" }, 0), levelParam(),
    };
    addBlock<AmberLine> (r, i);
}
} // namespace mr::delay
