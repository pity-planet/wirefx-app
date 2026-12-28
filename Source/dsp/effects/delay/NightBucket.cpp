// Dark bucket brigade. The filters stay nearly where they are; it is the slower clock of the two
// chips that makes long echoes darker than short ones, and the expander doubles that. A little
// past the middle of Regen the loop feeds itself.
#include "Bucket.h"
#include "Lines.h"

namespace mr::delay
{
namespace
{
class NightBucket : public EchoBlock
{
public:
    enum Param { time, regen, mix, mod, bright, modwidth, modrate, note, noise, level };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), gain()); }

private:
    static constexpr int kChain = 8192;
    double gain() const noexcept { const double r = share (regen); return 1.5 * r * (0.5 + 0.5 * r) + 0.15 * r; }

    void setup() override
    {
        const double fs = sampleRate();
        press_.prepare (fs, 0.47e-6); open_.prepare (fs, 0.47e-6); chain_.prepare (fs, kChain);
        delay_.prepare (fs, 70.0); corner_.prepare (fs / kFilterStep, 50.0);
        fb_.prepare (fs, 20.0); swing_.prepare (fs, 30.0);
        body_.peak (fs, 330.0, 0.7, 2.5); rumble_.set (fs, 55.0);
        balance_.prepare (fs); wander_.prepare (fs); wander_.setShape (dsp::Lfo::Shape::drift);
    }
    void clear() noexcept override
    {
        press_.clear(); open_.clear(); chain_.clear(); in_.reset(); out_.reset(); body_.reset(); slope_.reset(); rumble_.reset();
        wander_.reset(); phase_ = back_ = 0.0; count_ = 0;
    }
    void tune() noexcept
    {
        const double fs = sampleRate(), f = std::exp (corner_.value());
        in_.set (fs, 1.5 * f, 0.60); out_.set (fs, f, 0.85); slope_.set (fs, 1.1 * f);
        lag_ = 0.50 / f;                            // seconds the filters take, given back by the clock
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note);
        delay_.to (seconds, now);
        // Dark at every time, but 600 ms are not mud: what players describe, no published corner.
        corner_.to (std::log (std::clamp (1000.0 / seconds, 2600.0, 3800.0) * (on (bright) ? 1.9 : 1.0)), now);
        tune();
        chain_.setChip (kChain, 1.5, Bucket::noise (0.8 * share (noise)));
        fb_.to (gain(), now);
        swing_.to (on (mod) ? 0.014 * share (modwidth) * share (modwidth) + 0.002 * share (modwidth) : 0.0, now);
        wander_.setRate (0.6 * value (modrate));
        balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double turn = value (modrate) / sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (corner_.moving() && --count_ <= 0) { count_ = kFilterStep; corner_.next(); tune(); }
            balance_.next();
            phase_ += turn; if (phase_ >= 1.0) phase_ -= 1.0;
            // The clock swings on a triangle that is never quite the same twice.
            const double tri = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_, swing = swing_.next() * (0.8 * tri + 0.35 * wander_.next());
            const double seconds = delay_.next() * (1.0 + swing) - lag_;
            const double x = 0.5 * ((double) l[i] + r[i]) + back_;
            const double pressed = press_.compress (x * kFullScaleVolts / 20.0e3);
            const double chained = chain_.process (in_.process (pressed).low, chain_.clockFor (seconds));
            const double w = body_.process (slope_.low (open_.expand (out_.process (chained).low, 20.0e3) / kFullScaleVolts));
            // A transistor stands in the way back: it rounds loud repeats and is what the howl runs into.
            constexpr double steep = 2.4, lean = 0.12, rest = 0.11914522061843064;
            const double g = steep * fb_.next() * rumble_.high (w) + lean;
            back_ = (g / std::sqrt (1.0 + g * g) - rest) / steep;
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * w);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * w);
        }
    }

    Compander press_, open_;
    Bucket chain_;
    dsp::Svf in_, out_;
    dsp::OnePole slope_, rumble_;
    dsp::Biquad body_;
    dsp::Lfo wander_;
    Glide delay_, corner_, fb_, swing_;
    Balance balance_;
    double phase_ = 0.0, back_ = 0.0, lag_ = 0.0;
    int count_ = 0;
};
} // namespace

void addNightBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.nightbucket"; i.name = "Night Bucket";
    i.reference = "MXR Carbon Copy";
    i.note = "A dark analog echo whose repeats melt together. A little past the middle of Regen they begin to howl, without getting out of hand. Our own design after the published controls and behavior. The slow clock of long times takes treble, as in any chip of this kind; where the filters stand was chosen by us. "
             "Bright stands for a switch of a later version, Mod Width and Mod Speed for trimmers inside the pedal. Mono, like the original.";
    i.params = {
        timeParam ("time", "Delay", 20.0, 600.0, 380.0), percentParam ("regen", "Regen", 44.0), mixParam (37.0), switchParam ("mod", "Mod", true), switchParam ("bright", "Bright", false),
        percentParam ("modwidth", "Mod Width", 40.0), hertzParam ("modrate", "Mod Speed", 0.1, 8.0, 0.7, 0.4, true), noteParam(), percentParam ("noise", "Noise", 35.0), levelParam(),
    };
    addBlock<NightBucket> (r, i);
}
} // namespace mr::delay
