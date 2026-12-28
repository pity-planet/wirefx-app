#include "DynamicsDsp.h"
#include "OtaPedal.h"

namespace mr::dynamics
{
namespace
{
class OtaSquash final : public PedalBlock<OtaModel>
{
public:
    enum Param { sustain, level, attack, tone, mix };
    static constexpr double kTrimDb = 8.0;
    explicit OtaSquash (const EffectInfo& info) : PedalBlock (info, { 4, mix, tone, 1500.0, kTrimDb }) {}

protected:
    void fit (OtaModel& m) noexcept override { m.wear(); }
    void control (OtaModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case sustain: m.setSustain (0.1 * x); break;
            case level:   m.setLevel (circuit::taperFraction (circuit::Taper::audio, 0.1 * x)); break;
            case attack:  m.setAttack (470.0 * x); break;
            default:      break;
        }
    }
};
} // namespace

void addOtaSquash (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.ota-squash";
    i.name = "Velvet Clamp";
    i.reference = "MXR Dyna Comp (CA3080 version)";
    i.method = Method::circuit;
    i.note = "Solved from component values: follower, OTA with its emphasis network, phase splitter, two-transistor detector and bias current source. "
             "The OTA is a tanh cell whose input pair is a few millivolts uneven, and the detector does not load the splitter. How much of the top a cable takes is ours. Values come from two published redrawings of the seventies pedal. "
             "Attack, Tone and Mix are additions; a fixed +8 dB trim follows the circuit, whose inverted output is turned back.";
    i.params = { knob ("sustain", "Sustain", 5.0f), knob ("level", "Level", 9.0f), knob ("attack", "Attack", 0.0f),
                 linear ("tone", "Tone", Unit::decibel, -6.0f, 6.0f, 0.0f), mixParam() };
    addBlock<OtaSquash> (r, i);
}
} // namespace mr::dynamics
