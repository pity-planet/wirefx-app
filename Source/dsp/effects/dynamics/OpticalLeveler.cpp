#include "DynamicsDsp.h"
#include "OpticalLeveler.h"

namespace mr::dynamics
{
namespace
{
class OpticalLevelerBlock final : public PedalBlock<OpticalModel>
{
public:
    enum Param { peakReduction, gain, type, emphasis, mix, level };
    explicit OpticalLevelerBlock (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 0.0 }) {}

protected:
    void fit (OpticalModel& m) noexcept override { m.wear(); }
    void control (OpticalModel& m, int index, double x) noexcept override
    {
        using circuit::Taper; using circuit::taperFraction;
        switch (index)
        {
            case peakReduction: m.setReduction (taperFraction (Taper::audio, 0.1 * x)); break;
            case gain:          m.setGain (taperFraction (Taper::audio, 0.1 * x)); break;
            case type:          m.setLimit (x > 0.5); break;
            case emphasis:      m.setEmphasis (0.1 * x); break;
            case level:         m.setTrim (dsp::dbToGain (x)); break;
            default:            break;
        }
    }
};
} // namespace

void addOpticalLeveler (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.optical-leveler";
    i.name = "Glow Cell";
    i.reference = "Teletronix LA-2A";
    i.method = Method::circuit;
    i.note = "Attenuator with the Limit switch, tube gain stages with their feedback, side chain amplifier and emphasis from the maker's manual and the factory drawing. The output follower is ideal inside its clip level, "
             "the panel driver is a gain with a clip level. The light cell is a memory model fitted to the published attack, release and ratio and to the times and the third harmonic measured on six units. "
             "Pot tapers and one trimmer setting are assumed, and the total gain is set to the published 40 dB. Mix and Level are additions.";
    i.params = { knob ("peakReduction", "Peak Reduction", 4.0f), knob ("gain", "Gain", 1.3f), choices ("type", "Type", { "Compress", "Limit" }, 0),
                 knob ("emphasis", "HF emphasis", 0.0f), mixParam(), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
    addBlock<OpticalLevelerBlock> (r, i);
}
} // namespace mr::dynamics
