// The first bender: a follower that only leakage keeps awake, then two germanium
// stages with their emitters on ground. The second gets its current through the Attack
// control, the third gets none at all and opens for the peaks: a torn, gated sound.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { level, attack, heat };

class ForgeVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 10.0e-9); n.R ("b1", "0", 1.0e6);
        q_[0] = n.bjt ("va", "b1", "e1", germanium (75.0, 1.8e-6, 8.0e-6)); n.R ("e1", "0", 8.2e3);
        n.C ("e1", "b2", 25.0e-6); n.R ("va", "b2", 470.0e3); n.R ("b2", "a", 1.8e3); n.R ("a", "0", 33.0e3);
        attack_ = n.variable ("a", "0", 40.0e3);
        q_[1] = n.bjt ("c2", "b2", "0", germanium (80.0, 3.0e-6, 8.0e-6)); n.R ("va", "c2", 2.2e3);
        n.C ("c2", "b3", 100.0e-9); n.R ("b3", "0", 8.2e3);
        q_[2] = n.bjt ("c3", "b3", "0", germanium (90.0, 6.3e-6, 13.0e-6)); n.R ("va", "c3", 15.0e3);
        // The output resistor takes 15 dB away: these units are quiet.
        n.C ("c3", "o", 100.0e-9); n.R ("o", "0", 56.0e3); n.R ("o", "p", 2.2e6);
        level_ = n.pot ("0", "out", "p", 500.0e3, Taper::audio, 1.0);
        n.output ("out"); n.output ("c3");
        n.resolvePairs (0.004); n.watch (0, 0.001);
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
            case attack: n.setOhms (attack_, 1.0 + 50.0e3 * fraction (value)); break;
            // Leakage doubles about every ten degrees; 5 is room temperature.
            case heat:   for (const int q : q_) n.setLeakage (q, std::exp2 (0.4 * (value - 5.0))); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return -block_.high (solve (-volts * front_.share())); }

private:
    int level_ = 0, attack_ = 0, q_[3] {};
};
} // namespace

void addForge (Registry& r)
{
    addPedal<ForgeVoice> (r, Method::circuit, "fuzz.forge", "Forge Fuzz", "Sola Sound Tone Bender MkI (1965)",
        "All three germanium transistors with the values of the units in metal boxes, from a published comparison and one trace. "
        "The first and the last stage are biased by leakage alone, as in the original, so Heat changes the sound a lot: it is the temperature of the transistors, and an addition. "
        "Gain and leakage are typical values, chosen so that the voltages match those published. Pickup, equaliser and Direct are additions.",
        { dial (level, "level", "Level", 6.0f), dial (attack, "attack", "Attack", 8.0f), dial (heat, "heat", "Heat", 5.0f), icon::guitarKnob(), icon::pickupKnob(),
          lowBand(), midBand(), highBand(), direct(), trim (-2.0f) });
}
} // namespace mr::fuzz
