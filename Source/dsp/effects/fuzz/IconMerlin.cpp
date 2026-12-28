// The octave fuzz without a transformer: amplifier with a PNP input in one loop, a
// Darlington phase splitter, two silicon diodes into a resistor, and a follower.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { drive, volume, octave };

class MerlinVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        // Two transistors in one case: twice the base voltage, so a very small current.
        const BjtModel pair { 1.0e-24, 8000.0, 3.0 };
        n.C ("jack", "b1", 10.0e-9); n.C ("b1", "0", 470.0e-12); n.R ("b1", "0", 680.0e3); n.R ("b1", "ref", 820.0e3); n.R ("ref", "va", 180.0e3); n.C ("ref", "0", 22.0e-6);
        n.bjt ("c1", "b1", "e1", { 1.0e-14, 180.0, 4.0, true });
        n.R ("c1", "0", 100.0e3); n.R ("c1", "z", 220.0); n.C ("z", "0", 1.0e-9);
        n.bjt ("c2", "c1", "e2", pair); n.R ("va", "c2", 39.0e3); n.R ("e2", "0", 39.0e3); n.C ("e2", "0", 100.0e-9);
        n.R ("e1", "y", 220.0); n.R ("y", "c2", 47.0e3); n.C ("y", "g", 22.0e-6); drive_ = n.variable ("g", "0", 1.0e3);
        n.C ("c2", "b3", 10.0e-9); n.R ("va", "b3", 470.0e3); n.R ("b3", "0", 330.0e3);
        n.bjt ("c3", "b3", "e3", pair); n.R ("va", "c3", 10.0e3); n.R ("e3", "0", 10.0e3);
        n.C ("c3", "x", 22.0e-6); n.R ("c3", "x", 2.2e6); n.C ("e3", "w", 22.0e-6); n.R ("e3", "w", 820.0e3);
        n.diode ("x", "o", {}); second_ = n.diode ("w", "o", {}); n.R ("o", "0", 100.0e3);
        n.C ("o", "v", 10.0e-9); volume_ = n.pot ("0", "vw", "v", 1.0e6, Taper::audio, 1.0);
        n.C ("vw", "b4", 10.0e-9); n.R ("b4", "0", 1.1e6); n.follower ("b4", "out"); n.R ("out", "0", 9.4e3);
        n.output ("out"); n.output ("o");
        n.resolvePairs (0.01); n.watch (0, 0.005);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case drive:  nets_[0].setOhms (drive_, 1.0 + 10.0e3 * (1.0 - circuit::taperFraction (Taper::reverseAudio, fraction (value)))); break;
            case volume: nets_[0].setPot (volume_, fraction (value)); break;
            case octave: nets_[0].setDiodeScale (second_, value > 0.5 ? 1.0 : 0.0); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int drive_ = 0, volume_ = 0, second_ = 0;
};
} // namespace

void addMerlin (Registry& r)
{
    addPedal<MerlinVoice> (r, Method::circuit, "fuzz.merlin", "Merlin Octave", "Roger Mayer Octavia (without transformer)",
        "The complete circuit from a published drawing; each Darlington transistor is one device here. It has no transformer, so the lows and the attack differ from the other Octavia in this list. "
        "The Dunlop Octavio is sold as a copy of an early unit by the same designer. No drawing of it was found, so this block is the nearest, not that pedal. "
        "Octave off lifts one diode. Octave, pickup, equaliser and Direct are additions.",
        { dial (drive, "drive", "Drive", 8.0f), dial (volume, "volume", "Volume", 6.0f), onOff (octave, "octave", "Octave", 1.0f), icon::guitarKnob(), icon::pickupKnob(),
          lowBand(), midBand(), highBand(), direct(), trim (2.0f) });
}
} // namespace mr::fuzz
