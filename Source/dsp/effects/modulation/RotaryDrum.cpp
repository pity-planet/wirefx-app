// A guitar speaker that fires into one foam drum. The ends of its range stay with the
// amplifier in front and do not turn.
#include "Rotor.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class RotaryDrum : public ModEffect
{
public:
    enum Param { speed, drive, tone, distance, mix, ramp, slow, fast, spread, depth, level, headroom };
    explicit RotaryDrum (const EffectInfo& i) : ModEffect (i, 2) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Drum rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    // A drum of 15 inches; its scoop sounds from about two thirds of the radius. The foam
    // keeps more of the treble than the wood of the big cabinets.
    static constexpr Outlet kOutlet { 0.13, 0.4, 0.3, 900.0 };
    static constexpr double kUp = 2.6, kDown = 3.2;   // seconds to 90 %, a choice for the light drum
    static constexpr double kVolts = 5.0;             // where the preamp bends
    static constexpr double kLow = 150.0, kHigh = 4000.0;

    void build() override
    {
        over_.setFactor (factor());
        // Low box on the floor, the microphones level with the drum.
        drum_.prepare (fs(), kOutlet, { { { 0.0, 0.0, 0.0, 1.0, 1.0, 1.0 }, { 0.0, -0.36, 0.0, 1.0, -1.0, 0.5 }, { 0.0, 0.0, 0.6, 1.0, 1.0, 0.45 } } });
        rotor_.prepare (fs());
        low_.set (fs(), kLow); high_.set (fs(), kHigh); foam_.set (fs(), 4500.0);
        box_.highpass (fs(), 70.0, 0.8);
    }
    void clear() noexcept override
    {
        over_.reset(); low_.reset(); high_.reset(); foam_.reset(); box_.reset(); cone_.reset();
        rotor_.reset (hz_); drum_.reset (rotor_.turns());
    }
    void dials() noexcept override
    {
        const double low = value (slow), high = value (fast);
        rotor_.times (kUp * value (ramp), kDown * value (ramp), std::max (1.0, high - low), 0.5);
        hz_ = picked (speed) == 0 ? low : (picked (speed) == 1 ? high : 0.0);
        drum_.place (micMetres (value (distance)), value (spread), value (depth) / 100.0);
        cone_.set (fs(), 3600.0 * std::exp2 ((value (tone) - 5.0) / 6.0), 0.8);
        // Drive: up to 30 dB into a round limit, a third of it kept behind it.
        const double g = dsp::dbToGain (value (headroom)), d = 3.0 * value (drive);
        const EvenBlend b (value (mix));
        to (into_, g * dsp::dbToGain (d) / kVolts); to (after_, 0.82 * kVolts * dsp::dbToGain (-0.67 * d) / g);
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, rotor_.hz()); }
    void frame (double& l, double& r) noexcept override
    {
        double x = after_.next() * over_.process (into_.next() * 0.5 * (l + r), [] (double v) noexcept { return soft (v); });
        x = foam_.low (cone_.process (box_.process (x)).low);
        const double bottom = low_.low (x), top = high_.high (x);
        double a = bottom + top, b = a;
        drum_.process (x - a, rotor_.turns(), a, b);
        rotor_.advance (hz_);
        const double dry = dry_.next(), wet = wet_.next(), out = level_.next();
        l = out * (dry * l + wet * a);
        r = out * (dry * r + wet * b);
    }

    dsp::Oversampler over_;
    Radiator<3> drum_;
    Rotor rotor_;
    Tacho<1> tacho_;
    dsp::OnePole low_, high_, foam_;
    dsp::Biquad box_;
    dsp::Svf cone_;
    Ramp into_, after_, dry_, wet_, level_;
    double hz_ = 0.667;
};
} // namespace

void addDrumRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-drum";
    i.name = "Single Drum Rotary";
    i.reference = "Fender Vibratone (Leslie 16)";
    i.method = Method::behavioural;
    i.note = "Follows the published drum size and speeds. The crossover, 150 Hz and 4 kHz, the ramp times, the speaker's range and the radiation are choices. What stays with the guitar amplifier in the original is heard here through the same speaker, without turning. "
             "Drive is a round limit that stands for the amplifier in front. The stereo input is summed. Brake, Ramp, the rates, Mic Angle, Depth, Level and Headroom are additions.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast", "Brake" }, 0),
        knob ("drive", "Drive", 0.0f),
        knob ("tone", "Tone", 5.0f),
        percent ("distance", "Mic Distance", 30.0f),
        percent ("mix", "Mix", 100.0f),
        { "ramp", "Ramp", Unit::ratio, 0.25f, 4.0f, 1.0f, 0.431f },
        hertz ("slow", "Slow Rate", 0.2f, 2.0f, 0.667f, 1.0f, true),
        hertz ("fast", "Fast Rate", 3.0f, 10.0f, 5.67f, 1.0f, true),
        degrees ("spread", "Mic Angle", 90.0f),
        percent ("depth", "Depth", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
    };
    addBlock<RotaryDrum> (r, i);
}
} // namespace mr::modulation
