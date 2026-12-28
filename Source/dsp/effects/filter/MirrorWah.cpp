// Two band-pass filters on one pot: while one rises the other falls.
#include "FilterBlock.h"
#include "Network.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
class MirrorWah : public FilterBlock
{
public:
    enum Param { freq, resonance, speed, sensitivity, mix, level };
    explicit MirrorWah (const EffectInfo& i) : FilterBlock (i, 2) { glide (speed, 0.0); }
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    // Left filter A with 1 nF, right filter B with 3.9 nF. In - R1 - x, pot end x to
    // ground, C from x to both ends of the feedback resistor R2.
    void start() override
    {
        for (int k = 0; k < 2; ++k)
        {
            Netlist n;
            const double farads = k == 0 ? 1.0e-9 : 3.9e-9;
            n.input ("in");
            entry_ = n.movable ("in", "x", kR1);
            shunt_ = n.movable ("x", "0", 15.0e3);
            n.C ("x", "m", farads);  n.C ("x", "o", farads);
            feedback_ = n.movable ("m", "o", kR2);
            n.opampWithRails ("0", "m", "o", -8.0, 8.0);
            n.output ("o");
            net_[(size_t) k].prepare (n, rate() * 2.0);
            over_[(size_t) k].setFactor (2);
        }
        follower_.prepare (rate(), 20.0, 250.0);
    }
    void clear() noexcept override
    {
        for (auto& n : net_) n.reset();
        for (auto& o : over_) o.reset();
        follower_.reset(); phase_ = 0.0;
    }
    void follow() noexcept override {}
    bool paired() const noexcept override { return false; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }

    void listen (const double* l, const double* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) follower_.process (std::max (std::abs (l[i]), std::abs (r[i])));
    }
    void control() noexcept override
    {
        // Up to four times the speed at a loud -12 dBFS with full sensitivity.
        const double push = 3.0 * value (sensitivity) / 100.0 * std::min (follower_.value() * 4.0, 1.5);
        if (! fresh()) { phase_ += value (speed) * (1.0 + push) / tickRate(); phase_ -= std::floor (phase_); }
        // The pot rests a little at each end and never quite reaches it.
        const double s = std::tanh (3.75 * std::sin (2.0 * kPi * phase_)) / std::tanh (3.75);
        // Twice every resistance moves the filter just as twice the capacitors would.
        for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
        to_[scale] = std::pow (2.0, 1.0 - value (freq) / 5.0);
        to_[wiper] = kStop + (kPot - 2.0 * kStop) * (0.5 + 0.5 * s);
        to_[loop] = threePointLog (220.0e3, kR2, 1.0e6, value (resonance) / 10.0);
        if (fresh()) for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Network& net = net_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            if ((place() + i) % 2 == 0)
            {
                double now[kCount];
                for (int k = 0; k < kCount; ++k) now[k] = from_[k] + (to_[k] - from_[k]) * (place() + i + 2) / kTick;
                net.setOhms (entry_, kR1 * now[scale]);
                net.setOhms (shunt_, (side == 0 ? now[wiper] : kPot - now[wiper]) * now[scale]);
                net.setOhms (feedback_, now[loop] * now[scale]);
            }
            out[i] = over_[(size_t) side].process (in[i] * kFullScaleVolts, [&net] (double x) { return net.process (x); }) / kFullScaleVolts;
        }
    }

private:
    static constexpr double kR1 = 47.0e3, kR2 = 470.0e3, kPot = 50.0e3, kStop = 4.5e3;
    enum { scale, wiper, loop, kCount };
    double from_[kCount] { 1.0, 25.0e3, kR2 }, to_[kCount] { 1.0, 25.0e3, kR2 };
    std::array<Network, 2> net_;
    std::array<dsp::Oversampler, 2> over_;
    Follower follower_;
    double phase_ = 0.0;
    int entry_ = 0, shunt_ = 0, feedback_ = 0;
};
} // namespace

void addMirrorWah (Registry& r)
{
    EffectInfo i;
    i.id = "filter.mirror-wah"; i.name = "Mirror Wah"; i.category = "Filter"; i.reference = "Craig Anderton Wah/Anti-Wah";
    i.method = Method::circuit;
    i.note = "Both filters solved from the published article's values, op-amp rails included. The first filter goes left and the second "
             "right instead of into one jack. The article turns the pot by hand; the automatic sweep, its path and the way it speeds up "
             "with the playing are our own.";
    i.params = { knob ("freq", "Frequency", 5.0f), knob ("q", "Q", 5.0f), logDial ("speed", "Speed", Unit::hertz, 0.05f, 10.0f, 0.8f, true), percent ("sensitivity", "Volume Sensitivity", 30.0f),
                 percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -3.0f) };
    addBlock<MirrorWah> (r, i);
}
} // namespace mr::filter
