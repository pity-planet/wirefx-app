// The germanium pair in one loop as a boutique maker builds it: a resistance in front
// that keeps the lows from flooding it, and a Contour that moves more of the second
// transistor's load to the output.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, fuzz, input, contour, bias };

class OchreVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        input_ = n.variable ("jack", "i", 1.0); n.R ("i", "0", 1.0e6); n.C ("i", "0", 47.0e-12);
        n.C ("i", "b1", 2.2e-6);
        n.bjt ("c1", "b1", "0", germanium (70.0)); n.R ("va", "c1", 33.0e3);
        n.bjt ("c2", "c1", "e2", germanium (110.0));
        contour_ = n.variable ("va", "t", 470.0); bias_ = n.variable ("t", "c2", 9.0e3); n.C ("c1", "c2", 100.0e-12);
        n.R ("b1", "e2", 100.0e3);
        fuzz_ = n.pot ("0", "w", "e2", 1.0e3, Taper::reverseAudio, 1.0); n.C ("w", "0", 22.0e-6);
        n.C ("t", "o", 100.0e-9); volume_ = n.pot ("0", "out", "o", 500.0e3, Taper::audio, 1.0);
        n.output ("out"); n.output ("c2");
        n.resolvePairs (0.05); n.watch (0, 0.003);
        n.prepare (0.5 * rate);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        const double x = fraction (value);
        switch (role)
        {
            case volume:  n.setPot (volume_, x); break;
            case fuzz:    n.setPot (fuzz_, x); break;
            case input:   n.setOhms (input_, 1.0 + 50.0e3 * (1.0 - x)); break;
            case contour: n.setOhms (contour_, 220.0 + 1.0e3 * x); break;
            case bias:    n.setOhms (bias_, value < 5.0 ? 1.0e3 + 1.6e3 * value : 9.0e3 + 3.4e3 * (value - 5.0)); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return -solve (-volts * front_.share()); }

private:
    int volume_ = 0, fuzz_ = 0, input_ = 0, contour_ = 0, bias_ = 0;
};
} // namespace

void addOchre (Registry& r)
{
    addPedal<OchreVoice> (r, Method::circuit, "fuzz.ochre", "Ochre Fuzz", "Fulltone '69 (germanium, four knobs)",
        "Both germanium transistors, the loop, Input, Contour and the pickup in front are solved together, with the values of two build documents. "
        "Against the round fuzz it follows: ten times the output capacitor, so all lows get out, a resistance in front, and more or less of the second transistor's load at the output. "
        "Gain and leakage of the transistors are typical values. Bias is the trimmer inside; pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 7.0f), dial (fuzz, "fuzz", "Fuzz", 8.0f), dial (input, "input", "Input", 6.0f), dial (contour, "contour", "Contour", 6.0f),
          dial (bias, "bias", "Bias", 5.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (1.0f) });
}
} // namespace mr::fuzz
