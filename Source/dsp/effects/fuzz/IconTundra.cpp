// A direct-coupled silicon pair that keeps the lows of a played bass: the emitter of the second
// is grounded by 100 uF through the Wool control, and Pinch turns the bias until the
// wave becomes a narrow pulse.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { output, eq, pinch, wool, cut };

class TundraVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        const BjtModel q = silicon (200.0);
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 220.0e-9); n.C ("b1", "0", 10.0e-9);
        n.bjt ("c1", "b1", "0", q); n.R ("va", "c1", 56.0e3);
        n.bjt ("c2", "c1", "e2", q); n.R ("va", "c2", 22.0e3); n.R ("e2", "0", 2.2e3);
        n.R ("b1", "k", 100.0e3); pinch_ = n.variable ("k", "e2", 250.0e3);
        n.C ("e2", "f", 100.0e-6); wool_ = n.variable ("f", "0", 1.0);
        // Full range on one side, what a 10 n capacitor lets through on the other.
        n.C ("c2", "h", 10.0e-9); n.C ("c2", "m", 100.0e-6); n.R ("m", "h", 10.0e3); n.R ("m", "l", 5.1e3); n.C ("l", "0", 220.0e-9);
        eq_ = n.pot ("l", "tw", "h", 10.0e3, Taper::linear, 0.5);
        out_ = n.C ("tw", "o", 100.0e-9);
        output_ = n.pot ("0", "out", "o", 10.0e3, Taper::linear, 1.0);
        n.output ("out"); n.output ("c2");
        n.resolvePairs (0.004); n.watch (0, 0.0005);
        n.prepare (0.5 * rate);
        block_.set (rate, 5.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        const double x = fraction (value);
        switch (role)
        {
            case output: n.setPot (output_, x); break;
            case eq:     n.setPot (eq_, x); break;
            case pinch:  n.setOhms (pinch_, 1.0 + 500.0e3 * (1.0 - x)); break;
            case wool:   n.setOhms (wool_, 1.0 + 5.0e3 * (1.0 - circuit::taperFraction (Taper::reverseAudio, x))); break;
            case cut:    { static constexpr double farads[] { 10.0e-6, 100.0e-9, 33.0e-9 }; n.setFarads (out_, farads[std::clamp ((int) value, 0, 2)]); break; }
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int output_ = 0, eq_ = 0, pinch_ = 0, wool_ = 0, out_ = 0;
};
} // namespace

void addTundra (Registry& r)
{
    addPedal<TundraVoice> (r, Method::circuit, "fuzz.tundra", "Tundra Fuzz", "Z.Vex Woolly Mammoth",
        "Both transistors, all four controls and the pickup in front are solved together from a published trace. "
        "Transistor data are typical ones. Lows is the size of the output capacitor: Full is the later sister model's setting for sub bass, "
        "Stock 100 n, Lean 33 n. Lows, pickup, equaliser and Direct are additions. For bass and for guitar.",
        { dial (output, "output", "Output", 5.0f), dial (eq, "eq", "EQ", 5.0f), dial (pinch, "pinch", "Pinch", 5.0f), dial (wool, "wool", "Wool", 7.0f),
          choice (cut, "lows", "Lows", { "Full", "Stock", "Lean" }, 1.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (2.0f) });
}
} // namespace mr::fuzz
