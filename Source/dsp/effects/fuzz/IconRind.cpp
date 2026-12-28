// A silicon pair with a buffer in front and an amplifier behind, two different clipping
// junctions, and a switch that goes around the tone control, chooses its treble, or
// takes the bias away until notes break off.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, tone, curds, mode, boost, crumble };

class RindVoice : public Chain<2>
{
public:
    void prepare (double rate)
    {
        begin();
        {
            Net& n = nets_[0];
            front_.addTo (n);
            n.supply ("va", "0", kBattery - 0.3);
            n.R ("jack", "0", 2.2e6); n.C ("jack", "i", 47.0e-9); n.R ("i", "p", 1.0e3); n.C ("p", "0", 1.5e-9); n.R ("p", "0", 330.0e3);
            n.follower ("p", "f"); n.C ("f", "b1", 47.0e-9);
            n.bjt ("c1", "b1", "e1", silicon (330.0)); n.R ("va", "c1", 100.0e3); n.R ("e1", "0", 470.0);
            n.bjt ("c2", "c1", "e2", silicon (450.0)); n.R ("va", "c2", 10.0e3); n.C ("c1", "c2", 47.0e-12);
            n.R ("e1", "g", 470.0e3); n.C ("g", "c2", 47.0e-9); n.R ("b1", "e2", 100.0e3);
            curds_ = n.pot ("0", "w", "e2", 1.0e3, Taper::linear, 0.7); n.C ("w", "0", 4.7e-6);
            starve_ = n.variable ("w", "0", kOpen);
            n.C ("c2", "x", 47.0e-9); n.R ("x", "k", 47.0e3);
            // One way a small diode, the other way both junctions of a transistor.
            n.diodePair ("k", "0", {}, { 8.0e-14, 1.0 });
            // Load of the tone stage behind; it is solved with the rest.
            n.R ("k", "l", 47.0e3); n.C ("l", "0", 10.0e-9);
            n.C ("k", "h", 2.2e-9); n.C ("k", "h2", 6.8e-9); more_ = n.variable ("h2", "h", 1.0); n.R ("h", "0", 47.0e3);
            tone_ = n.pot ("l", "tw", "h", 100.0e3, Taper::linear, 0.5);
            through_ = n.variable ("tw", "o", 1.0); around_ = n.variable ("k", "o", kOpen);
            n.C ("o", "q", 47.0e-9); n.R ("q", "0", 330.0e3);
            n.output ("q"); n.output ("c2");
            n.resolvePairs (0.02); n.watch (0, 0.002);
            n.prepare (0.5 * rate);
        }
        {
            Net& n = nets_[1];
            n.input ("q");
            n.opamp ("q", "m", "a", { 2.0e4, 3.2, -4.2 }); n.R ("m", "a", 33.0e3); n.C ("m", "a", 100.0e-12);
            boost_ = n.variable ("m", "s", 10.0e3); n.R ("s", "z", 4.7e3); n.C ("z", "0", 100.0e-9);
            n.R ("a", "b", 470.0); n.C ("b", "v", 4.7e-6); volume_ = n.pot ("0", "out", "v", 10.0e3, Taper::audio, 1.0);
            n.output ("out");
            n.prepare (rate);
        }
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        switch (role)
        {
            case volume: nets_[1].setPot (volume_, fraction (value)); break;
            case tone:   n.setPot (tone_, fraction (value)); break;
            case curds:  n.setPot (curds_, fraction (value)); break;
            case mode:   mode_ = (int) value; settleMode(); break;
            case boost:  nets_[1].setOhms (boost_, value > 0.5 ? 4.7e3 : 10.0e3); break;
            case crumble: crumble_ = value; settleMode(); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    static constexpr double kOpen = 1.0e9;
    // 0 around the tone stage, 1 less treble capacitor, 2 both, 3 both and the starved pair.
    void settleMode() noexcept
    {
        Net& n = nets_[0];
        n.setOhms (around_, mode_ == 0 ? 1.0 : kOpen); n.setOhms (through_, mode_ == 0 ? kOpen : 1.0);
        n.setOhms (more_, mode_ >= 2 ? 1.0 : kOpen);
        n.setOhms (starve_, mode_ == 3 ? 1.0e3 + 1.0e3 * fraction (crumble_) : kOpen);
    }
    int volume_ = 0, tone_ = 0, curds_ = 0, starve_ = 0, more_ = 0, through_ = 0, around_ = 0, boost_ = 0, mode_ = 1;
    double crumble_ = 5.0;
};
} // namespace

void addRind (Registry& r)
{
    addPedal<RindVoice> (r, Method::circuit, "fuzz.rind", "Rind Fuzz", "Lovetone Big Cheese",
        "Buffer, both transistors with their two feedback loops, the unequal clipping pair, the tone stage and the amplifier behind it, from one build document. "
        "The switch goes around the tone control (Off), through it with a small or a large treble capacitor (1, 2), or starves the pair as well (Cheese). "
        "The order of the positions on the original is an estimate. Crumble is the bias trimmer of Cheese, which was inside; Boost is an option of the document. Pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 6.0f), dial (tone, "tone", "Tone", 5.0f), dial (curds, "curds", "Curds", 7.0f), choice (mode, "mode", "Switch", { "Off", "1", "2", "Cheese" }, 1.0f),
          onOff (boost, "boost", "Boost", 0.0f), dial (crumble, "crumble", "Crumble", 5.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (4.0f) });
}
} // namespace mr::fuzz
