#include "DynamicsDsp.h"
#include "SwellPedal.h"

namespace mr::dynamics
{
namespace
{
class SlowBow final : public PedalBlock<SwellModel>
{
public:
    enum Param { sens, attack, level, riseScale, mix };
    explicit SlowBow (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 0.0 }, "Gain") {}

    void prepare (double fs, int maxBlock) override { level_.prepare (fs, 12.0); PedalBlock::prepare (fs, maxBlock); }
    void reset() noexcept override                  { PedalBlock::reset(); level_.snap(); }
    void process (Block& b) noexcept override
    {
        PedalBlock::process (b);
        for (int i = 0; i < b.numSamples; ++i) { const double g = level_.next(); b.left[i] = toFloat (g * b.left[i]); b.right[i] = toFloat (g * b.right[i]); }
    }

protected:
    void update (int index) noexcept override
    {
        PedalBlock::update (index);
        if (index == level) level_.set (dsp::dbToGain (value (level)));
    }
    void control (SwellModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case sens:      m.setSens (circuit::taperFraction (circuit::Taper::audio, 0.1 * x)); break;
            case attack:    m.setRise (0.1 * x); break;
            case riseScale: m.setRange (x); break;
            default:        break;
        }
    }

private:
    Glide level_;
};
} // namespace

void addSlowBow (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.slow-bow";
    i.name = "Bow Arm";
    i.reference = "BOSS SG-1 Slow Gear";
    i.method = Method::circuit;
    i.note = "Solved from a replica schematic with the older values its parts list gives as alternatives. FET grade and trimmer setting are nominal; the trimmer stands where the longest swell still opens fully. "
             "The followers are ideal, the phase splitter has its two source resistances and clip levels. Level, Rise range and Mix are additions.";
    i.params = { knob ("sens", "Sens", 5.0f), knob ("attack", "Rise time", 5.0f), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
                 linear ("riseScale", "Rise range", Unit::none, 1.0f, 20.0f, 1.0f), mixParam() };
    addBlock<SlowBow> (r, i);
}
} // namespace mr::dynamics
