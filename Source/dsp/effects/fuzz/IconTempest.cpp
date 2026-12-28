// The octave fuzz built by Shin-ei and sold under many names: a preamplifier with a
// follower in its loop, a phase splitter into two transistors on one collector load,
// germanium diodes, and a switch between a deep notch and the plain, quieter signal.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { balance, expander, tone, octave };

class TempestVoice : public Chain<3>
{
public:
    void prepare (double rate)
    {
        begin();
        const BjtModel q = silicon (220.0);
        {
            Net& n = nets_[0];
            front_.addTo (n);
            n.supply ("va", "0", kBattery);
            n.R ("jack", "n1", 22.0e3); n.C ("n1", "b1", 10.0e-6);
            n.R ("b1", "fb", 100.0e3); n.R ("b1", "0", 100.0e3);
            n.bjt ("c1", "b1", "e1", q); n.R ("va", "c1", 47.0e3); n.R ("e1", "0", 1.8e3); n.C ("c1", "va", 1.0e-9);
            n.bjtForward ("va", "c1", "e2", q); n.R ("e2", "0", 10.0e3);
            n.R ("e2", "fb", 470.0e3); n.C ("e2", "x", 10.0e-6); n.R ("x", "fb", 47.0e3); n.C ("fb", "0", 100.0e-9);
            n.C ("e2", "p3", 10.0e-6); n.R ("p3", "0", 50.0e3);
            n.output ("p3");
            n.prepare (rate);
        }
        // From the Expander to the Balance control. The follower in front has some 300 ohm.
        {
            Net& n = nets_[1];
            n.supply ("va", "0", kBattery);
            n.input ("in"); n.R ("in", "p3", 300.0);
            expander_ = n.pot ("0", "w", "p3", 50.0e3, Taper::linear, 0.7);
            n.C ("w", "b3", 10.0e-6); n.R ("va", "b3", 220.0e3); n.R ("b3", "0", 150.0e3);
            n.bjt ("c3", "b3", "e3", q); n.R ("va", "c3", 10.0e3); n.R ("e3", "0", 10.0e3);
            n.C ("c3", "m4", 10.0e-6); n.R ("m4", "b4", 470.0); n.C ("e3", "m5", 10.0e-6); n.R ("m5", "b5", 470.0);
            n.R ("va", "b4", 100.0e3); n.R ("va", "b5", 100.0e3);
            foot_[0] = n.variable ("b4", "0", 22.0e3); foot_[1] = n.variable ("b5", "0", 22.0e3);
            // The diodes hold the common collector within half a volt, so these two never saturate.
            n.bjtForward ("cc", "b4", "ee", silicon (235.0)); n.bjtForward ("cc", "b5", "ee", silicon (205.0));
            n.R ("va", "cc", 10.0e3); n.R ("ee", "0", 1.8e3); n.C ("ee", "0", 10.0e-6);
            n.C ("cc", "d", 10.0e-6); n.diodePair ("d", "0", kGeDiode, kGeDiode); n.C ("d", "t", 10.0e-6);
            // Plain: 47 k over 10 k. Scooped: a bridged T.
            n.R ("t", "plain", 47.0e3); n.R ("plain", "0", 10.0e3);
            n.R ("t", "s", 22.0e3); n.C ("s", "0", 100.0e-9); n.C ("t", "scoop", 1.0e-9); n.R ("scoop", "s", 10.0e3);
            way_[0] = n.variable ("scoop", "top", kClosed); way_[1] = n.variable ("plain", "top", kOpen);
            balance_ = n.pot ("0", "v", "top", 50.0e3, Taper::linear, 0.7);
            // What the last transistor's base takes.
            n.C ("v", "load", 10.0e-6); n.R ("load", "0", 12.2e3);
            n.output ("v"); n.output ("cc");
            n.resolvePairs (0.004); n.watch (0, 0.0006);
            n.prepare (0.5 * rate);
        }
        {
            Net& n = nets_[2];
            n.supply ("va", "0", kBattery);
            n.input ("v"); n.C ("v", "b6", 10.0e-6); n.R ("va", "b6", 100.0e3); n.R ("b6", "0", 15.0e3);
            n.bjt ("c6", "b6", "e6", q); n.R ("va", "c6", 10.0e3); n.R ("e6", "0", 1.0e3);
            n.C ("c6", "out", 10.0e-6); n.R ("out", "0", 100.0e3);
            n.output ("out");
            n.prepare (rate);
        }
        block_.set (rate, 10.0);
    }

    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case balance:  nets_[1].setPot (balance_, fraction (value)); break;
            case expander: nets_[1].setPot (expander_, fraction (value)); break;
            case tone:     nets_[1].setOhms (way_[0], value < 0.5 ? kClosed : kOpen); nets_[1].setOhms (way_[1], value < 0.5 ? kOpen : kClosed); break;
            // Later units have a 10 k trimmer that puts the two transistors apart; in the middle they are alike.
            case octave:   nets_[1].setOhms (foot_[0], 22.0e3 + 2.0e3 * std::max (0.0, 5.0 - value)); nets_[1].setOhms (foot_[1], 22.0e3 + 2.0e3 * std::max (0.0, value - 5.0)); break;
        }
    }

    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    static constexpr double kClosed = 1.0, kOpen = 1.0e9;
    int expander_ = 0, balance_ = 0, foot_[2] {}, way_[2] {};
};
} // namespace

void addTempest (Registry& r)
{
    addPedal<TempestVoice> (r, Method::circuit, "fuzz.tempest", "Tempest Fuzz", "Univox Super-Fuzz (made by Shin-ei, who sold the same circuit as FY-6)",
        "All six transistors, the germanium diodes and both positions of the tone switch, from two build documents that agree "
        "in every value. The operating points come out within a few percent of the voltages measured in one. "
        "Transistor and diode data are typical ones. Octave Trim is the trimmer of the later units, which was inside; pickup, equaliser and Direct are additions.",
        { dial (balance, "balance", "Balance", 5.0f), dial (expander, "expander", "Expander", 7.0f), choice (tone, "tone", "Tone", { "Scooped", "Plain" }),
          dial (octave, "octave", "Octave Trim", 5.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (6.0f) });
}
} // namespace mr::fuzz
