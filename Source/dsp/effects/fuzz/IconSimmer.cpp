// A germanium PNP and a silicon NPN transistor standing on each other's emitters, and
// two germanium diodes of which one has a resistor in front: even harmonics first.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { harmonics, balance, version, diodes };

class SimmerVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        harmonics_ = n.pot ("0", "w", "jack", 100.0e3, Taper::audio, 0.8);
        n.C ("w", "0", 100.0e-12); n.C ("w", "b1", 47.0e-9);
        BjtModel ge = germanium (80.0, 1.5e-6); ge.pnp = true;
        n.bjt ("c1", "b1", "e", ge);
        first_ = n.variable ("b1", "c1", 220.0e3); foot_ = n.variable ("c1", "0", 20.0e3);
        n.bjt ("c2", "b2", "e", silicon (250.0));
        n.R ("va", "c2", 91.0e3); second_ = n.variable ("c2", "b2", 750.0e3);
        loop_ = n.C ("b2", "c1", 1.0e-6); n.C ("e", "0", 47.0e-6); shunt_ = n.C ("c1", "0", 1.0e-9);
        n.C ("c2", "o", 100.0e-9);
        up_ = n.diode ("r", "0", kGeDiode); n.R ("o", "r", 4.7e3);
        down_ = n.diode ("0", "o", kGeDiode);
        balance_ = n.pot ("0", "out", "o", 50.0e3, Taper::audio, 1.0);
        n.output ("out"); n.output ("c2");
        n.resolvePairs (0.02); n.watch (0, 0.004);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        switch (role)
        {
            case harmonics: n.setPot (harmonics_, fraction (value)); break;
            case balance:   n.setPot (balance_, fraction (value)); break;
            // Two units were traced; the second belongs to a well-known recording engineer.
            case version:
            {
                const bool second = value > 0.5;
                n.setOhms (first_, second ? 51.0e3 : 220.0e3); n.setOhms (foot_, second ? 91.0e3 : 20.0e3); n.setOhms (second_, second ? 3.9e6 : 750.0e3);
                n.setFarads (loop_, second ? 2.2e-6 : 1.0e-6); n.setFarads (shunt_, second ? 1.5e-9 : 1.0e-9);
                break;
            }
            case diodes:    n.setDiodeScale (up_, value > 0.5 ? 1.0 : 0.0); n.setDiodeScale (down_, value > 0.5 ? 1.0 : 0.0); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int harmonics_ = 0, balance_ = 0, first_ = 0, foot_ = 0, second_ = 0, loop_ = 0, shunt_ = 0, up_ = 0, down_ = 0;
};
} // namespace

void addSimmer (Registry& r)
{
    addPedal<SimmerVoice> (r, Method::circuit, "fuzz.simmer", "Simmer Fuzz", "Interfax Harmonic Percolator HP-1",
        "Both transistors, both diodes and the two sliders are solved together. Version has the values of two traced units, "
        "the stock one and the one known as Albini. Gain and leakage of the germanium transistor are typical values; they moved from unit to unit. "
        "Version, Diodes, pickup, equaliser and Direct are additions.",
        { dial (harmonics, "harmonics", "Harmonics", 8.0f), dial (balance, "balance", "Balance", 6.0f), choice (version, "version", "Version", { "Stock", "Albini" }),
          onOff (diodes, "diodes", "Diodes", 1.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (7.0f) });
}
} // namespace mr::fuzz
