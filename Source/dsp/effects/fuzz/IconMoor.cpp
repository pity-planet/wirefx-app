// Sustain fuzz of two kinds of transistors: silicon at both ends, germanium in the two
// clipping stages, whose own softness comes long before the red diodes around them. A
// control under the high-pass of the tone stage moves its hole.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { level, tone, fuzz, shift };

class MoorVoice : public Chain<2>
{
public:
    void prepare (double rate)
    {
        begin();
        {
            Net& n = nets_[0];
            front_.addTo (n);
            n.supply ("va", "0", kBattery);
            n.R ("jack", "0", 1.0e6); n.R ("jack", "n1", 39.0e3); n.C ("n1", "b1", 100.0e-9);
            stage (n, "b1", "c1", "e1", silicon (200.0));
            n.C ("c1", "s", 100.0e-9); n.R ("foot", "0", 2.2e3); fuzz_ = n.pot ("foot", "w", "s", 50.0e3, Taper::linear, 0.7);
            // What the next stage takes: 8.2 k and its base, 13 k together for a soft note and 9 k once its diodes
            // conduct. In the middle, less than 1 dB off at either end.
            n.C ("w", "load", 100.0e-9); n.R ("load", "0", 10.8e3);
            n.output ("w");
            n.prepare (rate);
        }
        {
            Net& n = nets_[1];
            // 2N1308: an NPN switching type.
            const BjtModel ge = germanium (110.0, 1.0e-6);
            n.supply ("va", "0", kBattery);
            n.input ("w"); n.C ("w", "n2", 100.0e-9); n.R ("n2", "b2", 8.2e3);
            stage (n, "b2", "c2", "e2", ge); n.C ("c2", "k2", 100.0e-9); n.diodePair ("b2", "k2", kLed, kLed);
            n.C ("c2", "n3", 100.0e-9); n.R ("n3", "b3", 8.2e3);
            stage (n, "b3", "c3", "e3", ge); n.C ("c3", "k3", 100.0e-9); n.diodePair ("b3", "k3", kLed, kLed);
            n.R ("c3", "lp", 39.0e3); n.C ("lp", "0", 6.8e-9); n.C ("c3", "hp", 6.8e-9); shift_ = n.variable ("hp", "0", 14.7e3);
            tone_ = n.pot ("lp", "tw", "hp", 100.0e3, Taper::linear, 0.5);
            n.C ("tw", "b4", 100.0e-9); n.R ("b4", "0", 100.0e3); n.R ("va", "b4", 390.0e3);
            n.bjtForward ("c4", "b4", "e4", silicon (200.0)); n.R ("va", "c4", 10.0e3); n.R ("e4", "0", 2.2e3);
            n.C ("c4", "o", 100.0e-9); level_ = n.pot ("0", "out", "o", 1.0e6, Taper::audio, 1.0);
            n.output ("out"); n.output ("c2"); n.output ("c3");
            n.resolvePairs (0.05);
            n.prepare (0.5 * rate);
        }
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case level: nets_[1].setPot (level_, fraction (value)); break;
            case tone:  nets_[1].setPot (tone_, fraction (value)); break;
            case fuzz:  nets_[0].setPot (fuzz_, fraction (value)); break;
            case shift: nets_[1].setOhms (shift_, 2.2e3 + 25.0e3 * (1.0 - fraction (value))); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return solve (volts * front_.share()); }

private:
    static void stage (Net& n, const char* b, const char* c, const char* e, const BjtModel& q)
    {
        n.R (b, "0", 100.0e3); n.R (b, c, 470.0e3); n.C (b, c, 470.0e-12);
        n.bjt (c, b, e, q); n.R ("va", c, 15.0e3); n.R (e, "0", 100.0);
    }
    int level_ = 0, tone_ = 0, fuzz_ = 0, shift_ = 0;
};
} // namespace

void addMoor (Registry& r)
{
    addPedal<MoorVoice> (r, Method::circuit, "fuzz.moor", "Moor Sustainer", "EarthQuaker Devices Hoof",
        "All four transistors, the diodes and the tone stage with its Shift control, from one traced drawing, solved in two parts at the Fuzz control. "
        "Gain and leakage of the germanium transistors are typical values; the maker matches them by hand to data that are not published. Pickup, equaliser and Direct are additions.",
        { dial (level, "level", "Level", 5.0f), dial (tone, "tone", "Tone", 5.0f), dial (fuzz, "fuzz", "Fuzz", 7.0f), dial (shift, "shift", "Shift", 5.0f),
          icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (-3.5f) });
}
} // namespace mr::fuzz
