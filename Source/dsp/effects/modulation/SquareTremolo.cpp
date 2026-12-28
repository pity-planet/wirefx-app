// A voltage-controlled amplifier and a triangle that a clipping stage squares up.
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void squareOutput (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 27.0e-9);  n.R ("a", "0", 100.0e3);    n.R ("a", "0", 1.0e6);
    n.C ("a", "b", 1.0e-6);    n.R ("b", "0", 330.0e3);
    n.output ("b");
}
} // namespace networks

namespace
{
class SquareTremolo : public ModEffect
{
public:
    enum Param { speed, wave, depth, phase, level, range, notes };
    explicit SquareTremolo (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    static constexpr double kSwing = 3.9;      // of the op-amps around 4.5 V
    // 330k to the supply and 100k to ground at the comparator's input pull the triangle
    // up by this much: the loud part of a cycle is longer than the quiet one.
    static constexpr double kLift = 33.0e3 * (4.5 / 100.0e3 - 4.5 / 330.0e3);
    static constexpr double kGain = 1.45;      // of the amplifier chip, trimmed for unity in use

    void build() override
    {
        for (auto& n : net_)
        {
            n = Net();
            networks::squareOutput (n);
            [[maybe_unused]] const bool ok = n.prepare (rate());
            assert (ok);
        }
        for (auto& i : input_) i.set (rate(), 1.0 / (2.0 * kPi * 1.01e6 * 47.0e-9));
        turn_.prepare (fs());
    }
    void clear() noexcept override
    {
        turn_.reset();
        for (size_t s = 0; s < 2; ++s) { net_[s].reset(); input_[s].reset(); smooth_[s].snap (steer ((double) s * offset_)); }
    }
    void unlink() noexcept override { net_[1] = net_[0]; input_[1] = input_[0]; smooth_[1] = smooth_[0]; }
    bool mayLink() const noexcept override { return target (phase) == 0.0f; }
    void dials() noexcept override
    {
        const double x = value (speed) / 10.0;
        const double hz = picked (range) == 1 ? 0.1 * std::pow (200.0, x)
                                              : integratorHz (47.0e3, 33.0e3, potShare (100.0e3 * x + 10.0e3, 110.0e3, 56.0e3), 56.0e3, 0.5e-6);
        turn_.setHz (sweepHz (notes, hz, 0.05, 20.0));
        shape_ = (10.0e3 + 100.0e3 * taperFraction (Taper::audio, value (wave) / 10.0)) / 12.0e3;
        depth_ = value (depth) / 10.0;
        // 100k and the pot's own resistance into 0.1 uF, 1M beside it.
        const double ohms = 100.0e3 + 100.0e3 * depth_ * (1.0 - depth_);
        for (auto& s : smooth_) s.seconds (fs(), ohms * 1.0e6 / (ohms + 1.0e6) * 100.0e-9);
        offset_ = value (phase) / 360.0;
        to (level_, kGain * dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    // Control voltage of the amplifier above its reference. The triangle turns at 33/47
    // of the comparator's swing. Two inverting stages, of which the first clips, bring
    // 0.15 of it to 0.46 V; DEPTH fades between that and a steady 1 V.
    double steer (double offset) const noexcept
    {
        const double v = rail (shape_ * (kLift + kSwing * 33.0 / 47.0 * triangle (turn_.at (offset))), kSwing);
        return 1.0 + depth_ * (0.46 + 0.15 * v - 1.0);
    }
    void frame (double& l, double& r) noexcept override
    {
        const double level = level_.next();
        const double a = std::max (0.0, smooth_[0].next (steer (0.0))) * level;
        l = net_[0].process (a * rail (input_[0].high (l), 3.0));
        if (linked()) { smooth_[1] = smooth_[0]; r = l; }
        else r = net_[1].process (std::max (0.0, smooth_[1].next (steer (offset_))) * level * rail (input_[1].high (r), 3.0));
        turn_.advance();
    }

    std::array<Net, 2> net_;
    std::array<dsp::OnePole, 2> input_;
    std::array<Lag, 2> smooth_;
    Phase turn_;
    Ramp level_;
    double shape_ = 1.0, depth_ = 0.7, offset_ = 0.0;
};
} // namespace

void addSquareTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.square-tremolo";
    i.name = "Square Deal Tremolo";
    i.reference = "Boss TR-2";
    i.method = Method::circuit;
    i.note = "Oscillator, wave amplifier, depth network with its smoothing and the small output capacitor follow the redrawn factory schematic. "
             "The amplifier chip is an ideal multiplier, linear in volts, and its level is trimmed so that the default is about as loud as no effect. Stereo Phase, Level, Range and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 5.0f),
        knob ("wave", "Wave", 6.0f),
        knob ("depth", "Depth", 9.0f),
        degrees ("phase", "Stereo Phase", 0.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 1.0f),
        choice ("range", "Range", { "Original", "Wide" }, 0),
        note(),
    };
    addBlock<SquareTremolo> (r, i);
}
} // namespace mr::modulation
