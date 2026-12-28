// Volume and place moved by one oscillator.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

class StudioTremolo : public ModEffect
{
public:
    enum Param { speed, depth, wave, mode, rise, trigger, mix, level, notes };
    explicit StudioTremolo (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    void build() override { turn_.prepare (fs()); wave_.prepare (fs()); fade_.prepare (fs()); panning_.seconds (fs(), 0.010); }
    void clear() noexcept override { turn_.reset(); wave_.reset(); fade_.reset (picked (trigger) == 1); panning_.snap (picked (mode)); }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.1, 20.0);
        turn_.setHz (hz);
        wave_.set (value (wave) / 100.0, hz);
        fade_.set (value (rise));
        to (size_, value (depth) / 100.0); to (wet_, value (mix) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double size = size_.next() * fade_.next (picked (trigger) == 1), v = wave_.next (turn_.at());
        turn_.advance();
        const double pan = panning_.next (picked (mode)), together = 1.0 - size * (0.5 - 0.5 * v);
        const Place place (size * v);
        const double wet = wet_.next(), level = level_.next();
        l *= level * (1.0 + wet * (together + pan * (place.left - together) - 1.0));
        r *= level * (1.0 + wet * (together + pan * (place.right - together) - 1.0));
    }

    Phase turn_;
    Steepener wave_;
    FadeIn fade_;
    Lag panning_;
    Ramp size_, wet_, level_;
};

} // namespace

void addStudioTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.studio-tremolo";
    i.name = "Studio Tremolo";
    i.method = Method::behavioural;
    i.note = "Follows the published control lists of two digital units, which give no curves: the volume moves in a straight line with the wave, Waveform cuts the triangle off until its edges take 3 ms, and Pan keeps the sum of both powers constant. "
             "Rise Time is the time to 90 % depth after Trigger goes on. Level and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.1f, 20.0f, 5.0f, 0.255f, true),
        percent ("depth", "Depth", 70.0f),
        percent ("wave", "Waveform", 30.0f),
        choice ("mode", "Mode", { "Tremolo", "Pan" }, 0),
        dial ("rise", "Rise Time", Unit::seconds, 0.0f, 5.0f, 0.0f, 1.0f, true),
        toggle ("trigger", "Trigger", true),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 1.0f),
        note(),
    };
    addBlock<StudioTremolo> (r, i);
}

} // namespace mr::modulation
