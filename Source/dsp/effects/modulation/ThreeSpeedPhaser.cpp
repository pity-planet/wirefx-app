// The first phaser one could carry: six stages on 15 V, no knob, and three buttons whose
// speeds run up and down like a rotor. Nothing straightens its transistors.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct ThreeControl { double open, dry, wet; };

struct ThreeVoice
{
    static constexpr double kBeta = 0.625e-3;                 // 2.5 mA and pinched off at -2 V: the middle of the data sheet
    static constexpr double kFixed = 1.0 / 100.0e3, kSwing = 12.0;
    static constexpr std::array<double, 6> kApart { 0.0, 0.006, -0.004, 0.003, -0.007, 0.002 }; // volts: a matched set, guessed

    void prepare (double rate, int)
    {
        *this = ThreeVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 33.0e3 * 0.33e-6));
        for (auto& s : stage) s.prepare (rate, 10.0e-9);
        output.set (rate, 6.0);
    }
    void reset() noexcept { input.reset(); output.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const ThreeControl& c) noexcept
    {
        const double dry = input.high (x);
        double y = dry;
        for (size_t i = 0; i < 6; ++i) y = stage[i].run (y, kFixed, kBeta, c.open + kApart[i]);
        // Two 4.7k into 10k, and a capacitor that keeps back what the bent stages have straightened.
        return output.high (0.5 * 10.0 / 12.35 * (c.dry * dry + c.wet * rail (y, kSwing)));
    }
    dsp::OnePole input, output;
    std::array<BentStage, 6> stage;
};

class ThreeSpeedPhaser : public SweptPedal<ThreeVoice, ThreeControl>
{
public:
    enum Param { button, depth, mix, level, spread, notes };
    explicit ThreeSpeedPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}

private:
    // A button changes what charges 220 uF. Volts there and kilohms on the way, for slow,
    // medium and fast; a transistor lifts them by 0.62 V.
    static constexpr std::array<double, 3> kVolts { -0.504, 0.838, 9.86 }, kOhms { 9.47e3, 8.65e3, 3.14e3 };
    static constexpr double kLift = 0.62, kFarads = 220.0e-6;
    static double hertzAt (double volts) noexcept { return std::max (0.03, (volts + kLift) / (2.0 * 150.0e3 * 0.33e-6) / (4.0 * 4.09)); }

    static constexpr double kMiddle = 0.135, kReach = 0.130;  // volts the channels are open by, both trimmers set for the widest sweep

    void build() override { SweptPedal::build(); for (auto& g : gate_) g.seconds (fs(), 4.7e-6 * 18.0e3); size_.seconds (fs(), 0.010); }
    void panel() noexcept override
    {
        const size_t b = (size_t) picked (button);
        target_ = kVolts[b]; share_ = 1.0 - std::exp (-1.0 / (kOhms[b] * kFarads * fs()));
        locked_ = picked (notes) != 0;
        if (locked_) speed (1.0, 0.05, 20.0);
        reach_ = kReach * value (depth) / 10.0;
    }
    void clear() noexcept override { charge_ = target_; size_.snap (reach_); if (! locked_) turn_.setHz (hertzAt (charge_)); SweptPedal::clear(); }
    double steer (double p) const noexcept { return kMiddle + size_.value() * triangle (p); }
    void start (size_t s, double p) noexcept override { gate_[s].snap (steer (p)); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0)
        {
            charge_ += share_ * (target_ - charge_);
            size_.next (reach_);
            if (! locked_) turn_.setHz (hertzAt (charge_));
        }
        gate_[s].next (steer (p));
    }
    ThreeControl control (int s) noexcept override { return { gate_[(size_t) s].value(), dryNow_, wetNow_ }; }

    std::array<Lag, 2> gate_;
    Lag size_;
    double target_ = 0.0, charge_ = 0.0, share_ = 1.0, reach_ = kReach;
    bool locked_ = false;
};
} // namespace

void addThreeSpeedPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.three-speed-phaser";
    i.name = "Three Speed Phaser";
    i.reference = "Maestro PS-1 Phase Shifter";
    i.method = Method::circuit;
    i.note = "Input, six stages with a transistor each that nothing straightens, the passive mixer, the oscillator and the capacitor that lets its speed run up and down follow a published drawing of the Oberheim circuit. "
             "It gives 0.07, 0.9 and 6.5 Hz; the slow one hangs on half a volt at a transistor and may differ from unit to unit. "
             "The transistors are the middle of their data sheet. Depth is a trimmer inside the original. Mix, Level, Spread and Note are additions.";
    i.params = { choice ("speed", "Speed", { "Slow", "Medium", "Fast" }, 1), knob ("depth", "Depth", 10.0f) };
    addExtras (i.params, 4.0f);
    addBlock<ThreeSpeedPhaser> (r, i);
}
} // namespace mr::modulation
