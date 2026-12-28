// Two ways to set a level: a trim in decibels and a pedal with a choice of tapers.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
void applyGain (Block& b, Glide& gain) noexcept
{
    for (int i = 0; i < b.numSamples; ++i)
    {
        const double g = gain.next();
        b.left[i] = (float) (g * b.left[i]);
        b.right[i] = (float) (g * b.right[i]);
    }
}

class LevelTrim : public ParamBlock
{
public:
    enum Param { gain, polarity };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override { gain_.prepare (fs, 10.0); updateAll(); reset(); }
    void reset() noexcept override         { gain_.snap(); }
    void process (Block& b) noexcept override { applyGain (b, gain_); }

protected:
    void update (int) noexcept override
    {
        const double g = atMin (gain) ? 0.0 : dsp::dbToGain (value (gain));
        gain_.set (isOn (polarity) ? -g : g);
    }

private:
    Glide gain_;
};

class TreadleLevel : public ParamBlock
{
public:
    enum Param { position, heel, toe, curve };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override { gain_.prepare (fs, 10.0); updateAll(); reset(); }
    void reset() noexcept override         { gain_.snap(); }
    void process (Block& b) noexcept override { applyGain (b, gain_); }

protected:
    void update (int) noexcept override
    {
        const double lo = 0.01 * value (heel), hi = 0.01 * value (toe);
        gain_.set (lo + (hi - lo) * taper (choice (curve), 0.01 * value (position)));
    }

private:
    // From 0 to 1 along the pedal's travel. The rounded curves are arcs of
    // |x|^a + |y|^a = 1, whose exponents were fitted to a printed graph.
    static double taper (int curve, double p) noexcept
    {
        const auto sagging = [p] (double a) { return 1.0 - std::pow (1.0 - std::pow (p, a), 1.0 / a); };
        switch (curve)
        {
            case 0:  return sagging (2.104);
            case 1:  return sagging (1.406);
            case 3:  return std::pow (1.0 - std::pow (1.0 - p, 2.294), 1.0 / 2.294);
            case 4:  return p < 0.5 ? 0.3 * p : 0.15 + 1.7 * (p - 0.5);
            default: return p;
        }
    }

    Glide gain_;
};
} // namespace

void addLevelTrim (Registry& r)
{
    EffectInfo i;
    i.id = "utility.gain";
    i.name = "Level Trim";
    i.reference = "Darkglass Anagram Gain";
    i.method = Method::utility;
    i.note = "Silent at the lowest position of Gain.";
    i.params = {
        dial ("gain", "Gain", Unit::decibel, -40.1f, 20.0f, 0.0f),
        choiceParam ("polarity", "Polarity", { "Normal", "Inverted" }, 0),
    };
    addBlock<LevelTrim> (r, i);
}

void addTreadleLevel (Registry& r)
{
    EffectInfo i;
    i.id = "utility.volume";
    i.name = "Treadle Level";
    i.reference = "BOSS GX-100 / GT-1000 FOOT VOLUME";
    i.method = Method::behavioural;
    i.note = "Bind Position to the expression pedal. The curves follow a graph printed in the original's guide, read off point by point; "
             "it has no scale, so the exact law of the unit is not known. The Audio curve is an addition.";
    i.params = {
        dial ("position", "Position", Unit::percent, 0.0f, 100.0f, 100.0f),
        dial ("min", "Heel", Unit::percent, 0.0f, 100.0f, 0.0f),
        dial ("max", "Toe", Unit::percent, 0.0f, 100.0f, 100.0f),
        choiceParam ("curve", "Curve", { "Slow 1", "Slow 2", "Normal", "Fast", "Audio" }, 2),
    };
    addBlock<TreadleLevel> (r, i);
}
} // namespace mr::utility
