// The short cabinet: horn and drum close together in one small box, so that a part of their
// sound gets out past the rotors, a darker horn that honks, and the amplifier with
// feedback around everything, clean for longer and harder at the end.
#include "Rotor.h"
#include "RotaryAmp.h"
#include "RotaryBox.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class ShortRotary : public ModEffect
{
public:
    enum Param { speed, drive, hornLevel, drumLevel, distance, mix, ramp, slow, fast, spread, depth, level, headroom };
    explicit ShortRotary (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return 0.3; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Horn rpm" : "Drum rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    static constexpr double kHornUp = 1.05, kHornDown = 1.7, kDrumUp = 5.4, kDrumDown = 5.1; // seconds to 90 %, within the published ranges
    static constexpr double kDrumSlow = 40.0 / 48.0, kDrumFast = 342.0 / 400.0;              // of the horn's speed
    static constexpr double kThrough = 0.22;                                                  // of the sound out of the slots, past the rotors

    void build() override
    {
        over_.setFactor (factor());
        amp_.prepare (rate(), true);
        // 16 ohm parts for one corner of 800 Hz, flatter in the horn's branch.
        low_.lowpass (fs(), 800.0, 0.62); high_.highpass (fs(), 800.0, 0.8);
        driver_.lowpass (fs(), 4600.0, 0.9); cone_.highpass (fs(), 62.0, 0.9);
        floor_.prepare (fs()); floor_.set (200.0);
        hornAir_.prepare (fs(), kHornOutlet, kShortBox.hornPaths()); drumAir_.prepare (fs(), kDrumOutlet, kShortBox.drumPaths());
        wood_.prepare (fs(), { { 0.94, 0.71, 0.52, 0.61 }, 0.045, 3400.0, 0.30 });
        body_.prepare (fs(), { { { 175.0, 1.4, 4.0 }, { 640.0, 1.1, -4.0 }, { 1750.0, 1.5, 4.0 } } });
        horn_.prepare (fs()); drum_.prepare (fs());
    }
    void clear() noexcept override
    {
        over_.reset(); amp_.reset(); wood_.reset(); body_.reset(); floor_.reset();
        for (auto* f : { &low_, &high_, &driver_, &cone_ }) f->reset();
        horn_.reset (hornHz_); drum_.reset (drumHz_);
        hornAir_.reset (horn_.turns()); drumAir_.reset (-drum_.turns());
    }
    void dials() noexcept override
    {
        const double low = value (slow), high = value (fast), slower = value (ramp);
        horn_.times (kHornUp * slower, kHornDown * slower, std::max (1.0, high - low), 0.5);
        drum_.times (kDrumUp * slower, kDrumDown * slower, std::max (1.0, kDrumFast * high - kDrumSlow * low), 0.5);
        const int gear = picked (speed);
        hornHz_ = gear == 0 ? low : (gear == 1 ? high : 0.0);
        drumHz_ = hornHz_ * (gear == 0 ? kDrumSlow : kDrumFast);
        hornAir_.place (micMetres (value (distance)), value (spread), value (depth) / 100.0);
        drumAir_.place (micMetres (value (distance)), value (spread), value (depth) / 100.0);
        apart_ = std::sin (0.5 * value (spread) * kPi / 180.0);

        const DriveDial d (value (drive));
        const double g = dsp::dbToGain (value (headroom));
        const EvenBlend b (value (mix));
        constexpr double even = 0.72;                                   // the bleeding and the humps make it louder
        to (into_, g * d.into);
        to (hornGain_, -even * d.after / g * dsp::dbToGain (value (hornLevel)));
        to (drumGain_, even * d.after / g * dsp::dbToGain (value (drumLevel)));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, horn_.hz()); tacho_.show (1, drum_.hz()); }
    void frame (double& l, double& r) noexcept override
    {
        const double x = body_.process (over_.process (into_.next() * 0.5 * (l + r), [this] (double v) noexcept { return amp_.run (v); }));
        const double top = driver_.process (hornGain_.next() * high_.process (x));
        const auto bottom = floor_.process (cone_.process (drumGain_.next() * low_.process (x)));
        const double past = bottom.low + kThrough * (bottom.high + top);
        double a = past, b = past;
        hornAir_.process (top, horn_.turns(), a, b);
        drumAir_.process (bottom.high, -drum_.turns(), a, b);
        wood_.process (top + 0.7 * bottom.high, apart_, a, b);
        horn_.advance (hornHz_); drum_.advance (drumHz_);
        const double dry = dry_.next(), wet = wet_.next(), out = level_.next();
        l = out * (dry * l + wet * a);
        r = out * (dry * r + wet * b);
    }

    dsp::Oversampler over_;
    RotaryAmp amp_;
    dsp::Biquad low_, high_, driver_, cone_;
    BandSplit floor_;
    Radiator<5> hornAir_;
    Radiator<3> drumAir_;
    WoodBox wood_;
    Voicing body_;
    Rotor horn_, drum_;
    Tacho<2> tacho_;
    Ramp into_, hornGain_, drumGain_, dry_, wet_, level_;
    double hornHz_ = 0.8, drumHz_ = 0.667, apart_ = 0.8;
};
} // namespace

void addShortRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-short";
    i.name = "Short Rotary Cabinet";
    i.reference = "Leslie 145";
    i.method = Method::behavioural;
    i.note = "Speeds and the range of the ramp times follow published figures. Horn and drum move on circles in front of two microphones, with mirror images for the walls and the floor; in the small box a part of the sound gets out through the slots without turning. "
             "The box, the driver's range, the 800 Hz crossover's shape and the radiation are choices, not a measurement or an impulse response. "
             "Of the amplifier only the topology is published: a long-tailed pair, two 6550 and feedback around the output transformer. Its values and the 12 dB of feedback are estimates. "
             "The stereo input is summed. Brake, Ramp, the rates, Mic Angle, Depth, Level and Headroom are additions.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast", "Brake" }, 1),
        knob ("drive", "Drive", 5.0f),
        decibels ("hornlevel", "Horn Level", -24.0f, 6.0f, 0.0f),
        decibels ("drumlevel", "Drum Level", -24.0f, 6.0f, 0.0f),
        percent ("distance", "Mic Distance", 40.0f),
        percent ("mix", "Mix", 100.0f),
        { "ramp", "Ramp", Unit::ratio, 0.25f, 4.0f, 1.0f, 0.431f },
        hertz ("slow", "Slow Rate", 0.2f, 2.0f, 0.8f, 1.0f, true),
        hertz ("fast", "Fast Rate", 3.0f, 10.0f, 6.67f, 1.0f, true),
        degrees ("spread", "Mic Angle", 120.0f),
        percent ("depth", "Depth", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
    };
    addBlock<ShortRotary> (r, i);
}
} // namespace mr::modulation
