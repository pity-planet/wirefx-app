// Two silicon transistors with feedback from the collector only, and a control that
// blends the first with the second instead of turning the gain. Behind it a deep notch.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, fuzz, scoop };

class HornetVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        const BjtModel q = silicon (240.0);
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 47.0e-9); n.R ("b1", "c1", 2.2e6); n.C ("b1", "c1", 1.0e-9);
        n.bjt ("c1", "b1", "0", q); n.R ("va", "c1", 22.0e3);
        n.C ("c1", "b2", 47.0e-9); n.R ("b2", "c2", 1.2e6);
        n.bjt ("c2", "b2", "0", q); n.R ("c2", "m", 47.0e3); n.R ("m", "va", 100.0e3); n.C ("m", "va", 47.0e-9);
        n.C ("c2", "p", 3.3e-9); n.C ("c1", "w", 2.2e-9);
        fuzz_ = n.pot ("t", "w", "p", 50.0e3, Taper::linear, 0.8);
        // The bridged T; more resistance under its capacitor fills the hole.
        n.R ("t", "s", 10.0e3); n.C ("t", "o", 1.0e-9); n.R ("o", "s", 15.0e3); n.C ("s", "u", 100.0e-9); scoop_ = n.variable ("u", "0", 1.0);
        volume_ = n.pot ("0", "out", "o", 50.0e3, Taper::linear, 1.0);
        n.output ("out"); n.output ("c2");
        n.resolvePairs (0.01); n.watch (0, 0.001);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case volume: nets_[0].setPot (volume_, fraction (value)); break;
            case fuzz:   nets_[0].setPot (fuzz_, fraction (value)); break;
            case scoop:  nets_[0].setOhms (scoop_, 1.0 + 50.0e3 * std::pow (1.0 - fraction (value), 2.0)); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int volume_ = 0, fuzz_ = 0, scoop_ = 0;
};
} // namespace

void addHornet (Registry& r)
{
    addPedal<HornetVoice> (r, Method::circuit, "fuzz.hornet", "Hornet Fuzz", "Shin-ei Companion FY-2",
        "Both transistors, the Fuzz control and the notch filter are solved together from two drawings, which differ in one "
        "bias resistor (1.2 M is used). Transistor data are typical ones. The original is known for being quieter than the bypassed guitar; Output Trim makes up for it. "
        "Scoop is stock at 10 and fills the hole in the middle below that. Scoop, pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 10.0f), dial (fuzz, "fuzz", "Fuzz", 8.0f), dial (scoop, "scoop", "Scoop", 10.0f),
          icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (15.0f) });
}
} // namespace mr::fuzz
