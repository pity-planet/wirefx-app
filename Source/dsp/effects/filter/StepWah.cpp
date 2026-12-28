// One transistor with a twin-T network whose photocell is lit by one lamp after the
// other.
#include "NetBlock.h"

namespace mr::filter
{
namespace
{
class StepWah : public NetBlock
{
public:
    enum Param { pattern, resonance, speed, steps, mix, level };
    explicit StepWah (const EffectInfo& i) : NetBlock (i, 2) { glide (speed, 0.0); glide (steps, 0.0); glide (pattern, 0.0); }
    double tailSeconds() const noexcept override { return 0.4; }

protected:
    void describe (Netlist& n) override
    {
        n.input ("in"); n.supply ("vcc", 9.0);
        n.R ("in", "0", 1.0e6);     n.C ("in", "i1", 0.1e-6);     n.R ("i1", "b", 330.0e3);
        n.npn ("c", "b", "0", { 1.0e-14, 180.0, 2.0 });
        n.R ("b", "c", 2.7e6);
        n.R ("vcc", "s", 470.0);    n.C ("s", "0", 10.0e-6);      n.R ("s", "c", 10.0e3);
        n.C ("c", "t", 0.1e-6);
        // First T: two resistors, a capacitor and a resistor to ground. Second T: two
        // capacitors and the photocell to ground.
        n.R ("b", "m1", 180.0e3);   n.R ("m1", "t", 180.0e3);     n.C ("m1", "r6", 15.0e-9);
        rung_ = n.movable ("r6", "0", 33.0e3);
        n.C ("b", "m2", 2.2e-9);    n.C ("m2", "t", 15.0e-9);
        cell_ = n.movable ("m2", "0", 2.2e3);
        n.C ("c", "o1", 0.1e-6);    n.R ("o1", "o", 100.0e3);     n.C ("o1", "o", 2.2e-9);
        n.R ("o", "0", 470.0e3);
        n.output ("o");
    }
    bool restless() const noexcept override { return light_ != before_; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }

    void clear() noexcept override { NetBlock::clear(); step_ = 0; clock_.prepare (rate()); light_ = std::log (wanted()); }
    void control() noexcept override
    {
        const int count = (int) std::lround (value (steps));
        clock_.setRate (value (speed));
        if (! fresh() && clock_.advance (kTick)) ++step_;
        step_ %= count;
        // The cell answers light in 3 ms and forgets it in 20, on a logarithmic scale.
        const double goal = std::log (wanted()), ms = goal < light_ ? 3.0 : 20.0;
        before_ = fresh() ? goal : light_;
        light_ += (1.0 - std::exp (-1000.0 / (ms * tickRate()))) * (goal - light_);
    }
    void adjust (Network& net, double t) noexcept override
    {
        net.setOhms (cell_, std::exp (before_ + (light_ - before_) * t));
        net.setOhms (rung_, threePointLog (60.0e3, 33.0e3, 12.0e3, between (resonance, t) / 10.0));
    }

private:
    // Our own patterns: brightness of each step, 0 the lowest and 9 the highest peak.
    double wanted() const noexcept
    {
        static constexpr int patterns[8][9] {
            { 0, 1, 2, 3, 5, 6, 7, 8, 9 },  // rise
            { 9, 7, 6, 5, 4, 3, 2, 1, 0 },  // fall
            { 1, 6, 3, 8, 2, 7, 4, 9, 5 },  // seesaw
            { 0, 9, 4, 0, 7, 2, 9, 0, 5 },  // leaps
            { 2, 2, 8, 2, 2, 5, 2, 8, 6 },  // off-beat
            { 9, 0, 0, 6, 0, 0, 3, 0, 8 },  // three against the bar
            { 3, 4, 3, 7, 3, 4, 3, 9, 2 },  // chatter
            { 5, 8, 9, 8, 5, 2, 0, 2, 3 },  // round
        };
        const int which = std::min (7, (int) (target (pattern) * 0.8));
        return blendLog (10.0e3, 470.0, patterns[which][step_ % 9] / 9.0);
    }
    StepClock clock_;
    int rung_ = 0, cell_ = 0, step_ = 0;
    double light_ = 0.0, before_ = 0.0;     // logarithm of the cell's resistance, now and a tick ago
};
} // namespace

void addStepWah (Registry& r)
{
    EffectInfo i;
    i.id = "filter.step-wah"; i.name = "Step Wah"; i.category = "Filter"; i.reference = "Z.Vex Seek Wah";
    i.method = Method::circuit;
    i.note = "The transistor stage with its twin-T network is solved from component values. No maker's drawing exists: two hobby drawings "
             "disagree in two parts, and the pair that gives a wah was taken. The photocell is a resistance with 3 ms and 20 ms of lag, "
             "the clock and counter are a program, and the step patterns are our own.";
    const ParamSpec steps { "steps", "Steps", Unit::none, 2.0f, 9.0f, 8.0f, 1.0f, {}, false }; // whole numbers
    i.params = { knob ("freq", "Pattern", 3.0f), knob ("q", "Q", 5.0f), logDial ("speed", "Speed", Unit::hertz, 0.5f, 20.0f, 6.0f, true), steps, percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -5.0f) };
    addBlock<StepWah> (r, i);
}
} // namespace mr::filter
