// Rotary cabinet for the stage: both rotors with a microphone distance of their own, speeds
// and run-up times as its manual prints them, and a drive that keeps its loudness.
#include "Rotor.h"
#include "RotaryBox.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
// Value of a knob whose manual gives the figures at its left end, at twelve, at three and at
// its right end.
double printed (const std::array<double, 4>& v, double knob) noexcept
{
    constexpr std::array<double, 4> at { 0.0, 5.0, 8.0, 10.0 };
    for (size_t i = 0; i < 3; ++i) if (knob <= at[i + 1]) return dsp::lerp (v[i], v[i + 1], (knob - at[i]) / (at[i + 1] - at[i]));
    return v[3];
}

class RotaryStage : public ModEffect
{
public:
    enum Param { speed, fast, balance, drive, low, high, slow, acceleration, mode, level };
    explicit RotaryStage (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return 0.3; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Horn rpm" : "Drum rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    void build() override
    {
        over_.setFactor (factor());
        flat_.set (fs(), 14.0); level_.set (fs(), 8.0); thump_.set (fs(), 160.0); fizz_.set (fs(), 5200.0);
        split_.prepare (fs()); split_.set (800.0);
        horn_.prepare (fs(), kHorn, kTallBox.hornPaths()); drum_.prepare (fs(), kDrum, kTallBox.drumPaths());
        still_.prepare (fs()); still_.set (180.0);
        neutral_.prepare (fs(), { { { 90.0, 0.8, 1.0 }, { 420.0, 1.0, -1.0 }, { 3000.0, 1.0, 0.5 } } });
        bright_.prepare (fs(), { { { 90.0, 0.8, 0.5 }, { 1400.0, 0.7, 3.5 }, { 4200.0, 0.8, 4.5 } } });
        organ_.prepare (fs(), { { { 105.0, 1.0, 4.5 }, { 700.0, 0.8, -3.0 }, { 2100.0, 1.1, 5.0 } } });
        driver_.lowpass (fs(), 6500.0, 0.75);
        top_.prepare (fs()); bottom_.prepare (fs());
        for (auto* l : { &voiceA_, &voiceB_ }) l->seconds (fs(), 0.012);
    }
    void clear() noexcept override
    {
        over_.reset(); flat_.reset(); level_.reset(); thump_.reset(); fizz_.reset(); split_.reset(); still_.reset();
        neutral_.reset(); bright_.reset(); organ_.reset(); driver_.reset();
        top_.reset (topHz_); bottom_.reset (bottomHz_, 0.25);
        horn_.reset (top_.turns()); drum_.reset (-bottom_.turns());
        voiceA_.snap (picked (mode) == 1 ? 1.0 : 0.0); voiceB_.snap (picked (mode) == 2 ? 1.0 : 0.0);
    }
    void dials() noexcept override
    {
        const double f = value (fast) / 10.0, s = std::pow (value (slow) / 10.0, 1.1), a = value (acceleration);
        const std::array<double, 2> hornHz { 0.13 + 2.49 * s, 2.72 + 5.44 * f }, drumHz { 0.12 + 2.39 * s, 2.60 + 5.20 * f };
        const int gear = picked (speed);
        topHz_ = gear == 2 ? 0.0 : hornHz[(size_t) gear]; bottomHz_ = gear == 2 ? 0.0 : drumHz[(size_t) gear];
        top_.times (printed ({ 0.5, 0.5, 2.0, 8.0 }, a), printed ({ 0.8, 0.8, 3.2, 8.0 }, a), std::max (1.0, hornHz[1] - hornHz[0]), 0.6);
        bottom_.times (printed ({ 0.5, 4.2, 8.0, 8.0 }, a), printed ({ 0.8, 4.2, 8.0, 8.0 }, a), std::max (1.0, drumHz[1] - drumHz[0]), 0.6);

        // First half of either knob: from the still sound to the turning one. Second half: the
        // microphones move away from it.
        const auto share = [] (double k) { return std::min (1.0, k / 5.0); };
        const auto metres = [] (double k) { return 0.42 * std::pow (4.5, std::max (0.0, k - 5.0) / 5.0); };
        horn_.place (metres (value (high)), 150.0, 1.0); drum_.place (metres (value (low)), 150.0, 1.0);
        const Blend b (value (balance) * 10.0);
        const double hi = share (value (high)), lo = share (value (low));
        to (hornWet_, b.wet * std::sqrt (hi)); to (hornDry_, 0.7 * b.wet * std::sqrt (1.0 - hi));
        to (drumWet_, b.dry * std::sqrt (lo)); to (drumDry_, 0.7 * b.dry * std::sqrt (1.0 - lo));

        const double d = value (drive) / 10.0, push = std::pow (22.0, d);
        to (push_, push / kVolts); to (after_, kVolts / std::pow (push, 0.72 - 0.10 * d));
        bent_ = std::min (1.0, 4.0 * d);
        to (out_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, top_.hz()); tacho_.show (1, bottom_.hz()); }
    void frame (double& l, double& r) noexcept override
    {
        const double push = push_.next(), after = after_.next();
        double x = flat_.high (0.5 * (l + r));
        // Power valves near their limit: less bass gets in, both halves bend, one of them sooner.
        const double tight = x - 0.35 * bent_ * thump_.low (x);
        x = after * over_.process (push * tight, [this] (double v) noexcept { const double u = v + 0.18 * bent_; return soft (u) - soft (0.18 * bent_) + (1.0 - bent_) * (v - soft (v)); });
        x = level_.high (x);                                    // two halves that bend unevenly leave an offset
        x -= 0.5 * bent_ * fizz_.high (x);
        const double a = voiceA_.next (picked (mode) == 1 ? 1.0 : 0.0), b = voiceB_.next (picked (mode) == 2 ? 1.0 : 0.0);
        const double n = neutral_.process (x), h = bright_.process (x), k = organ_.process (x);
        x = n + a * (h - n) + b * (k - n);

        const auto band = split_.process (x);
        const auto under = still_.process (band.low);           // the drum does nothing to what is longer than itself
        double left = 0.0, right = 0.0;
        horn_.process (hornWet_.next() * driver_.process (band.high), top_.turns(), left, right);
        const double drumWet = drumWet_.next(), drumDry = drumDry_.next();
        drum_.process (drumWet * under.high, -bottom_.turns(), left, right);
        const double both = hornDry_.next() * band.high + drumDry * band.low + drumWet * under.low, out = out_.next();
        top_.advance (topHz_); bottom_.advance (bottomHz_);
        l = out * (left + both); r = out * (right + both);
    }

    static constexpr double kVolts = 4.0;
    // A horn without its deflector and a deep scoop: both throw further and leave less behind them.
    static constexpr Outlet kHorn { 0.19, 0.28, 0.24, 2000.0 }, kDrum { 0.13, 0.28, 0.2, 450.0 };
    dsp::Oversampler over_;
    dsp::OnePole flat_, thump_, fizz_, level_;
    BandSplit split_, still_;
    Radiator<5> horn_;
    Radiator<3> drum_;
    Voicing neutral_, bright_, organ_;
    dsp::Biquad driver_;
    Rotor top_, bottom_;
    Tacho<2> tacho_;
    Lag voiceA_, voiceB_;
    Ramp hornWet_, hornDry_, drumWet_, drumDry_, push_, after_, out_;
    double topHz_ = 0.8, bottomHz_ = 0.76, bent_ = 0.0;
};
} // namespace

void addStageRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-stage";
    i.name = "Stage Rotary";
    i.reference = "Neo Instruments Ventilator";
    i.method = Method::behavioural;
    i.note = "Speeds, run-up and slow-down times, the crossover at 800 Hz, what each knob does and in which half of its turn follow the printed figures of the second version's manual. "
             "Horn and drum move on circles in front of two microphones with mirror images for the walls, as in our other cabinets; here each has a distance of its own. "
             "Drive, the three voicings and every size in the room are ours. The stereo input is summed. The unit steers it with two foot switches, here Speed.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast", "Stop" }, 0),
        knob ("fast", "Fast Speed", 7.5f),
        knob ("balance", "Balance", 5.0f),
        knob ("drive", "Drive", 2.5f),
        knob ("low", "Mix/Dist Lo", 5.5f),
        knob ("high", "Mix/Dist Hi", 6.0f),
        knob ("slow", "Slow Speed", 3.0f),
        knob ("acceleration", "Acceleration", 6.0f),
        choice ("mode", "Mode", { "Git 1", "Git 2", "Key" }, 0),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
    };
    addBlock<RotaryStage> (r, i);
}
} // namespace mr::modulation
