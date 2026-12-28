#include "DynamicsDsp.h"
#include "VcaPedal.h"

namespace mr::dynamics
{
namespace
{
class VcaSustain final : public PedalBlock<VcaModel>
{
public:
    enum Param { level, tone, attack, sustain, mix };
    explicit VcaSustain (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 9.0 }) {}

protected:
    void fit (VcaModel& m) noexcept override { m.wear(); }
    void control (VcaModel& m, int index, double x) noexcept override
    {
        using circuit::Taper; using circuit::taperFraction;
        switch (index)
        {
            case level:   m.setLevel (taperFraction (Taper::audio, 0.1 * x)); break;
            case tone:    m.setTone (0.1 * x); break;
            case attack:  m.setRecharge (taperFraction (Taper::reverseAudio, 0.1 * x)); break;
            case sustain: m.setSustain (0.1 * x); break;
            default:      break;
        }
    }
};
} // namespace

void addVcaSustain (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.vca-sustain";
    i.name = "Long Thread";
    i.reference = "BOSS CS-3 Compression Sustainer";
    i.method = Method::circuit;
    i.note = "Side chain, gain memory, VCA control law, tone and level solved from component values of a published clone. The VCA is a log cell of 6.1 mV per dB; that its two halves differ a little and hand the wave over near zero is ours. "
             "Input buffer and output follower are ideal; the J201's current is chosen to match the published source voltage. Mix is an addition; a fixed +9 dB trim follows the circuit.";
    i.params = { knob ("level", "Level", 9.0f), knob ("tone", "Tone", 5.0f), knob ("attack", "Attack", 5.0f), knob ("sustain", "Sustain", 5.0f), mixParam() };
    addBlock<VcaSustain> (r, i);
}
} // namespace mr::dynamics
