// A low band and a high band that get louder in turns, each through a valve of its own whose
// bias the oscillator moves: while one opens the other closes, and a closing valve bends.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
// A valve that is held back by its grid: with a current that rises as ln (1 + e^v), the gain at
// rest is the share it is open, and what it adds to the signal grows as it closes. The gain is
// exact; the first two bends are taken from the series and end where the grid would conduct.
struct GridCell
{
    static constexpr double kMost = 1.6, kVolts = 1.5;
    static double bend (double x, double gain) noexcept
    {
        const double p = std::clamp (gain / kMost, 0.0, 1.0), u = std::clamp (x / kVolts, -1.6, 1.6), c = 0.5 * p * (1.0 - p);
        return kMost * kVolts * c * u * u * (1.0 + (1.0 - 2.0 * p) * u / 3.0);
    }
};

class CrossoverTremolo : public ModEffect
{
public:
    enum Param { speed, depth, bass, treble, wave, duty, mix, level, phase, notes };
    explicit CrossoverTremolo (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.08; }

private:
    void build() override { turn_.prepare (fs()); }
    void clear() noexcept override
    {
        turn_.reset();
        for (size_t s = 0; s < 2; ++s) { low_[s].reset(); high_[s].reset(); couple_[s].reset(); control_[s].snap (steer (s)); }
    }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 20.0));
        size_ = value (depth) / 100.0; duty_ = value (duty) / 100.0; offset_ = value (phase) / 360.0;
        // From a sine to nearly a square by driving the sine into a round limit.
        const double x = value (wave) / 100.0;
        drive_ = 0.01 + 20.0 * x * x; top_ = 1.0 / std::tanh (drive_);
        for (size_t s = 0; s < 2; ++s) { low_[s].set (fs(), value (bass)); high_[s].set (fs(), value (treble)); couple_[s].set (fs(), 25.0); control_[s].rise (fs(), 0.003); }
        const Fade f (value (mix));
        to (dry_, f.dry); to (wet_, f.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double steer (size_t side) const noexcept { return top_ * std::tanh (drive_ * sine (bend (turn_.at (side == 1 ? offset_ : 0.0), duty_))); }
    void frame (double& l, double& r) noexcept override
    {
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        const double w = steer (0);
        l = side (0, l, w, dry, wet);
        r = side (1, r, offset_ == 0.0 ? w : steer (1), dry, wet);
        turn_.advance();
    }
    double side (size_t s, double x, double wave, double dry, double wet) noexcept
    {
        // Gains of 1.41 times the cosine and the sine of one angle: a note at the crossover
        // keeps its level, and at rest or at Depth 0 both are one.
        const double angle = 0.25 * kPi * (1.0 - size_ * control_[s].next (wave));
        const double low = low_[s].low (x), high = high_[s].high (x), a = kRoot * std::cos (angle), b = kRoot * std::sin (angle);
        return dry * x + wet * (a * low + b * high + size_ * couple_[s].high (GridCell::bend (low, a) + GridCell::bend (high, b)));
    }

    static constexpr double kRoot = 1.41421356237309505;
    Phase turn_;
    std::array<dsp::OnePole, 2> low_, high_, couple_;
    std::array<Edge, 2> control_;
    Ramp dry_, wet_, level_;
    double size_ = 0.8, duty_ = 0.5, offset_ = 0.0, drive_ = 0.01, top_ = 100.0;
};
} // namespace

void addCrossoverTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.crossover-tremolo";
    i.name = "Crossover Tremolo";
    i.method = Method::behavioural;
    i.note = "Built from a published description: two bands with first-order filters and one gain cell each, moving in opposite phase. Ranges, wave shaping and the gain law are choices; "
             "the law keeps the power of a note at the crossover constant. Each cell bends like a valve that is being closed, more the further it is; with the two corners apart the middle steps back. Level, Stereo Phase and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.1f, 15.0f, 4.0f, 0.268f, true),
        percent ("depth", "Depth", 100.0f),
        hertz ("bass", "Bass Frequency", 100.0f, 3000.0f, 420.0f, 0.371f, false),
        hertz ("treble", "Treble Frequency", 100.0f, 3000.0f, 1300.0f, 0.371f, false),
        percent ("wave", "Wave Shape", 0.0f),
        percentRange ("duty", "Duty", 10.0f, 90.0f, 50.0f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 1.0f),
        degrees ("phase", "Stereo Phase", 0.0f),
        note(),
    };
    addBlock<CrossoverTremolo> (r, i);
}
} // namespace mr::modulation
