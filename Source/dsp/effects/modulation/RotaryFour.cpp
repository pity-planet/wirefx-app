// Four sounds of one pedal: a rotary cabinet from afar, the same with the microphones on it,
// the same behind a loud stack, and that stack with a lamp-driven phase shifter instead.
#include "Rotor.h"
#include "Stages.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
// One outlet as one hears it, without a room: how far, how loud and how bright it is follows
// its angle to each of two microphones.
class Turning
{
public:
    void prepare (double sampleRate, double corner) { fs_ = sampleRate; line_.prepare ((int) (0.006 * sampleRate)); for (auto& d : dark_) d.set (sampleRate, corner); }
    void reset() noexcept { line_.reset(); for (auto& d : dark_) d.reset(); }
    struct Shape { double sway, fade, shade; };               // seconds of way, share of level and of treble lost at the back
    void process (double x, double turns, const Shape& s, double& left, double& right) noexcept
    {
        line_.push (x + 1.0e-30);
        for (size_t m = 0; m < 2; ++m)
        {
            const double a = 2.0 * kPi * (turns + (m == 0 ? -0.17 : 0.17)), near = 0.5 + 0.5 * std::cos (a);
            const double v = line_.read (2.0 + fs_ * s.sway * (1.0 - near)), low = dark_[m].low (v);
            // Loud for a short while, quiet for a long one.
            const double face = near * (0.45 + 0.55 * near), y = (1.0 - s.fade * (1.0 - face)) * (low + (1.0 - s.shade * (1.0 - face)) * (v - low));
            (m == 0 ? left : right) += y;
        }
    }
private:
    dsp::DelayLine line_;
    std::array<dsp::OnePole, 2> dark_;
    double fs_ = 48000.0;
};

class RotaryFour : public ModEffect
{
public:
    enum Param { speed, mode, rise, balance, overdrive, slow, fast, effect, direct };
    explicit RotaryFour (const EffectInfo& i) : ModEffect (i, 4) {}
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Rotor rpm"; }
    float readout (int i) const noexcept override { return tacho_.read (i); }

private:
    enum Mode { wide, close, stack, lamp };
    static constexpr double kHornToDrum = 0.88;               // the drum's speed for one of the horn

    void build() override
    {
        over_.setFactor (factor());
        flat_.set (fs(), 15.0); bass_.set (rate(), 140.0); second_.set (rate(), 30.0); top_.set (rate(), 700.0);
        box_[0].lowpass (fs(), 4600.0, 0.9); box_[1].peak (fs(), 2400.0, 1.0, 3.5); boxLow_.highpass (fs(), 85.0, 0.9);
        split_.prepare (fs()); split_.set (800.0);
        horn_.prepare (fs(), 2400.0); drum_.prepare (fs(), 500.0);
        turn_.prepare (fs()); turnDrum_.prepare (fs());
        for (auto& l : lamp_) l.prepare (fs());
        constexpr double farads[4] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };
        for (auto& side : stage_) for (size_t i = 0; i < 4; ++i) side[i].prepare (fs(), farads[i]);
        change_.prepare (fs());
    }
    void clear() noexcept override
    {
        change_.snap (picked (mode)); empty(); enter_ = 1.0;
        turn_.reset (hz_); turnDrum_.reset (kHornToDrum * hz_, 0.3);
        for (auto& l : lamp_) l.snap (glow (0.0));
    }
    void empty() noexcept
    {
        over_.reset(); flat_.reset(); bass_.reset(); second_.reset(); top_.reset(); for (auto& b : box_) b.reset(); boxLow_.reset();
        split_.reset(); horn_.reset(); drum_.reset(); for (auto& side : stage_) for (auto& s : side) s.reset();
    }
    void dials() noexcept override
    {
        hz_ = value (picked (speed) == 0 ? slow : fast);
        turn_.times (value (rise), 1.3 * value (rise), 6.0, 0.5); turnDrum_.times (2.2 * value (rise), 2.4 * value (rise), 6.0, 0.5);
        share_ = value (balance) / 10.0;
        const Blend b (10.0 * value (balance));
        to (hornGain_, b.wet); to (drumGain_, b.dry);
        const double d = value (overdrive) / 10.0;
        to (soft_, std::pow (14.0, d)); to (softAfter_, std::pow (14.0, -0.68 * d));
        to (hard_, 1.5 * std::pow (45.0, d)); to (hardAfter_, 0.42 * std::pow (45.0, -0.18 * d));
        const auto gain = [] (double k) { return 1.2 * k * k; };
        to (effect_, gain (value (effect) / 10.0)); to (direct_, gain (value (direct) / 10.0));
    }
    void beforeBlock (int) noexcept override { tacho_.show (0, turn_.hz()); }

    // The first two sounds have an amplifier that only leans; the others a loud one in two stages.
    double amplifier (double x, bool loud, double gentle, double hard) noexcept
    {
        if (! loud) { const double v = gentle * x / 4.0; return 4.0 * (soft (v + 0.12) - 0.1194); }
        const double tight = x - 0.7 * bass_.low (x), v = hard * tight / 3.0, one = v > 0.0 ? 1.15 * soft (v / 1.15) : 0.85 * soft (v / 0.85);
        const double lifted = one + 0.9 * top_.high (one);
        return 3.0 * second_.high (soft (2.2 * lifted));
    }
    double glow (double p) const noexcept { return 0.72 + 0.40 * share_ * std::sin (2.0 * kPi * p); }
    void frame (double& l, double& r) noexcept override
    {
        if (change_.step (picked (mode))) { empty(); enter_ = 0.0; }
        // What goes into the emptied amplifier and rotors fades in too, or its front would click a moment later.
        enter_ = std::min (1.0, enter_ + 1.0 / (0.012 * fs()));
        const double in = enter_ * enter_ * (3.0 - 2.0 * enter_);
        const int now = change_.now();
        const bool loud = now >= stack;
        const double inL = l, inR = r, gentle = soft_.next(), gentleAfter = softAfter_.next(), hard = hard_.next(), hardAfter = hardAfter_.next();
        double x = over_.process (0.5 * in * (inL + inR), [&] (double v) noexcept { return amplifier (v, loud, gentle, hard); });
        x = flat_.high ((loud ? hardAfter : gentleAfter) * x);
        if (loud) x = boxLow_.process (box_[1].process (box_[0].process (x)));
        double a = 0.0, b = 0.0;
        const double hornGain = hornGain_.next(), drumGain = drumGain_.next();
        if (now == lamp)
        {
            // Four unequal stages between dry and wet, both sides from one lamp a little apart.
            for (size_t s = 0; s < 2; ++s)
            {
                const double g = 1.0 / (4.7e3 + lamp_[s].next (glow (turn_.turns() + (s == 0 ? 0.0 : 0.06))));
                double y = x; for (auto& st : stage_[s]) y = st.run (y, g);
                (s == 0 ? a : b) = 0.75 * (x + y);
            }
        }
        else
        {
            for (size_t s = 0; s < 2; ++s) lamp_[s].next (glow (turn_.turns()));
            const auto band = split_.process (x);
            const Turning::Shape top = now == close ? Turning::Shape { 0.50e-3, 0.88, 0.75 } : Turning::Shape { 0.85e-3, 0.66, 0.70 };
            const Turning::Shape bottom = now == close ? Turning::Shape { 0.30e-3, 0.70, 0.60 } : Turning::Shape { 0.50e-3, 0.52, 0.60 };
            const double even = now == close ? 1.75 : 1.50;
            horn_.process (even * hornGain * band.high, turn_.turns(), top, a, b);
            drum_.process (0.95 * even * drumGain * band.low, -turnDrum_.turns(), bottom, a, b);
        }
        turn_.advance (hz_); turnDrum_.advance (kHornToDrum * hz_);
        const double e = effect_.next() * change_.gain(), d = direct_.next();
        l = d * inL + e * a; r = d * inR + e * b;
    }

    dsp::Oversampler over_;
    dsp::OnePole flat_, bass_, second_, top_;
    std::array<dsp::Biquad, 2> box_;
    dsp::Biquad boxLow_;
    BandSplit split_;
    Turning horn_, drum_;
    Rotor turn_, turnDrum_;
    Tacho<1> tacho_;
    std::array<Lamp, 2> lamp_;
    std::array<std::array<AllPass, 4>, 2> stage_;
    Changeover change_;
    Ramp hornGain_, drumGain_, soft_, softAfter_, hard_, hardAfter_, effect_, direct_;
    double hz_ = 0.8, share_ = 0.5, enter_ = 1.0;
};
} // namespace

void addFourRotary (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.rotary-four";
    i.name = "Four Sound Rotary";
    i.reference = "BOSS RT-20 Rotary Ensemble";
    i.method = Method::behavioural;
    i.note = "The manual gives the four modes, a large Leslie with natural overdrive, the same with close microphones, the same with the distortion of a Marshall 1959, and that with a Uni-Vibe, and what each knob does; in mode IV Balance is the depth of the vibe. "
             "The rest is ours: two outlets whose way, level and treble follow their angle to two microphones, a crossover at 800 Hz, both amplifiers, the lamp and its four unequal stages, and all ranges. "
             "The stereo input is summed for the effect and stays stereo in Direct Level. Speed is the foot switch.";
    i.params = {
        choice ("speed", "Speed", { "Slow", "Fast" }, 0),
        choice ("mode", "Mode", { "I", "II", "III", "IV" }, 0),
        timeSeconds ("rise", "Rise Time", 0.2f, 5.0f, 1.2f, 0.4f),
        knob ("balance", "Balance", 5.0f),
        knob ("overdrive", "Overdrive", 3.0f),
        hertz ("slow", "Slow Speed", 0.1f, 2.5f, 0.8f, 0.45f, true),
        hertz ("fast", "Fast Speed", 2.0f, 12.0f, 6.7f, 0.56f, true),
        knob ("effect", "Effect Level", 9.0f),
        knob ("direct", "Direct Level", 0.0f),
    };
    addBlock<RotaryFour> (r, i);
}
} // namespace mr::modulation
