// The flocked octave fuzz of 1971.
#include "IconSplitter.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, tone, sustain, octave };

class FlockVoice : public Chain<2>
{
public:
    void prepare (double rate)
    {
        begin();
        first_.build (nets_[0], front_); nets_[0].prepare (rate);
        second_.build (nets_[1]); nets_[1].prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        switch (role)
        {
            case volume:  nets_[1].setPot (second_.volume, fraction (value)); break;
            case tone:    nets_[1].setPot (second_.tone, fraction (value)); break;
            case sustain: nets_[0].setPot (first_.sustain, fraction (value)); break;
            // Off leaves the other diode in series, which is what the switch of the original does.
            case octave:  nets_[0].setDiodeScale (first_.octave, value > 0.5 ? 1.0 : 0.0); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    Splitter first_;
    SplitterClipper second_;
};
} // namespace

void addFlock (Registry& r)
{
    addPedal<FlockVoice> (r, Method::circuit, "fuzz.flock", "Flock Octave Fuzz", "Foxx Tone Machine (1971)",
        "All four transistors, both pairs of germanium diodes, the octave switch and the tone control, from two build documents that agree but for one capacitor (3 n is used). "
        "Solved in two parts at the Sustain control. Transistor and diode data are typical ones. Pickup, equaliser and Direct are additions.",
        { dial (volume, "volume", "Volume", 6.5f), dial (tone, "tone", "Tone", 4.0f), dial (sustain, "sustain", "Sustain", 8.0f), onOff (octave, "octave", "Octave", 1.0f),
          icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (4.5f) });
}
} // namespace mr::fuzz
