// Two starved silicon transistors, each held just above saturation by its own feedback
// resistor. Depth blends the first with the thin, twice clipped sound of the second.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, depth };

class RaspVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 50.0e-9); n.R ("b1", "c1", 470.0e3); n.R ("va", "c1", 470.0e3);
        n.bjt ("c1", "b1", "0", silicon (130.0));
        n.C ("c1", "b2", 50.0e-9); n.R ("b2", "c2", 470.0e3); n.R ("va", "c2", 470.0e3);
        n.bjt ("c2", "b2", "0", silicon (110.0));
        n.C ("c1", "one", 2.0e-9); n.C ("c2", "two", 2.0e-9); n.R ("two", "0", 22.0e3);
        depth_ = n.pot ("one", "w", "two", 350.0e3, Taper::linear, 0.8);
        volume_ = n.pot ("0", "out", "w", 33.0e3, Taper::audio, 1.0);
        n.R ("out", "0", 1.0e6);
        n.output ("out"); n.output ("c2");
        n.resolvePairs (0.02); n.watch (0, 0.0015);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        if (role == volume) nets_[0].setPot (volume_, fraction (value));
        else if (role == depth) nets_[0].setPot (depth_, fraction (value));
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int volume_ = 0, depth_ = 0;
};
} // namespace

void addRasp (Registry& r)
{
    addPedal<RaspVoice> (r, Method::circuit, "fuzz.rasp", "Rasp Fuzz", "Mosrite Fuzzrite (silicon, 1968)",
        "The complete circuit from a published drawing, with the 22 k resistor behind the second transistor that the "
        "modular units have. The transistors carry a house number; a low gain is assumed, as builders recommend. The tapers of the pots are not published. "
        "The original is quiet; Output Trim makes up for it. Pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 10.0f), dial (depth, "depth", "Depth", 8.0f), icon::guitarKnob(), icon::pickupKnob(),
          lowBand(), midBand(), highBand(), direct(), trim (8.0f) });
}
} // namespace mr::fuzz
