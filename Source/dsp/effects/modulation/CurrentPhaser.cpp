// Four stages in which a transconductor replaces the variable resistor: their
// corner is proportional to one control current.
#include "PhaserVoices.h"

namespace mr::modulation
{
namespace networks
{
ColourSwitch currentInput (Net& n)
{
    n.input ("in");            n.R ("in", "a", 100.0e3);
    n.input ("last");          n.R ("last", "d", 3.3e3);   n.R ("d", "0", 4.7e3);
    n.R ("d", "f", 27.0e3);    n.C ("f", "g", 100.0e-9);
    n.R ("g", "a", 270.0e3);
    ColourSwitch s;
    s.through = n.variable ("g", "a", 1.0e9); // on: the feedback reaches the input directly
    s.ground  = n.variable ("g", "0", 1.0);   // off: it ends at ground, and the 270k with it
    n.C ("a", "b", 6.8e-9);    n.R ("b", "0", 470.0e3);
    n.output ("b");
    return s;
}
} // namespace networks

namespace
{
class CurrentPhaser : public MonoPedal<CurrentVoice, CurrentControl>
{
public:
    enum Param { speed, colour, mix, level, spread, notes };
    using MonoPedal::MonoPedal;

private:
    void build() override { MonoPedal::build(); turn_.prepare (fs()); for (auto& s : smooth_) s.prepare (fs(), 40.0); }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); for (size_t s = 0; s < 2; ++s) smooth_[s].snap (steer (turn_.at ((double) s * offset_))); }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, 0.05 * std::pow (160.0, value (speed) / 10.0), 0.05, 20.0));
        on_ = picked (colour) == 1;
        for (auto& v : voice_) { v.input.set (v.colour.through, on_ ? 1.0 : 1.0e9); v.input.set (v.colour.ground, on_ ? 1.0e9 : 1.0); }
        low_ = std::log (on_ ? 160.0 : 100.0); high_ = std::log (on_ ? 2200.0 : 3000.0);
        const Blend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet);
        to (in_, 1.0); to (out_, dsp::dbToGain (value (level)));
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double steer (double p) const noexcept { return low_ + (high_ - low_) * 0.5 * (1.0 + triangle (p)); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s) bias_[s] = CurrentStage::currentFor (std::exp (smooth_[s].next (steer (turn_.at ((double) s * offset_)))));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    CurrentControl control (int s) noexcept override { return { bias_[(size_t) s], dryNow_, wetNow_, on_ }; }

    Phase turn_;
    std::array<Lag, 2> smooth_;
    std::array<double, 2> bias_ {};
    Ramp dry_, wet_;
    double dryNow_ = 1.0, wetNow_ = 1.0, offset_ = 0.0, low_ = 4.6, high_ = 8.0;
    bool on_ = false;
};
} // namespace

void addCurrentPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.current-phaser";
    i.name = "Current Phaser";
    i.reference = "Electro-Harmonix Small Stone (issue J)";
    i.method = Method::circuit;
    i.note = "Input amplifier, transconductance stages with their soft limit, output node and colour feedback follow the issue J schematic. "
             "Sweep and speed limits are not published: 0.05 to 8 Hz, stage corners from 100 Hz to 3 kHz, and 160 Hz to 2.2 kHz with Color on, are our choice. Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 4.0f),
        choice ("color", "Color", { "Off", "On" }, 1),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<CurrentPhaser> (r, i);
}
} // namespace mr::modulation
