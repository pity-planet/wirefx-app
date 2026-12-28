// The plug-in fuzz whose second transistor shunts its own supply rail.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { attack, level, guitar, source, battery };

class ReedVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        net_ = Net();
        Net& n = net_;
        guitar_.addTo (n);
        battery_ = n.supply ("battery", "0", 9.0);
        // One drawing has a linear pot here, the parts list of the other a logarithmic one. The stage behind is so strong
        // that a linear one is all fuzz from 1 on; this way the first quarter goes from an edge to full fuzz.
        attack_ = n.pot ("0", "wiper", "jack", 100.0e3, Taper::audio, 0.8);
        n.C ("wiper", "b1", 22.0e-9);
        // Everything hangs on one node behind 18 k, which is the output as well.
        n.R ("battery", "rail", 18.0e3);
        n.R ("rail", "middle", 560.0e3); n.C ("middle", "0", 22.0e-9); n.R ("middle", "b1", 560.0e3); n.R ("b1", "0", 150.0e3);
        n.bjt ("c1", "b1", "0", { 3.0e-15, 60.0, 4.0 });
        n.R ("rail", "c1", 18.0e3);
        n.C ("rail", "c1", 50.0e-12);
        n.bjt ("0", "c1", "rail", { 1.4e-15, 180.0, 4.0, true });
        n.C ("rail", "clip", 22.0e-9);
        n.diodePair ("clip", "0", {}, {});
        level_ = n.pot ("0", "out", "clip", 100.0e3, Taper::audio, 1.0);
        n.output ("out");
        n.resolveEdges (0.02);
        n.prepare (rate);
        block_.set (rate, 10.0);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case attack:  net_.setPot (attack_, fraction (value)); break;
            case level:   net_.setPot (level_, fraction (value)); break;
            case guitar:  volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source:  kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
            case battery: net_.setVolts (battery_, value); break;
        }
    }

    void   reset() noexcept             { net_.reset(); block_.reset(); }
    // The clipping diodes leave a DC component to the input capacitor of whatever follows.
    double tick (double volts) noexcept { return block_.high (net_.processResolved (volts * guitar_.share())); }
    int    numNets() const noexcept     { return 1; }
    Net&   net (int) noexcept           { return net_; }

private:
    Net net_;
    Guitar guitar_;
    dsp::OnePole block_;
    int attack_ = 0, level_ = 0, battery_ = 0, kind_ = 0;
    double volume_ = 10.0;
};
} // namespace

void addReed (Registry& r)
{
    addPedal<ReedVoice> (r, Method::circuit, "fuzz.reed", "Reed Fuzz", "Jordan Boss Tone",
        "The complete circuit including the supply rail that collapses under loud notes. "
        "Transistor data are typical values that reproduce the voltages measured in a unit. "
        "Pickup, battery voltage and Direct are additions.",
        { dial (attack, "attack", "Attack", 8.0f), dial (level, "level", "Level", 10.0f), guitarVolume (guitar), pickup (source), knob (battery, "starve", "Battery Volts", Unit::none, 5.5f, 9.0f, 9.0f), direct(), trim (4.0f) });
}
} // namespace mr::fuzz
