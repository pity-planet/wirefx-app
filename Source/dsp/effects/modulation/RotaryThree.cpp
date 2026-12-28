// Three horns above each other, each turning at its own pace, over bass speakers that
// stand still.
#include "Rotor.h"
#include "RotaryBox.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class RotaryThree : public ModEffect
{
public:
    enum Param { speed, slow, fast, drive, mix, level, ramp, drift, separation, wobble, rotor2, rotor3, lowCut, highCut, headroom };
    explicit RotaryThree (const EffectInfo& i) : ModEffect (i, 4) {}
    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Horn 1 rpm" : (i == 1 ? "Horn 2 rpm" : "Horn 3 rpm"); }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    static constexpr double kSplit = 700.0;                             // hertz
    static constexpr double kLimit = 4.2;                               // volts: the transistor amplifiers
    static constexpr std::array<double, 3> kApart { -0.07, 0.045, 0.085 }; // speeds of the horns against the dial at full Drift
    static constexpr std::array<double, 3> kLean { 0.31, 0.43, 0.37 };  // how often a horn's axis tilts, per turn

    // Three horns, none like the next: the long one below, the short and bright one on top.
    static constexpr std::array<std::array<Voicing::Hump, 3>, 3> kMouths { {
        { { { 1500.0, 1.2, -5.0 }, { 3300.0, 1.6, 7.0 }, { 5200.0, 1.2, 3.0 } } },
        { { { 900.0, 1.6, -4.0 }, { 2100.0, 1.8, 6.0 }, { 4600.0, 1.2, -5.0 } } },
        { { { 1000.0, 1.6, 6.0 }, { 2000.0, 1.4, -5.0 }, { 3600.0, 1.0, -8.0 } } } } };

    void build() override
    {
        over_.setFactor (factor());
        split_.prepare (fs()); split_.set (kSplit);
        box_.highpass (fs(), 45.0, 0.7); driver_.lowpass (fs(), 7500.0, 0.8);
        for (size_t i = 0; i < 3; ++i)
        {
            const double z = 0.3 * (1.0 - (double) i);                  // the microphones stand level with the middle one
            mouth_[i].prepare (fs(), kMouths[i]);
            horn_[i].prepare (fs(), kHornOutlet, { { { 0.0, 0.0, z, 1.0, 1.0, 1.0 }, { 0.0, -0.5, z, 1.0, -1.0, 0.5 } } });
            rotor_[i].prepare (fs()); lean_[i].prepare (fs());
            pace_[i].prepare (fs(), 0x3A11u + 977u * (uint32_t) i);
        }
        for (size_t s = 0; s < 2; ++s) { band_[s].prepare (fs()); }
    }
    void clear() noexcept override
    {
        over_.reset(); split_.reset(); box_.reset(); driver_.reset();
        for (size_t i = 0; i < 3; ++i)
        {
            pace_[i].reset(); lean_[i].reset(); mouth_[i].reset();
            rotor_[i].reset (hz_ * speedOf (i, 0.0), (double) i / 3.0);
            horn_[i].reset (angle (i));
        }
        for (size_t s = 0; s < 2; ++s) { band_[s].reset(); }
    }
    void dials() noexcept override
    {
        hz_ = value (picked (speed) == 0 ? slow : fast);
        drift_ = value (drift) / 100.0; wobble_ = value (wobble) / 100.0;
        const double apart = value (separation) / 100.0;
        for (auto& r : rotor_) r.times (value (ramp), value (ramp), 1.0e3, 1.0);
        for (auto& h : horn_) h.place (0.8, 130.0 * apart, 1.0);
        // First horn to the left, second in the middle, third to the right.
        const double gain[3] { 1.0, gainOf (rotor2), gainOf (rotor3) };
        for (size_t i = 0; i < 3; ++i)
        {
            const double a = 0.25 * kPi * (1.0 + 0.8 * apart * ((double) i - 1.0));
            to (left_[i], gain[i] * std::cos (a) * kRoot / kThree); to (right_[i], gain[i] * std::sin (a) * kRoot / kThree);
        }
        // 3 dB more into the amplifiers with every step, unchanged at 1, 0.75 dB more behind them.
        const double g = dsp::dbToGain (value (headroom)), d = 3.0 * (value (drive) - 1.0);
        const EvenBlend b (value (mix));
        to (into_, g * dsp::dbToGain (d)); to (after_, dsp::dbToGain (-0.75 * d) / g);
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
        for (size_t s = 0; s < 2; ++s) { band_[s].set (value (lowCut), value (highCut)); }
    }
    double gainOf (int dial) const noexcept { return value (dial) <= -59.9 ? 0.0 : dsp::dbToGain (value (dial)); }
    // A fixed difference and a slow random one that is a third as large.
    double speedOf (size_t i, double random) const noexcept { return 1.0 + drift_ * (kApart[i] + 0.025 * random); }
    // A loose bearing: the horn leads and lags by up to a twelfth of a turn, out of step with its rotation.
    double angle (size_t i) const noexcept { return rotor_[i].turns() + wobble_ / 12.0 * sine (lean_[i].at ((double) i / 3.0)); }

    void beforeBlock (int) noexcept override { for (size_t i = 0; i < 3; ++i) tacho_.show (i, rotor_[i].hz()); }
    void frame (double& l, double& r) noexcept override
    {
        const double x = after_.next() * over_.process (into_.next() * 0.5 * (l + r), [] (double v) noexcept { return rail (v, kLimit); });
        const auto band = split_.process (x);
        const double bass = box_.process (band.low), treble = driver_.process (band.high);
        double a = bass, b = bass;
        for (size_t i = 0; i < 3; ++i)
        {
            double p = 0.0, q = 0.0;
            horn_[i].process (mouth_[i].process (treble), angle (i), p, q);
            a += left_[i].next() * p; b += right_[i].next() * q;
            const double hz = hz_ * speedOf (i, pace_[i].next (0.15));
            rotor_[i].advance (hz);
            lean_[i].setHz (kLean[i] * rotor_[i].hz()); lean_[i].advance();
        }
        a = band_[0].process (a); b = band_[1].process (b);
        const double dry = dry_.next(), wet = wet_.next(), out = level_.next();
        l = out * (dry * l + wet * a);
        r = out * (dry * r + wet * b);
    }

    static constexpr double kRoot = 1.41421356237309505, kThree = 1.73205080756887729;
    dsp::Oversampler over_;
    BandSplit split_;
    dsp::Biquad box_, driver_;
    std::array<Radiator<2>, 3> horn_;
    std::array<Voicing, 3> mouth_;
    std::array<Rotor, 3> rotor_;
    Tacho<3> tacho_;
    std::array<Phase, 3> lean_;
    std::array<Wander, 3> pace_;
    std::array<WetBand, 2> band_;
    std::array<Ramp, 3> left_, right_;
    Ramp into_, after_, dry_, wet_, level_;
    double hz_ = 0.9, drift_ = 0.3, wobble_ = 0.1;
};
} // namespace

void addThreeRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-three";
    i.name = "Three Horn Tower";
    i.reference = "Yamaha RA-200";
    i.method = Method::behavioural;
    i.note = "Follows the published speaker layout, three horns over fixed bass speakers with transistor amplifiers, and the published controls of the source model. "
             "Each horn has its own length and with it its own voice. Those, the speeds, the crossover at 700 Hz, ramp, drift, wobble and the radiation of the horns are choices. The stereo input is summed. Level and Headroom are additions.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast" }, 1),
        hertz ("slow", "Slow Speed", 0.2f, 3.0f, 0.9f, 1.0f, true),
        hertz ("fast", "Fast Speed", 3.0f, 10.0f, 6.5f, 1.0f, true),
        knob ("drive", "Drive", 3.0f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        timeSeconds ("ramp", "Ramp Time", 0.2f, 8.0f, 1.5f),
        percent ("drift", "Rotor Drift", 60.0f),
        percent ("separation", "Separation", 100.0f),
        percent ("wobble", "Wobble", 60.0f),
        decibels ("rotor2", "Rotor 2 Level", -60.0f, 6.0f, 0.0f),
        decibels ("rotor3", "Rotor 3 Level", -60.0f, 6.0f, 0.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 500.0f, 20.0f, 0.387f, false),
        hertz ("highcut", "High Cut", 1000.0f, 20000.0f, 12000.0f, 0.408f, false),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
    };
    addBlock<RotaryThree> (r, i);
}
} // namespace mr::modulation
