// Every note fades in, then runs through a dark bucket brigade whose clock sways.
#include "Bucket.h"
#include "Lines.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
class SlowTide : public EchoBlock
{
public:
    enum Param { time, feedback, mix, swell, modrate, moddepth, sens, stages, noise, headroom, note, scale, level, spread };
    static constexpr double kDepth = 0.008;         // seconds at Mod Depth 100, and never more than 6 % of the time
    static constexpr double kLimit = 1.14;          // volts, one chip at 9 V
    static constexpr double kLift = 5.7, kLiftHz = 2340.5; // treble lift in front of the compander, taken back behind it
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), kPeak * share (feedback)); }

private:
    // Six poles and a coupling capacitor, fitted to the repeats of delay.dusk: the compander
    // doubles them, and 30 Hz to 3.5 kHz agree within 0.4 dB. The lean at 1.6 kHz is theirs.
    static constexpr double kPeak = 1.65;           // gain there against 1 kHz
    static constexpr double kUnity = 0.875;         // brings 500 Hz to 0 dB
    static constexpr double kLoop = 0.716;          // and this 1 kHz, where Feedback counts
    // Energy centre of filters and compander, measured with pulses.
    double lag() const noexcept { return 0.46e-3 + 3.0 / sampleRate(); }

    struct Channel
    {
        dsp::OnePole lift, coupling, cut;
        dsp::Biquad before, after, last;
        Compander press, open;
        Bucket chain;
        Glide seconds;
        double back = 0.0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            // The two shelves are exact inverses also where the bilinear warp is felt.
            const double g = std::tan (kPi * kLiftHz / fs);
            c.lift.set (fs, kLiftHz); c.cut.set (fs, fs / kPi * std::atan (g / kLift)); c.coupling.set (fs, 25.0);
            c.before.lowpass (fs, 1846.0, 1.701); c.after.lowpass (fs, 2197.0, 0.747); c.last.lowpass (fs, 4702.0, 2.464);
            c.press.prepare (fs, 0.22e-6); c.open.prepare (fs, 0.22e-6);
            c.chain.prepare (fs, 16384); c.seconds.prepare (fs, 5.0);
        }
        swell_.prepare (fs); hush_.prepare (fs, 2.0); into_.prepare (fs, 10.0); fb_.prepare (fs, 10.0); balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* p : { &c.lift, &c.coupling, &c.cut }) p->reset();
            for (auto* b : { &c.before, &c.after, &c.last }) b->reset();
            c.press.clear(); c.open.clear(); c.chain.clear(); c.back = 0.0;
        }
        swell_.clear(); sweep_.clear();
    }
    int wantedStages() const noexcept { return 4096 << choice (stages); }
    void fit() noexcept { used_ = wantedStages(); for (auto& c : ch_) c.chain.setChip (used_, kLimit, Bucket::noise (share (noise))); }
    void update (bool now) noexcept override
    {
        if (now || used_ == wantedStages()) fit();  // another chip waits until the echo is quiet
        const double t = 0.001 * timeMs (time, note);
        ch_[0].seconds.to (t, now); ch_[1].seconds.to (std::max (0.020, t * share (scale)), now);
        swell_.set (value (swell), value (sens));
        into_.to (dsp::dbToGain (-value (headroom)), now); hush_.to (1.0, now);
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), std::min (kDepth, 0.06 * t) * share (moddepth), now);
    }
    static double echo (Channel& c, double volts, double seconds) noexcept
    {
        const double lifted = volts + (kLift - 1.0) * c.lift.high (volts);
        const double chained = c.chain.process (c.before.process (c.press.compress (lifted / 20.0e3)), c.chain.clockFor (seconds));
        const double opened = c.open.expand (c.coupling.high (c.last.process (c.after.process (chained))), 20.0e3);
        return kUnity * (opened + (kLift - 1.0) * c.cut.low (opened)) / kLift;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double apart = 0.5 * share (spread), late = lag();
        for (int i = 0; i < n; ++i)
        {
            if (used_ != wantedStages())
            {
                hush_.set (0.0);
                if (! hush_.moving()) { fit(); for (auto& c : ch_) c.chain.clear(); hush_.set (1.0); }
            }
            const double g = into_.next() * kFullScaleVolts, fb = fb_.next(), quiet = hush_.next();
            const double open = swell_.next (std::max (std::abs ((double) l[i]), std::abs ((double) r[i])));
            balance_.next(); sweep_.next();
            for (int k = 0; k < 2; ++k)
            {
                auto& c = ch_[(size_t) k];
                float& x = k == 0 ? l[i] : r[i];
                const double in = open * x;
                const double w = quiet * echo (c, g * in + c.back, c.seconds.next() - late + sweep_.triangle (k == 0 ? 0.0 : apart));
                c.back = kLoop * fb * w;                    // the chain's own ceiling bounds the loop
                x = (float) (balance_.dry.value() * in + balance_.wet.value() * w / g);
            }
        }
    }

    std::array<Channel, 2> ch_;
    Swell swell_;
    Glide hush_, into_, fb_;
    Balance balance_;
    Sweep sweep_;
    int used_ = 8192;
};
} // namespace

void addSlowTide (Registry& r)
{
    EffectInfo i;
    i.id = "delay.swellbucket"; i.name = "Slow Tide";
    i.reference = "Line 6 HX Adriatic Swell";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Not a circuit: filters and companding are fitted to our own single-chip bucket brigade. Feedback counts at 1 kHz; from about 60 % on the loop howls near 1.6 kHz.";
    i.params = {
        timeParam ("time", "Time", 20.0, 1800.0, 420.0), feedbackParam (52.0), mixParam (50.0), timeParam ("swell", "Swell Time", 20.0, 2000.0, 350.0, 0.4),
        hertzParam ("modrate", "Mod Rate", 0.1, 8.0, 0.7, 0.4, true), modDepthParam (35.0), decibelParam ("sens", "Threshold", -60.0, -10.0, -38.0),
        choiceParam ("stages", "Chip Size", { "4096", "8192", "16384" }, 1), percentParam ("noise", "Noise", 40.0), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0),
        noteParam(), scaleParam(), decibelParam ("level", "Level", -24.0, 12.0, 8.0), percentParam ("spread", "Modulation Spread", 80.0),
    };
    addBlock<SlowTide> (r, i);
}
} // namespace mr::delay
