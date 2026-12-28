// A panner whose oscillator listens to the playing, and that moves the sound past a head
// instead of only turning one side down.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

class TouchPanner : public ModEffect
{
public:
    enum Param { speed, depth, shape, sense, mix, level, notes };
    explicit TouchPanner (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    void build() override
    {
        turn_.prepare (fs()); wave_.prepare (fs()); loud_.prepare (fs()); loud_.set (8.0, 250.0);
        round_.seconds (fs(), 0.015);
        for (auto& e : ear_) { e.line.prepare ((int) (kLate * fs()) + 8); e.shade.prepare (fs(), 1500.0); e.late.seconds (fs(), 0.004); }
    }
    void clear() noexcept override { turn_.reset(); wave_.reset(); loud_.reset(); round_.snap (picked (shape) == 1); for (auto& e : ear_) e.reset(); }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.05, 15.0);
        turn_.setHz (hz);
        wave_.set (picked (shape) == 2 ? 1.0 : 0.0, hz);
        to (size_, value (depth) / 100.0); to (wet_, value (mix) / 100.0); to (level_, dsp::dbToGain (value (level)));
        reach_ = 2.5 * value (sense) / 100.0;
    }
    // A sweep that speeds up and slows down cannot stay with the bar as well.
    void beforeBlock (int n) noexcept override { if (picked (sense) == 0) followSong (turn_, notes, n); else turn_.release(); }
    void frame (double& l, double& r) noexcept override
    {
        // From nothing at -46 dBFS to two and a half octaves of speed at full scale.
        const double e = loud_.process (std::max (std::abs (l), std::abs (r)) / kFullScaleVolts);
        const double heard = std::clamp (1.0 + std::log10 (e + 1.0e-9) * (20.0 / 46.0), 0.0, 1.0);
        const double p = turn_.at(), edged = wave_.next (p);
        const Place place (size_.next() * (edged + round_.next (picked (shape) == 1) * (sine (p) - edged)));
        turn_.advance (reach_ == 0.0 ? 1.0 : std::exp2 (reach_ * heard));
        const double wet = wet_.next(), level = level_.next();
        l = level * ear_[0].hear (l, 1.0 + wet * (place.left - 1.0), wet * std::max (0.0, 1.0 - place.left), kLate * fs());
        r = level * ear_[1].hear (r, 1.0 + wet * (place.right - 1.0), wet * std::max (0.0, 1.0 - place.right), kLate * fs());
    }

    // The side the sound has turned away from: quieter, and as at a head also later by up to
    // half a millisecond and darker above 1.5 kHz. In front, or towards it, nothing is done.
    static constexpr double kLate = 0.5e-3;
    struct Ear
    {
        void reset() noexcept { line.reset(); late.snap (0.0); age = 0; }
        double hear (double x, double gain, double away, double farthest) noexcept
        {
            line.push (x);
            // What has not been played yet cannot be late.
            const double y = line.readLinear (std::min (late.next (farthest * std::min (1.0, away)), (double) age));
            if (age == 0) shade.snap (y);
            const double low = shade.next (y);
            if (age < (1 << 20)) ++age;
            return gain * (y + std::min (0.85, 1.1 * away) * (low - y));
        }
        dsp::DelayLine line;
        Lag shade, late;
        int age = 0;
    };
    std::array<Ear, 2> ear_;
    Phase turn_;
    Steepener wave_;
    Lag round_;
    dsp::Envelope loud_;
    Ramp size_, wet_, level_;
    double reach_ = 0.0;
};
} // namespace

void addTouchPanner (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.follow-panner";
    i.name = "Touch Panner";
    i.method = Method::behavioural;
    i.note = "Follows the published behaviour of a legacy model: louder playing speeds the panner up, or slows it down with the sensitivity below zero. "
             "At full sensitivity the speed changes by 2.5 octaves between -46 dBFS and full scale; that law, the 8 and 250 ms of the detector and the constant-power pan are our choice. The side that is left hears the sound later and darker, as an ear on the far side of the head does. "
             "Note sets the speed, but the sweep keeps to the bar only at sensitivity zero. Level and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.05f, 15.0f, 2.0f, 0.238f, true),
        percent ("depth", "Depth", 100.0f),
        choice ("shape", "Shape", { "Triangle", "Sine", "Square" }, 1),
        dial ("sense", "Volume Sensitivity", Unit::percent, -100.0f, 100.0f, 50.0f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<TouchPanner> (r, i);
}
} // namespace mr::modulation
