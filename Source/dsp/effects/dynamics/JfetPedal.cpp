#include "DynamicsDsp.h"
#include "JfetPedal.h"

namespace mr::dynamics
{
namespace
{
class ShuntJfet final : public PedalBlock<JfetModel>
{
public:
    enum Param { sustain, level, attack, tone, mix };
    explicit ShuntJfet (const EffectInfo& info) : PedalBlock (info, { 4, mix, tone, 1500.0, 4.0 }) {}
    double tailSeconds() const noexcept override { return 0.2; }   // the 4.7 uF coupling capacitors

protected:
    void fit (JfetModel& m) noexcept override { m.wear(); }
    void control (JfetModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case sustain: m.setBias (2.0 - 0.11 * x + 0.002 * x * x); break;                             // 2.0, 1.5 and 1.1 V at 0, 5 and 10
            case level:   m.setLevel (0.1 * x); break;
            case attack:  m.setAttackOhms (x < 3.0 ? 300.0 * std::pow (5.0, x / 3.0) : 1500.0 * std::pow (10.0, (x - 3.0) / 7.0)); break;
            default:      break;
        }
    }
};
} // namespace

void addShuntJfet (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.shunt-jfet";
    i.name = "Small Hours";
    i.reference = "Dan Armstrong Orange Squeezer";
    i.method = Method::circuit;
    i.note = "Solved from the original's schematic with all its parts. The JFET's pinch-off is a nominal value, set so that the documented 1.5 V bias closes it at rest; "
             "the rectifier is a typical germanium diode. Sustain moves the internal bias trimmer. A lift of the treble of our own stands for the missing cable between guitar and pedal. Attack, Tone and Mix are additions; a fixed +4 dB trim follows the circuit.";
    i.params = { knob ("sustain", "Sustain", 5.0f), knob ("level", "Level", 9.0f), knob ("attack", "Attack", 3.0f),
                 linear ("tone", "Tone", Unit::decibel, -6.0f, 6.0f, 0.0f), mixParam() };
    addBlock<ShuntJfet> (r, i);
}
} // namespace mr::dynamics
