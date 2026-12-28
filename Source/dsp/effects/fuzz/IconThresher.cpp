// Octave fuzz with a rectifier in front of one transistor stage, a tone control that
// can be stepped around, and a Blend that lets the preamplified guitar through.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, sustain, tone, blend, boost };

class ThresherVoice : public Chain<3>
{
public:
    void prepare (double rate)
    {
        begin();
        const BjtModel q = silicon (300.0);
        {
            Net& n = nets_[0];
            front_.addTo (n);
            n.supply ("va", "0", kBattery);
            n.R ("jack", "n1", 15.0e3); n.C ("n1", "b1", 100.0e-9); n.R ("b1", "0", 150.0e3); n.R ("b1", "m", 560.0e3);
            n.bjt ("c1", "b1", "e1", q); n.R ("va", "c1", 47.0e3); n.R ("e1", "0", 1.5e3);
            n.bjtForward ("va", "c1", "e2", q); n.R ("e2", "0", 10.0e3); n.R ("e2", "m", 120.0e3); n.C ("m", "0", 50.0e-9);
            n.C ("e2", "s", 10.0e-6); n.R ("s", "0", 10.7e3);
            n.output ("s");
            n.prepare (rate);
        }
        {
            Net& n = nets_[1];
            n.supply ("va", "0", kBattery);
            n.input ("in"); n.R ("in", "s", 250.0);
            sustain_ = n.pot ("foot", "w", "s", 10.0e3, Taper::audio, 0.8); n.R ("foot", "0", 680.0);
            n.C ("w", "b3", 100.0e-9); n.R ("va", "b3", 220.0e3); n.R ("b3", "0", 150.0e3);
            n.bjt ("c3", "b3", "e3", q); n.R ("va", "c3", 8.2e3); n.R ("e3", "0", 8.2e3);
            n.C ("c3", "x", 10.0e-6); n.R ("x", "0", 27.0e3); n.C ("e3", "y", 10.0e-6); n.R ("y", "0", 27.0e3);
            n.diode ("b4", "x", kGeDiode); n.diode ("b4", "y", kGeDiode); n.R ("va", "b4", 100.0e3);
            n.bjtForward ("c4", "b4", "e4", q); n.R ("va", "c4", 10.0e3); n.R ("e4", "0", 820.0); n.C ("e4", "0", 10.0e-6);
            n.C ("c4", "d", 10.0e-6); n.diodePair ("d", "0", kGeDiode, kGeDiode); n.C ("d", "t", 10.0e-6);
            n.C ("t", "h", 3.0e-9); n.R ("t", "l", 27.0e3); n.C ("l", "0", 100.0e-9); n.R ("l", "f", 3.9e3);
            tone_ = n.pot ("f", "tw", "h", 25.0e3, Taper::linear, 0.5);
            // The foot switch: straight from the tone control, or mostly around it.
            shaped_ = n.variable ("tw", "top", 1.0); around_ = n.variable ("t", "top", kOpen);
            volume_ = n.pot ("0", "v", "top", 50.0e3, Taper::audio, 0.9);
            n.R ("v", "load", 10.0e3); n.C ("load", "ac", 10.0e-6); n.R ("ac", "0", 9.0e3);
            n.output ("v"); n.output ("foot"); n.output ("c4");
            n.resolvePairs (0.003); n.watch (0, 0.001); n.watch (1, 0.005);
            n.prepare (0.5 * rate);
        }
        {
            Net& n = nets_[2];
            n.supply ("va", "0", kBattery);
            n.input ("v"); n.R ("v", "k", 10.0e3); n.C ("k", "b5", 10.0e-6); n.R ("va", "b5", 150.0e3); n.R ("b5", "0", 18.0e3);
            n.bjt ("c5", "b5", "e5", q); n.R ("va", "c5", 10.0e3); n.R ("e5", "0", 820.0); n.C ("e5", "0", 10.0e-6);
            n.R ("b5", "z", 3.9e3); n.C ("z", "c5", 1.0e-9);
            n.input ("foot");
            n.C ("c5", "wet", 10.0e-6); blend_ = n.pot ("foot", "bw", "wet", 100.0e3, Taper::linear, 1.0);
            n.C ("bw", "out", 100.0e-9); n.R ("out", "0", 1.0e6);
            n.output ("out");
            n.prepare (rate);
        }
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case volume:  nets_[1].setPot (volume_, fraction (value)); break;
            case sustain: nets_[1].setPot (sustain_, fraction (value)); break;
            case tone:    nets_[1].setPot (tone_, fraction (value)); break;
            case blend:   nets_[2].setPot (blend_, fraction (value)); break;
            case boost:   nets_[1].setOhms (shaped_, value > 0.5 ? 1.0 : 100.0e3); nets_[1].setOhms (around_, value > 0.5 ? kOpen : 47.0e3); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept
    {
        // The last net has two inputs: the fuzz and the guitar for the Blend control.
        return block_.high (solve (volts * front_.share(), [this] (double& a, double& b)
        {
            through (nets_[0], a, b); through (nets_[1], a, b);
            for (int half = 0; half < 2; ++half)
            {
                const double both[2] { nets_[1].paired (0, half), nets_[1].paired (1, half) };
                nets_[2].processMulti (both);
                (half == 0 ? a : b) = nets_[2].out (0);
            }
        }));
    }

private:
    static constexpr double kOpen = 1.0e9;
    int volume_ = 0, sustain_ = 0, tone_ = 0, blend_ = 0, shaped_ = 0, around_ = 0;
};
} // namespace

void addThresher (Registry& r)
{
    addPedal<ThresherVoice> (r, Method::circuit, "fuzz.thresher", "Thresher Octave Fuzz", "Fender Blender (1968)",
        "All five transistors, both pairs of germanium diodes and all controls, from a published drawing. Solved in three parts that a follower and the volume control separate. "
        "Blend at 10 is the fuzz alone; towards 0 the guitar comes in behind the preamplifier. Tone Boost is the second foot switch. "
        "Transistor data are those of the substitutes named in the drawing. Pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 6.0f), dial (sustain, "sustain", "Sustain", 8.0f), dial (tone, "tone", "Tone", 5.0f), dial (blend, "blend", "Blend", 10.0f),
          onOff (boost, "boost", "Tone Boost", 1.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (1.0f) });
}
} // namespace mr::fuzz
