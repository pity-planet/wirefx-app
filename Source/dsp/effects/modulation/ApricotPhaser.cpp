// Two stages, one notch: the mildest of the orange phasers. Half of what stands across each
// FET goes back to its gate, which keeps the channel straight up to twice the voltage it is
// open by. Where it is nearly closed a hard note opens it by itself.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct ApricotControl { double gate, dry, wet; };

struct ApricotVoice
{
    static constexpr double kUp = 3.5, kDown = 2.5;            // op-amps between 1.5 and 7.5 V, resting at the 4 V of the zener
    static constexpr double kFixed = 1.0 / 20.0e3;             // beside each channel
    static constexpr double kBeta = 5.7e-3 / (2.6 * 2.6);      // the FET measured in the DAFx-14 paper on the four-stage pedal
    static constexpr double kBetaB = 1.06 * kBeta, kLater = 0.02; // the second one of a hand-matched pair: a guess

    void prepare (double rate, int)
    {
        *this = ApricotVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 480.0e3 * 10.0e-9));
        output.set (rate, 1.0 / (2.0 * kPi * 155.0e3 * 47.0e-9));
        a.prepare (rate, 47.0e-9); b.prepare (rate, 47.0e-9);
    }
    void reset() noexcept { input.reset(); output.reset(); a.reset(); b.reset(); }
    double run (double x, const ApricotControl& c) noexcept
    {
        const double dry = rail (1.5 * 470.0 / 480.0 * input.high (x), kUp, kDown);
        const double wet = rail (b.run (rail (a.run (dry, kFixed, kBeta, c.gate), kUp, kDown), kFixed, kBetaB, c.gate - kLater), kUp, kDown);
        return output.high (0.5 * 150.0 / 155.0 * (c.dry * dry + c.wet * wet));
    }
    dsp::OnePole input, output;
    HalfDrainStage a, b;
};

class ApricotPhaser : public SweptPedal<ApricotVoice, ApricotControl>
{
public:
    enum Param { speed_, mix, level, spread, notes };
    explicit ApricotPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}

private:
    // The oscillator's capacitor runs between 3.5 and 5.5 V. 3.9M against 1M and the trimmer
    // leave 0.21 V to each side on the gates, 47 nF at 830k slow them down.
    static constexpr double kThird = 1.0 / 3.0, kSwing = 1.0 * 1.06 / 4.96, kGates = 47.0e-9 * 833.0e3;

    void build() override { SweptPedal::build(); for (auto& g : gate_) g.seconds (fs(), kGates); }
    void panel() noexcept override { speed (relaxationHz (7.5e3 + speedPot (500.0e3, value (speed_) / 10.0), 10.0e-6, kThird), 0.05, 20.0); }
    static double steer (double p) noexcept { return kSwing * (1.0 + relaxation (p, kThird)); } // trimmed to close just at the bottom
    void start (size_t s, double p) noexcept override { gate_[s].snap (steer (p)); }
    void move (size_t s, double p) noexcept override { gate_[s].next (steer (p)); }
    ApricotControl control (int s) noexcept override { return { gate_[(size_t) s].value(), dryNow_, wetNow_ }; }

    std::array<Lag, 2> gate_;
};
} // namespace

void addApricotPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.apricot-phaser";
    i.name = "Apricot Phaser";
    i.reference = "MXR Phase 45";
    i.method = Method::circuit;
    i.note = "Input stage, two all-pass stages with their FETs and the half of the signal on each gate, the resistor mixer and the relaxation oscillator with its 4 Hz smoothing follow the published schematic. "
             "Each FET is solved with its square law: it stays straight until a note is larger than twice the voltage it is open by. FET values are those measured in the four-stage pedal, the small mismatch of the pair and the bias trim are guesses. "
             "On paper this is the circuit behind the 45 position of the twin; here it stands alone. Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("speed", "Speed", 4.0f) };
    addExtras (i.params, -2.0f);
    addBlock<ApricotPhaser> (r, i);
}
} // namespace mr::modulation
