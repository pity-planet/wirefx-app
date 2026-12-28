// Two discrete gain stages as in the Blues Driver, with other diodes between them and a choice of how much
// bottom goes into the tone control.
#include "BluesEngine.h"
#include "CoreDrive.h"

namespace mr::drive
{
namespace
{
enum Control { hawDrive, hawTone, hawLevel, hawClip, hawBody, hawVolts };

EffectInfo hawthorn()
{
    EffectInfo i;
    i.id = "drive.hawthorn"; i.name = "Hawthorn Drive"; i.category = "Drive"; i.reference = "Keeley Mk3 Driver (Andy Timmons)";
    i.note = "The maker calls it a blues driver circuit whose JFETs, diodes and op-amps all clip, and names what the two switches do: Clipping AT is an uneven pair of LEDs, RK two germanium diodes; "
             "Low End AT is the lean voicing of a drive pedal, RK the Phat Boost. No values are published. The two discrete stages, their networks and the bass lift are solved as in the BD-2 with Keeley's known changes; "
             "a second diode in one LED's branch, the diodes' place between the stages, and AT's 18 nF against the 101 nF of RK in front of the tone control, are our reading. "
             "There the LEDs stay out of the way until you play hard, and the germanium pair bends early and softly. 9 or 18 V, as with the original.";
    i.method = Method::behavioural;
    i.params = { { "drive", "Drive", mr::Unit::none, 0.0f, 10.0f, 2.5f }, { "tone", "Tone", mr::Unit::none, 0.0f, 10.0f, 5.0f }, { "level", "Level", mr::Unit::none, 0.0f, 10.0f, 5.5f },
                 { "clip", "Clipping", mr::Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "AT LEDs", "RK Germanium" } },
                 { "body", "Low End", mr::Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "AT Lean", "RK Phat" } },
                 { "voltage", "Voltage", mr::Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "9 V", "18 V" } } };
    return i;
}

class HawthornEngine
{
public:
    static constexpr int kOver = 8;
    struct State { blues::Engine::State pedal; dsp::OnePole first, second; };

    void prepare (double rate)
    {
        rate_ = rate; pedal_.prepare (rate);
        // An LED one way; an LED and a silicon diode in series the other, as one exponential.
        constexpr double led = 2.8e-19, ledN = 1.9, silicon = 2.52e-9, siliconN = 1.752, germanium = 2.0e-7, germaniumN = 1.35;
        const double both = std::exp ((ledN * std::log (led) + siliconN * std::log (silicon)) / (ledN + siliconN));
        for (int k = 0; k < 8; ++k)
        {
            auto& v = values_[k]; v = {};
            const bool rk = (k & 1) != 0, phat = (k & 2) != 0, high = (k & 4) != 0;
            v.supply = high ? 17.6 : 8.6; v.railHigh = v.supply - 1.0; v.railLow = 1.0; v.inputCap = 100e-9;
            v.diodes = rk ? blues::DiodeParts { germanium, germaniumN, germanium, germaniumN } : blues::DiodeParts { led, ledN, both, ledN + siliconN };
            v.high = phat ? 101e-9 : 18e-9;
        }
        pedal_.values (values_[0]);
    }
    void choose (const double* p) noexcept { pedal_.values (values_[(p[hawClip] > 0.5 ? 1 : 0) + (p[hawBody] > 0.5 ? 2 : 0) + (p[hawVolts] > 0.5 ? 4 : 0)]); }
    void knobs (const double* p) noexcept
    {
        const double l = p[hawLevel] / 10.0;
        pedal_.gain (blues::BluesEffect::share (p[hawDrive] / 10.0));
        pedal_.tone (p[hawTone] / 10.0, l < 0.5 ? 0.3 * l : 0.15 + 1.7 * (l - 0.5));
    }
    void settle (State& s) const noexcept { pedal_.settle (s.pedal); s.first.set (rate_, 1.59); s.second.set (rate_, 1.59); s.first.reset(); s.second.reset(); }
    double run (State& s, double x) const noexcept { return 0.9919 * s.second.high (s.first.high (pedal_.run (s.pedal, x))); }
    static bool sane (const State& s) noexcept { return std::isfinite (s.pedal.k + s.pedal.z + s.pedal.one.i + s.pedal.two.i + s.pedal.v); }

private:
    blues::Engine pedal_;
    blues::Values values_[8];
    double rate_ = 384000.0;
};
} // namespace

void addHawthornDrive (Registry& r) { r.add ({ hawthorn(), [] { return std::make_unique<CoreDrive<HawthornEngine>> (hawthorn()); } }); }
} // namespace mr::drive
