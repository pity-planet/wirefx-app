// The three-knob bender: two germanium transistors on one load, the second riding on
// the first, into a third one without bias whose diode keeps the coupling capacitor
// from closing it. Tone fades between a treble path and the full signal.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { volume, fuzz, tone, heat };

class TongsVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 100.0e-9); n.R ("va", "b1", 220.0e3); n.R ("b1", "0", 47.0e3); n.C ("b1", "c", 220.0e-12);
        q_[0] = n.bjt ("c", "b1", "e1", germanium (70.0)); n.R ("e1", "0", 10.0e3);
        q_[1] = n.bjt ("c", "e1", "e2", germanium (80.0)); n.R ("va", "c", 10.0e3); n.R ("e2", "0", 3.3e3); n.C ("e2", "0", 10.0e-6);
        n.C ("c", "f", 220.0e-9); fuzz_ = n.variable ("f", "b3", 20.0e3);
        n.diode ("0", "b3", kGeDiode);
        q_[2] = n.bjt ("c3", "b3", "0", germanium (90.0, 1.5e-6));
        // Half a supply through 10 k twice: its middle is the output for the lows.
        n.R ("va", "h", 10.0e3); n.R ("h", "0", 10.0e3); n.R ("h", "c3", 18.0e3);
        n.C ("h", "full", 100.0e-9); n.C ("c3", "thin", 2.2e-9); n.R ("thin", "0", 10.0e3);
        tone_ = n.pot ("thin", "tw", "full", 100.0e3, Taper::linear, 0.5);
        n.R ("tw", "p", 220.0e3); volume_ = n.pot ("0", "out", "p", 100.0e3, Taper::linear, 1.0);
        n.output ("out"); n.output ("c3");
        n.resolvePairs (0.004); n.watch (0, 0.003);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        const double x = fraction (value);
        switch (role)
        {
            case volume: n.setPot (volume_, x); break;
            case fuzz:   n.setOhms (fuzz_, 1.0 + 100.0e3 * (1.0 - x)); break;
            case tone:   n.setPot (tone_, x); break;
            case heat:   for (const int q : q_) n.setLeakage (q, std::exp2 (0.4 * (value - 5.0))); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return -block_.high (solve (-volts * front_.share())); }

private:
    int volume_ = 0, fuzz_ = 0, tone_ = 0, q_[3] {};
};
} // namespace

void addTongs (Registry& r)
{
    addPedal<TongsVoice> (r, Method::circuit, "fuzz.tongs", "Tongs Fuzz", "Sola Sound Tone Bender MkIII (three knobs, 1968)",
        "All three germanium transistors, the diode and the tone network are solved together from a published drawing. Tone goes from thin and bright at 0 to full at 10. "
        "The transistors were unmarked: gain and leakage are typical values. Heat is their temperature, an addition like pickup, equaliser and Direct.",
        { dial (volume, "volume", "Volume", 6.0f), dial (fuzz, "fuzz", "Fuzz", 8.0f), dial (tone, "tone", "Tone", 5.0f), dial (heat, "heat", "Heat", 5.0f),
          icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (10.0f) });
}
} // namespace mr::fuzz
