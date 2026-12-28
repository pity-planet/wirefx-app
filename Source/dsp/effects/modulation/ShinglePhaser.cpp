// Six stages, five of them swept by the transistors inside a logic chip. A servo holds one
// spare transistor of the same chip at a fixed resistance, so the others follow the sweep
// exactly, and the oscillator runs in octaves instead of volts.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
void shingleEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 0.1e-6);   n.R ("a", "0", 100.0e3);
    n.opamp ("a", "m", "o");
    n.R ("m", "o", 2.7e3);     n.R ("m", "0", 4.7e3);
    n.C ("m", "b", 0.1e-6);    n.R ("b", "0", 150.0);
    n.output ("o");
}
// Preamp and fifth stage -> first stage, jack. Also holds the sixth stage, which stays still
// and makes up for the 23 dB that were lost in front of the first. Returns the FEEDBACK pot.
int shingleRest (Net& n)
{
    n.input ("pre");           n.input ("last");
    n.R ("pre", "m", 2.2e3);   n.R ("m", "s", 4.7e3);      n.R ("s", "0", 510.0);
    const int feedback = n.variable ("m", "j", 101.0e3);
    n.R ("m", "n", 4.7e3);     n.R ("n", "p", 4.7e3);
    n.R ("n", "v", 330.0);     n.C ("v", "0", 47.0e-9);
    n.C ("n", "k", 10.0e-9);   n.R ("k", "0", 470.0e3);
    n.C ("last", "u", 47.0e-9); n.R ("u", "0", 3.3e3);
    n.R ("last", "w", 470.0);  n.R ("w", "0", 510.0);      n.C ("w", "i", 10.0e-6);
    n.opamp ("u", "i", "j");
    n.R ("j", "p", 1.0e3);     n.R ("p", "i", 4.7e3);
    n.output ("s");            n.output ("k");             n.output ("j");
    return feedback;
}

struct ShingleControl { double siemens, dry, wet; };

struct ShingleVoice
{
    static constexpr double kFixed = 1.0 / 27.0e3, kSwing = 3.2;
    static constexpr double kBeta = 1.0e-3;                    // transistors of the chip, half of 2 mA per volt squared: a guess

    void prepare (double rate, int)
    {
        *this = ShingleVoice();
        shingleEmphasis (emphasis); pot = shingleRest (loop); shingleRest (jack);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && loop.prepare (rate) && jack.prepare (rate);
        assert (ok);
        for (auto& s : stage) s.prepare (rate, 47.0e-9);
    }
    void reset() noexcept { emphasis.reset(); loop.reset(); jack.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const ShingleControl& c) noexcept
    {
        const double pre = rail (emphasis.process (x), kSwing), g = kFixed + c.siemens, open = c.siemens / (2.0 * kBeta);
        double slope = 1.0, offset = 0.0;
        for (auto& s : stage) { const double k = s.slope (g); offset = k * offset + s.offset (g); slope *= k; }
        const double back = loop.direct (0, 1);
        double y = std::clamp ((loop.held (0) + loop.direct (0, 0) * pre + back * offset) / (1.0 - back * slope), -kSwing, kSwing);
        for (auto& s : stage) y = s.run (y, kFixed, kBeta, open);
        y = rail (y, kSwing / 10.0);                         // the sixth stage would go beyond its supply
        const double a[2] { pre, y }, b[2] { c.dry * pre, c.wet * y };
        loop.processAll (a); jack.processAll (b);
        return jack.out (1);
    }
    Net emphasis, loop, jack;
    std::array<BentStage, 5> stage;
    int pot = 0;
};

class ShinglePhaser : public SweptPedal<ShingleVoice, ShingleControl>
{
public:
    enum Param { rate_, feedback, manual, sweep_, mix, level, spread, notes };
    explicit ShinglePhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    // The capacitor is charged by its own voltage: 0.242 V grow to 1.94 V and shrink again.
    // Times in units of the timing resistor and capacitor.
    static constexpr double kUp = 2.331, kDown = 2.175;
    static constexpr double kHeld = 0.036;                    // volts the servo keeps across the spare transistor
    static constexpr double kLeak = 5.3e-6;                   // amperes that do not come from it

    static double volts (double p) noexcept
    {
        const double t = p * (kUp + kDown);
        return t < kUp ? (0.2307 * std::exp (0.85 * t) - 0.025) / 0.85 : (0.0965 + 2.105 * std::exp (-1.135 * (t - kUp))) / 1.135;
    }
    static double siemens (double amperes) noexcept { return std::max (1.0e-6, (amperes - kLeak) / kHeld); }

    void build() override
    {
        SweptPedal::build();
        wave_.fill (0.0, 1.0, [] (double p) { return siemens ((volts (std::clamp (p, 0.0, 1.0)) - kHeld) / 27.0e3); });
        for (auto& s : servo_) s.seconds (fs(), 1.0e-6 / (2.0 * ShingleVoice::kBeta * kHeld)); // 1 uF at the gates
        ring_.seconds (fs(), 0.008);
    }
    void panel() noexcept override
    {
        const double ohms = 2.7e3 + 1.0e6 * (1.0 - value (rate_) / 10.0);
        speed (std::min (25.0, 1.0 / ((kUp + kDown) * ohms * 1.0e-6)), 0.05, 20.0);
        const double a = value (manual) / 10.0, half = 100.0e3 * a * (1.0 - a);
        foot_ = siemens ((0.242 + 4.26 * a - kHeld) / (27.0e3 + half));
        still_ = picked (sweep_) == 1;
        ringTo_ = 1.0e3 + 100.0e3 * (1.0 - value (feedback) / 10.0);
    }
    void clear() noexcept override { ring_.snap (ringTo_); turnPot(); SweptPedal::clear(); }
    void turnPot() noexcept { ringNow_ = ring_.value(); for (auto& v : voice_) for (Net* n : { &v.loop, &v.jack }) n->set (v.pot, ringNow_); }
    double steer (double p) const noexcept { return still_ ? foot_ : wave_ (p); }
    void start (size_t s, double p) noexcept override { servo_[s].snap (steer (p)); }
    void move (size_t s, double p) noexcept override
    {
        servo_[s].next (steer (p));
        // The pot of the feedback follows its dial in small steps of its own, and only while it is turned.
        if (s == 0) { ring_.next (ringTo_); if (++wait_ >= 8) { wait_ = 0; if (std::abs (ring_.value() - ringNow_) > 1.0) turnPot(); } }
    }
    ShingleControl control (int s) noexcept override { return { servo_[(size_t) s].value(), dryNow_, wetNow_ }; }

    Curve wave_;
    std::array<Lag, 2> servo_;
    Lag ring_;
    int wait_ = 0;
    double foot_ = 1.0e-3, ringTo_ = 51.0e3, ringNow_ = 51.0e3;
    bool still_ = false;
};
} // namespace

void addShinglePhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.shingle-phaser";
    i.name = "Shingle Phaser";
    i.reference = "Electro-Harmonix Bad Stone";
    i.method = Method::circuit;
    i.note = "Built from the redrawn schematic of the version with the CD4009: treble lift and cut, five swept stages and the still sixth one that makes up the level, feedback around all of them, the servo that turns current into resistance and the oscillator that charges its capacitor with its own voltage. "
             "Rate is a linear pot, so most of its speed sits in the last quarter, as on the original. In Manual the sweep stops and Manual Shift moves the notches; in Auto it does nothing. "
             "How strongly the chip's transistors open is a guess, which sets their distortion and how much fast sweeps shrink. One resistor at the output is read as 470k. Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 8.0f),
        knob ("feedback", "Feedback", 5.0f),
        knob ("manual", "Manual Shift", 3.0f),
        choice ("sweep", "Sweep", { "Auto", "Manual" }, 0),
    };
    addExtras (i.params, 3.0f);
    addBlock<ShinglePhaser> (r, i);
}
} // namespace mr::modulation
