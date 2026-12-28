// One oscillator for two gain cells: together a tremolo, against each other a pan.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class SeesawTremPan : public ModEffect
{
public:
    enum Param { speed, depth, mode, level, duty, edge, spread, notes };
    explicit SeesawTremPan (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.0; }

private:
    void build() override { turn_.prepare (fs()); }
    void clear() noexcept override
    {
        turn_.reset();
        for (size_t s = 0; s < 2; ++s) control_[s].snap (steer ((int) s));
    }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 20.0));
        size_ = value (depth) / 100.0; duty_ = value (duty) / 100.0; offset_ = value (spread) / 360.0;
        // 1 to 40 ms, about 6 ms in the middle.
        for (auto& c : control_) c.rise (fs(), 0.001 * std::pow (40.0, value (edge) / 100.0));
        to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    // Control voltage of a cell, 0 closed to 1 open. The square is on for the first `duty`
    // of the turn; the triangle rises during that share, so far from the middle it is a sawtooth.
    double steer (int side) const noexcept
    {
        const bool pan = picked (mode) >= 2, square = (picked (mode) & 1) != 0;
        const double p = turn_.at (side == 1 ? offset_ : 0.0);
        const double wave = square ? (p < duty_ ? 1.0 : -1.0) : 1.0 - 2.0 * std::abs (2.0 * bend (wrap (p + 0.5 * duty_), duty_) - 1.0);
        return 0.5 + 0.5 * (pan && side == 1 ? -wave : wave);
    }
    void frame (double& l, double& r) noexcept override
    {
        const double level = level_.next();
        l *= level * (1.0 - size_ * (1.0 - control_[0].next (steer (0))));
        r *= level * (1.0 - size_ * (1.0 - control_[1].next (steer (1))));
        turn_.advance();
    }

    Phase turn_;
    std::array<Edge, 2> control_;
    Ramp level_;
    double size_ = 0.7, duty_ = 0.5, offset_ = 0.0;
};
} // namespace

void addSeesawTremPan (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.trem-pan";
    i.name = "Seesaw Trem-Pan";
    i.reference = "Boss PN-2";
    i.method = Method::behavioural;
    i.note = "Follows the published modes and period range: 14 s down to 0.13 s. No schematic could be read, so the gain law is a choice: linear, and in Pan both cells work against each other with a constant sum. "
             "Rounded edges are a choice as well. Duty turns the triangle into a sawtooth, since sources disagree about the slow wave. Level, Duty, Edge, Spread and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.07f, 7.7f, 2.5f, 0.284f, true),
        percent ("depth", "Depth", 70.0f),
        choice ("mode", "Mode", { "Tremolo triangle", "Tremolo square", "Pan triangle", "Pan square" }, 0),
        decibels ("level", "Level", -12.0f, 12.0f, 1.0f),
        percentRange ("duty", "Duty", 10.0f, 90.0f, 50.0f),
        percent ("edge", "Edge", 50.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<SeesawTremPan> (r, i);
}
} // namespace mr::modulation
