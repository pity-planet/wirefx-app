// Vibe phasing without its lamp: four unequal stages, an oscillator that can be
// bent out of shape, and a sweep of its own on the right.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

class WarpVibe : public ModEffect
{
public:
    enum Param { speed, intensity, warp, spread, mix, level, notes };
    explicit WarpVibe (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    // Far apart like those of a photocell vibe, but our own: with 47k the four stages
    // turn at 34, 154, 720 and 3390 Hz.
    static constexpr std::array<double, 4> kFarads { 22.0e-9, 100.0e-9, 1.0e-9, 4.7e-9 };
    static constexpr double kMiddle = 47.0e3, kOctaves = 2.2; // resistance at rest, reach either way at full Intensity

    void build() override
    {
        turn_.prepare (fs());
        for (auto& side : stage_) for (size_t k = 0; k < kFarads.size(); ++k) side[k].prepare (rate(), kFarads[k]);
    }
    void clear() noexcept override { turn_.reset(); for (auto& side : stage_) for (auto& s : side) s.reset(); }
    void unlink() noexcept override { stage_[1] = stage_[0]; }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 10.0));
        reach_ = kOctaves * value (intensity) / 100.0;
        bend_ = value (warp);
        offset_ = value (spread) / 20.0; // half a turn at 10
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double side (size_t s, double x, double offset, double dry, double wet) noexcept
    {
        const double siemens = std::exp2 (reach_ * warped (turn_.at (offset), bend_)) / kMiddle;
        double y = x;
        for (auto& stage : stage_[s]) y = stage.run (y, siemens);
        return dry * x + wet * y;
    }
    void frame (double& l, double& r) noexcept override
    {
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        l = side (0, l, 0.0, dry, wet);
        r = linked() ? l : side (1, r, offset_, dry, wet);
        turn_.advance();
    }

    Phase turn_;
    std::array<std::array<AllPass, 4>, 2> stage_;
    Ramp dry_, wet_, level_;
    double reach_ = 1.0, bend_ = 0.0, offset_ = 0.0;
};
} // namespace

void addWarpVibe (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.warp-vibe";
    i.name = "Warp Vibe";
    i.method = Method::behavioural;
    i.note = "Follows the published behaviour of Warp and Spread: a triangle at zero, other shapes to either side, and a right sweep up to half a turn away. "
             "Stage values, sweep range and shapes are our own: below zero the wave leans over with a slow rise and a quick drop, above it folds back at its ends. There is no lamp and so no lag. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.05f, 10.0f, 1.2f, 0.255f, true),
        percent ("intensity", "Intensity", 60.0f),
        dial ("warp", "Warp", Unit::none, -1.0f, 1.0f, 0.0f),
        knob ("spread", "Spread", 5.0f),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<WarpVibe> (r, i);
}
} // namespace mr::modulation
