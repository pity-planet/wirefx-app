// A photocell phaser followed by a panner that runs on an oscillator of its own.
// No component values are published: this follows the panel and the signal flow.
#include "Modulation.h"

namespace mr::modulation
{
namespace
{
class SwingPhaser : public ModEffect
{
public:
    enum Param { speed, feedback, panSpeed, output, depth, mix, panDepth, level, notes };
    explicit SwingPhaser (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    static constexpr double kFarads = 10.0e-9;
    static constexpr double kOpen = 1.5e6, kLit = 5.3e3; // stage corners from about 10 Hz (dark) to 3 kHz

    void build() override
    {
        over_.setFactor (factor()); side_.setFactor (factor());
        for (auto& s : stage_) s.prepare (rate(), kFarads);
        cell_.prepare (fs(), 0.005, 0.030);
        sweep_.prepare (fs()); pan_.prepare (fs());
        place_.prepare (fs(), 20.0);
        bass_.set (rate(), 30.0);
    }
    void clear() noexcept override
    {
        over_.reset(); side_.reset();
        for (auto& s : stage_) s.reset();
        sweep_.reset(); pan_.reset(); bass_.reset();
        cell_.snap (steady()); place_.snap (picked (output));
        last_ = 0.0;
    }
    void dials() noexcept override
    {
        sweep_.setHz (sweepHz (notes, value (speed), 0.05, 20.0));
        pan_.setHz (value (panSpeed));
        loop_ = value (feedback) / 100.0;
        size_ = value (depth) / 100.0; swing_ = value (panDepth) / 100.0;
        const Blend b (value (mix));
        const double even = 1.0 / std::hypot (b.dry, b.wet); // equally loud at every mix
        to (dry_, b.dry * even); to (wet_, b.wet * even); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (sweep_, notes, n); }
    // Even in octaves around 600 Hz, five octaves wide at full depth.
    double steady() const noexcept { return std::clamp (1.0 / (2.0 * kPi * kFarads * 600.0 * std::exp2 (2.5 * size_ * triangle (sweep_.at()))), kLit * 0.5, kOpen); }
    void frame (double& l, double& r) noexcept override
    {
        const double g = 1.0 / cell_.next (steady());
        sweep_.advance();
        const double dry = dry_.next(), wet = wet_.next();
        const double in = 0.5 * (l + r);
        const double phased = over_.process (in, [&] (double x) noexcept
        {
            // Feedback around four stages, solved without delay; its bass is cut a little.
            double slope = 1.0, offset = 0.0;
            for (auto& s : stage_) { const double k = s.slope (g); offset = k * offset + s.offset (g); slope *= k; }
            const double first = 6.0 * soft ((x + loop_ * (offset - last_)) / (1.0 - loop_ * slope) / 6.0);
            double y = first;
            for (auto& s : stage_) y = s.run (y, g);
            last_ = bass_.low (y);
            return dry * x + wet * y;
        });
        const double direct = side_.process (in, [] (double x) noexcept { return x; }); // same resampling as the phased sound

        // Centre: the phaser on both sides, the panner has nothing to move. Off centre the
        // phaser output starts on one side and the direct sound on the other, and both swap.
        const double place = place_.next (picked (output)) - 1.0, apart = std::abs (place);
        const double where = (place < 0.0 ? -1.0 : 1.0) * (1.0 - swing_ + swing_ * sine (pan_.at (0.25))); // -1 left, 1 right
        const double angle = 0.25 * kPi * (1.0 + where);
        pan_.advance();
        const double a = std::cos (angle), b = std::sin (angle), level = level_.next();
        l = level * (phased * (1.0 + apart * (a - 1.0)) + apart * b * direct);
        r = level * (phased * (1.0 + apart * (b - 1.0)) + apart * a * direct);
    }

    dsp::Oversampler over_, side_;
    std::array<AllPass, 4> stage_;
    Photocell cell_;
    dsp::OnePole bass_;
    Phase sweep_, pan_;
    Lag place_;
    Ramp dry_, wet_, level_;
    double loop_ = 0.0, size_ = 0.8, swing_ = 1.0, last_ = 0.0;
};
} // namespace

void addSwingPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.swing-phaser";
    i.name = "Swing Door Phaser";
    i.reference = "Ibanez FP-777 Flying Pan";
    i.method = Method::behavioural;
    i.note = "Follows the published controls and routing: four photocell stages with feedback, then a panner with its own speed. "
             "No readable schematic was found, so speeds, sweep range, photocell reaction and the equal-power pan law are our choice. Left and right are summed ahead of the phaser. "
             "In Centre the panner rests; in Left and Right the phased and the direct sound change sides.";
    i.params = {
        hertz ("speed", "Phase Speed", 0.05f, 8.0f, 0.6f, 0.265f, true),
        percent ("feedback", "Feedback", 30.0f, 95.0f),
        hertz ("panspeed", "Pan Speed", 0.1f, 8.0f, 1.2f, 0.302f, true),
        choice ("output", "Phase Select", { "Left", "Centre", "Right" }, 1),
        percent ("depth", "Depth", 80.0f),
        percent ("mix", "Mix", 50.0f),
        percent ("pandepth", "Pan Depth", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<SwingPhaser> (r, i);
}
} // namespace mr::modulation
