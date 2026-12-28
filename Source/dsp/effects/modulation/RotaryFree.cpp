// A rotary speaker without a model: every speed and time is a dial.
#include "Rotor.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class RotaryFree : public ModEffect
{
public:
    enum Param { speed, slow, fast, balance, drive, distance, rise, fall, level, direct };
    explicit RotaryFree (const EffectInfo& i) : ModEffect (i, 2) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Rotor rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    static constexpr double kVolts = 5.0, kLean = 0.25;
    static constexpr Box kBox { 0.7, 0.5, 0.8, 0.3, 0.55 };

    void build() override
    {
        over_.setFactor (factor());
        split_.prepare (fs()); split_.set (800.0);
        air_.prepare (fs(), kBox);
        rotor_.prepare (fs());
        flat_.set (fs(), 15.0);
    }
    void clear() noexcept override
    {
        over_.reset(); split_.reset(); flat_.reset();
        rotor_.reset (hz_); air_.reset (rotor_.turns(), -rotor_.turns());
    }
    void dials() noexcept override
    {
        hz_ = value (picked (speed) == 0 ? slow : fast);
        rotor_.times (value (rise), value (fall), 1.0e3, 1.0);          // a plain exponential
        air_.place (micMetres (value (distance)), 120.0, 1.0);
        const Blend b (value (balance));
        const double d = 0.3 * value (drive), out = value (level) <= -59.9 ? 0.0 : dsp::dbToGain (value (level));
        to (into_, dsp::dbToGain (d) / kVolts); to (after_, kVolts * dsp::dbToGain (-0.7 * d));
        to (drum_, out * b.dry); to (horn_, out * b.wet); to (direct_, value (direct) / 100.0);
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, rotor_.hz()); }
    void frame (double& l, double& r) noexcept override
    {
        // The preamp bends one half of the wave a little earlier than the other.
        const double x = flat_.high (after_.next() * over_.process (into_.next() * 0.5 * (l + r), [] (double v) noexcept { return (soft (v + kLean) - soft (kLean)) / 0.94; }));
        const auto band = split_.process (x);
        double a = 0.0, b = 0.0;
        air_.process (horn_.next() * band.high, drum_.next() * band.low, rotor_.turns(), rotor_.turns(), a, b);
        rotor_.advance (hz_);
        const double direct = direct_.next();
        l = direct * l + a;
        r = direct * r + b;
    }

    dsp::Oversampler over_;
    BandSplit split_;
    HornAndDrum air_;
    Rotor rotor_;
    Tacho<1> tacho_;
    dsp::OnePole flat_;
    Ramp into_, after_, horn_, drum_, direct_;
    double hz_ = 0.8;
};
} // namespace

void addFreeRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-free";
    i.name = "Free Rotary";
    i.method = Method::behavioural;
    i.note = "Follows the published control list of a digital unit; all physical ranges are choices. Horn and drum turn at the speed of the dial, in opposite directions, and reach a new one exponentially. "
             "The preamp is one gently uneven curve. The stereo input is summed for the speaker and stays stereo in Direct Mix.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast" }, 0),
        hertz ("slow", "Slow Rate", 0.1f, 3.0f, 0.8f, 0.371f, true),
        hertz ("fast", "Fast Rate", 2.0f, 12.0f, 6.7f, 0.56f, true),
        percent ("balance", "Rotor / Horn", 50.0f),
        percent ("drive", "Drive", 15.0f),
        percent ("distance", "Mic Distance", 40.0f),
        timeSeconds ("rise", "Rise Time", 0.1f, 10.0f, 2.0f, 0.289f),
        timeSeconds ("fall", "Fall Time", 0.1f, 10.0f, 3.0f, 0.289f),
        decibels ("level", "Effect Level", -60.0f, 12.0f, 0.0f),
        percent ("direct", "Direct Mix", 0.0f),
    };
    addBlock<RotaryFree> (r, i);
}
} // namespace mr::modulation
