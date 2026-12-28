// The second professional bender: one leaky germanium stage pushes the pair in one
// loop far beyond what a guitar alone can do.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { level, attack, heat };

class BellowsVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "0", 10.0e-9); n.C ("jack", "b1", 5.0e-6); n.R ("b1", "0", 100.0e3);
        q_[0] = n.bjt ("c1", "b1", "0", germanium (65.0, 1.2e-6, 4.0e-6)); n.R ("va", "c1", 10.0e3);
        n.C ("c1", "b2", 100.0e-9);
        q_[1] = n.bjt ("c2", "b2", "0", germanium (70.0, 0.8e-6, 4.0e-6)); n.R ("va", "c2", 100.0e3);
        q_[2] = n.bjt ("c3", "c2", "e3", germanium (105.0, 0.8e-6, 4.0e-6)); n.R ("c3", "t", 8.2e3); n.R ("va", "t", 470.0);
        n.R ("b2", "e3", 100.0e3);
        attack_ = n.pot ("0", "w", "e3", 1.0e3, Taper::linear, 0.8); n.C ("w", "0", 5.0e-6);
        n.C ("t", "o", 10.0e-9); level_ = n.pot ("0", "out", "o", 100.0e3, Taper::audio, 1.0);
        n.output ("out"); n.output ("c3");
        n.resolvePairs (0.02); n.watch (0, 0.003);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        switch (role)
        {
            case level:  n.setPot (level_, fraction (value)); break;
            case attack: n.setPot (attack_, fraction (value)); break;
            case heat:   for (const int q : q_) n.setLeakage (q, std::exp2 (0.4 * (value - 5.0))); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return -block_.high (solve (-volts * front_.share())); }

private:
    int level_ = 0, attack_ = 0, q_[3] {};
};
} // namespace

void addBellows (Registry& r)
{
    addPedal<BellowsVoice> (r, Method::circuit, "fuzz.bellows", "Bellows Fuzz", "Sola Sound Tone Bender MkII Professional (1966)",
        "All three germanium transistors, both controls and the pickup in front, from two drawings that agree. The voltages at rest lie in the ranges that a build document gives. "
        "The first stage has no bias but its own leakage: Heat is the temperature of the transistors, an addition. Pickup, equaliser and Direct are additions too.",
        { dial (level, "level", "Level", 7.0f), dial (attack, "attack", "Attack", 8.0f), dial (heat, "heat", "Heat", 5.0f), icon::guitarKnob(), icon::pickupKnob(),
          lowBand(), midBand(), highBand(), direct(), trim (5.5f) });
}
} // namespace mr::fuzz
