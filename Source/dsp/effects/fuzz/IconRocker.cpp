// The plastic octave fuzz with a pedal for a tone control: no knobs at all, the foot
// moves the wiper of a pot across the notch filter from its dark side to nothing.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { travel, level };

class RockerVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        const BjtModel q = silicon (300.0);
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.R ("jack", "0", 1.0e6); n.R ("jack", "n1", 22.0e3); n.C ("n1", "b1", 10.0e-6);
        n.R ("va", "b1", 100.0e3); n.R ("b1", "0", 10.0e3); n.C ("b1", "c1", 2.2e-9);
        n.bjt ("c1", "b1", "e1", q); n.R ("va", "c1", 47.0e3); n.R ("e1", "0", 1.8e3); n.C ("e1", "0", 100.0e-9);
        n.bjt ("c2", "c1", "e2", q); n.R ("va", "c2", 10.0e3); n.R ("e2", "0", 10.0e3);
        n.C ("c2", "b3", 1.0e-6); n.C ("e2", "b4", 1.0e-6);
        for (const char* b : { "b3", "b4" }) { n.R ("va", b, 100.0e3); n.R (b, "0", 10.0e3); }
        n.bjtForward ("cc", "b3", "ee", silicon (260.0)); n.bjtForward ("cc", "b4", "ee", silicon (230.0));
        n.R ("va", "cc", 10.0e3); n.R ("ee", "0", 1.8e3); n.C ("ee", "0", 10.0e-6);
        n.C ("cc", "d", 10.0e-6); n.diodePair ("d", "0", kGeDiode, kGeDiode); n.C ("d", "t", 10.0e-6);
        n.R ("t", "s", 22.0e3); n.C ("s", "0", 100.0e-9); n.C ("t", "o", 4.7e-9); n.R ("s", "o", 10.0e3); n.R ("o", "0", 100.0e3);
        travel_ = n.pot ("0", "o", "s", 250.0e3, Taper::linear, 0.5);
        n.output ("o"); n.output ("cc");
        n.resolvePairs (0.005); n.watch (0, 0.001);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        // At the very end of the track the sound would be gone; the pedal stops before it.
        if (role == travel) nets_[0].setPot (travel_, 1.0 - 0.985 * fraction (value));
        else if (role == level) level_ = circuit::taperFraction (Taper::audio, fraction (value));
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return level_ * block_.high (solve (volts * front_.share())); }

private:
    int travel_ = 0;
    double level_ = 1.0;
};
} // namespace

void addRocker (Registry& r)
{
    addPedal<RockerVoice> (r, Method::circuit, "fuzz.rocker", "Rocker Octave Fuzz", "Kay Fuzz Tone F-1",
        "All four transistors, the germanium diodes and the filter under the treadle are solved together; the values come from two verified layouts that agree. "
        "Treadle is the only control of the original, best moved with a foot pedal: dark at 0, a hole in the middle, thin and quiet at 10. "
        "How far the original's travel reaches is an estimate. Level, pickup, equaliser and Direct are additions.",
        { dial (travel, "treadle", "Treadle", 5.0f), dial (level, "level", "Level", 10.0f), icon::guitarKnob(), icon::pickupKnob(),
          lowBand(), midBand(), highBand(), direct(), trim (10.0f) });
}
} // namespace mr::fuzz
