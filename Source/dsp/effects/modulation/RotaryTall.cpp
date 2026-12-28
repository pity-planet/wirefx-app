// The tall cabinet: horn on top, drum far below it with a shelf in between, a large box
// that hums along, and the balanced amplifier that bends early and evenly.
#include "Rotor.h"
#include "RotaryAmp.h"
#include "RotaryBox.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class TallRotary : public ModEffect
{
public:
    enum Param { speed, drive, hornLevel, drumLevel, distance, mix, ramp, slow, fast, spread, depth, level, headroom };
    explicit TallRotary (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return 0.3; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Horn rpm" : "Drum rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    // Seconds to 90 % of the way at Ramp 1. Published observations: 1 to 3 s for the horn, 5
    // to 9 s for the drum. The horn is quicker up than down, the heavy drum the other way.
    static constexpr double kHornUp = 1.3, kHornDown = 2.1, kDrumUp = 6.8, kDrumDown = 5.6;
    static constexpr double kDrumSlow = 40.0 / 48.0, kDrumFast = 342.0 / 400.0; // of the horn's speed

    void build() override
    {
        over_.setFactor (factor());
        amp_.prepare (rate(), false);
        crossover_.prepare (fs());
        air_.prepare (fs(), kTallBox);
        // Height, width, depth and the slanted way of a box of 41 by 29 by 20.5 inches.
        wood_.prepare (fs(), { { 2.08, 1.47, 1.04, 1.78 }, 0.11, 2600.0, 0.24 });
        body_.prepare (fs(), { { { 98.0, 1.3, 4.0 }, { 380.0, 1.2, -3.5 }, { 1150.0, 1.6, 3.0 } } });
        horn_.prepare (fs()); drum_.prepare (fs());
    }
    void clear() noexcept override
    {
        over_.reset(); amp_.reset(); crossover_.reset(); wood_.reset(); body_.reset();
        horn_.reset (hornHz_); drum_.reset (drumHz_);
        air_.reset (horn_.turns(), -drum_.turns());
    }
    void dials() noexcept override
    {
        const double low = value (slow), high = value (fast), slower = value (ramp);
        horn_.times (kHornUp * slower, kHornDown * slower, std::max (1.0, high - low), 0.5);
        drum_.times (kDrumUp * slower, kDrumDown * slower, std::max (1.0, kDrumFast * high - kDrumSlow * low), 0.5);
        const int gear = picked (speed);
        hornHz_ = gear == 0 ? low : (gear == 1 ? high : 0.0);
        drumHz_ = hornHz_ * (gear == 0 ? kDrumSlow : kDrumFast);
        air_.place (micMetres (value (distance)), value (spread), value (depth) / 100.0);
        apart_ = std::sin (0.5 * value (spread) * kPi / 180.0);

        const DriveDial d (value (drive));
        const double g = dsp::dbToGain (value (headroom));
        const EvenBlend b (value (mix));
        to (into_, g * d.into);
        to (hornGain_, -d.after / g * dsp::dbToGain (value (hornLevel)));   // the horn's driver is connected the other way round
        to (drumGain_, d.after / g * dsp::dbToGain (value (drumLevel)));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, horn_.hz()); tacho_.show (1, drum_.hz()); }
    void frame (double& l, double& r) noexcept override
    {
        const double x = body_.process (over_.process (into_.next() * 0.5 * (l + r), [this] (double v) noexcept { return amp_.run (v); }));
        const double top = hornGain_.next() * crossover_.high.process (x), bottom = drumGain_.next() * crossover_.low.process (x);
        double a = 0.0, b = 0.0;
        air_.process (top, bottom, horn_.turns(), drum_.turns(), a, b);
        wood_.process (0.6 * top + bottom, apart_, a, b);
        horn_.advance (hornHz_); drum_.advance (drumHz_);
        const double dry = dry_.next(), wet = wet_.next(), out = level_.next();
        l = out * (dry * l + wet * a);
        r = out * (dry * r + wet * b);
    }

    dsp::Oversampler over_;
    RotaryAmp amp_;
    Crossover crossover_;
    HornAndDrum air_;
    WoodBox wood_;
    Voicing body_;
    Rotor horn_, drum_;
    Tacho<2> tacho_;
    Ramp into_, hornGain_, drumGain_, dry_, wet_, level_;
    double hornHz_ = 0.8, drumHz_ = 0.667, apart_ = 0.8;
};
} // namespace

void addTallRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-tall";
    i.name = "Tall Rotary Cabinet";
    i.reference = "Leslie 122";
    i.method = Method::behavioural;
    i.note = "Speeds, the range of the ramp times and the crossover parts follow published figures. Horn and drum move on circles in front of two microphones, with mirror images for the walls and the floor, inside a large box that rings for a tenth of a second and hums around 100 Hz; "
             "their radius, their loss towards the back and all of the box are choices, not a measurement or an impulse response. "
             "The balanced amplifier is simplified: driver and power stage are solved from published stage values where they exist, supply voltage and power valve curves are estimates, the local feedback is only a shelf in the bass. "
             "The stereo input is summed. Brake, Ramp, the rates, Mic Angle, Depth, Level and Headroom are additions.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast", "Brake" }, 0),
        knob ("drive", "Drive", 3.0f),
        decibels ("hornlevel", "Horn Level", -24.0f, 6.0f, 0.0f),
        decibels ("drumlevel", "Drum Level", -24.0f, 6.0f, 0.0f),
        percent ("distance", "Mic Distance", 25.0f),
        percent ("mix", "Mix", 100.0f),
        { "ramp", "Ramp", Unit::ratio, 0.25f, 4.0f, 1.0f, 0.431f },
        hertz ("slow", "Slow Rate", 0.2f, 2.0f, 0.8f, 1.0f, true),
        hertz ("fast", "Fast Rate", 3.0f, 10.0f, 6.67f, 1.0f, true),
        degrees ("spread", "Mic Angle", 120.0f),
        percent ("depth", "Depth", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
    };
    addBlock<TallRotary> (r, i);
}
} // namespace mr::modulation
