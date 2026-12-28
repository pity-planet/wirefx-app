// Two phasers built from the same kind of stage: the plain four-stage one, and a
// unit with a two-stage and a four-stage voice and switchable regeneration.
#include "PhaserVoices.h"

namespace mr::modulation
{
namespace
{
// Gate sweep in volts above pinch-off, bias trimmed so that the channels just close
// at the bottom. The comparator swings 7 V, its divider leaves b of it on the timing
// capacitor, and 3.9M against 1M and the trimmer leave a fifth of that on the gates.
// On paper that is 0.36 V for the four stages and takes the upper hollow to 5.2 kHz. A unit
// with the same parts was measured with noise for the DAFx-14 conference: its hollow turns
// round at 3.3 kHz, which these channels reach with 0.225 V.
constexpr double kDividerFour = 150.0 / 620.0, kDividerTwo = 1.0 / 3.0;
constexpr double kGateFour = 0.225, kGateTwo = 7.0 * kDividerTwo * 1.0 / 4.9;
constexpr double kGateSmoothing = 1.0 / (2.0 * kPi * 47.0e-9 * 3.9e6 * 1.0e6 / 4.9e6); // 4.25 Hz: fast sweeps shrink

// Everything the two phasers have in common around the voices.
class Amber : public MonoPedal<AmberVoice, AmberControl>
{
public:
    using MonoPedal::MonoPedal;

protected:
    void build() override
    {
        MonoPedal::build();
        traceMixer (mixer_);
        for (auto& v : voice_) v.mixer = &mixer_;
        turn_.prepare (fs());
        for (auto& g : gate_) g.prepare (fs(), kGateSmoothing);
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); settleGates(); }
    void settleGates() noexcept { for (size_t s = 0; s < 2; ++s) gate_[s].snap (steer (turn_.at ((double) s * offset_))); }
    void unlink() noexcept override { MonoPedal::unlink(); gate_[1] = gate_[0]; }
    double steer (double p) const noexcept { return reach_ * std::max (0.0, 0.5 + 0.5 * depth_ * swing_ * relaxation (p, divider_)); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s) gateNow_[s] = gate_[s].next (steer (turn_.at ((double) s * offset_)));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    AmberControl control (int s) noexcept override { return { gateNow_[(size_t) s], dryNow_, wetNow_ }; }

    Curve mixer_;
    Phase turn_;
    std::array<Lag, 2> gate_;
    std::array<double, 2> gateNow_ {};
    Ramp dry_, wet_;
    double dryNow_ = 1.0, wetNow_ = 1.0, offset_ = 0.0, depth_ = 1.0, swing_ = 1.0, divider_ = kDividerFour, reach_ = kGateFour;
};

// The comparator of the four stages does not flip at once: 10n and 150k around it hold it for
// 15 ms, while the timing capacitor runs on: a fast sweep loses less than its smoothing takes.
// The end stop is 4.7k on paper, which alone would allow 14 Hz; the measured unit turns
// 4.7 times a second at most, as if it were 12k.
constexpr double kFarads = 15.0e-6, kFlip = 0.015, kRunsOn = 0.017;
double fourStageOhms (double knob) noexcept { return 12.0e3 + speedPot (500.0e3, knob / 10.0); }
double fourStageHz (double knob) noexcept { return 1.0 / (1.0 / relaxationHz (fourStageOhms (knob), kFarads, kDividerFour) + 2.0 * kFlip); }
double fourStageSwing (double hz) noexcept // against a slow sweep
{
    const double seconds = std::max (0.5 / hz - kFlip, 0.02) / std::log ((1.0 + kDividerFour) / (1.0 - kDividerFour)); // of the capacitor and its resistor
    return (1.0 - (1.0 - kDividerFour) * std::exp (-kRunsOn / seconds)) / kDividerFour;
}
double twoStageHz (double knob) noexcept  { return relaxationHz (7.5e3 + speedPot (500.0e3, knob / 10.0), 10.0e-6, kDividerTwo); }

class AmberPhaser : public Amber
{
public:
    enum Param { speed, depth, mix, level, spread, notes };
    using Amber::Amber;

private:
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, fourStageHz (value (speed)), 0.05, 20.0));
        swing_ = fourStageSwing (turn_.hz());
        depth_ = value (depth) / 100.0;
        offset_ = value (spread) / 360.0;
        const Blend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet);
        to (in_, 1.0); to (out_, dsp::dbToGain (value (level)));
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
};

class AmberTwinPhaser : public Amber
{
public:
    enum Param { speed, voice, script, level, mix, notes };
    using Amber::Amber;

private:
    void clear() noexcept override { choose(); Amber::clear(); fade_ = 1.0; }
    void dials() noexcept override
    {
        tune();
        const Blend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet);
        to (in_, 1.0); to (out_, value (level) / 6.0);
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void tune() noexcept
    {
        turn_.setHz (sweepHz (notes, two_ ? twoStageHz (value (speed)) : fourStageHz (value (speed)), 0.05, 20.0));
        swing_ = two_ ? 1.0 : fourStageSwing (turn_.hz());
    }
    void choose() noexcept
    {
        two_ = picked (voice) == 0;
        divider_ = two_ ? kDividerTwo : kDividerFour; reach_ = two_ ? kGateTwo : kGateFour;
        tune();
    }
    void frame (double& l, double& r) noexcept override
    {
        // The switch joins two unrelated circuits: change over in silence.
        const bool waiting = (picked (voice) == 0) != two_;
        fade_ = std::clamp (fade_ + (waiting ? -1.0 : 1.0) / (0.004 * fs()), 0.0, 1.0);
        if (waiting && fade_ == 0.0) { choose(); for (auto& v : voice_) v.reset(); settleGates(); }
        Amber::frame (l, r);
        l *= fade_; r *= fade_;
    }
    AmberControl control (int s) noexcept override
    {
        AmberControl c = Amber::control (s);
        c.two = two_; c.regeneration = picked (script) == 0;
        return c;
    }
    double fade_ = 1.0;
    bool two_ = false;
};
} // namespace

void addAmberPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.amber-phaser";
    i.name = "Amber Phaser";
    i.reference = "MXR Phase 90 (script logo)";
    i.method = Method::circuit;
    i.note = "Four all-pass stages with a square-law FET each, the one-transistor mixer and the relaxation oscillator with its smoothing are solved from component values. "
             "The top speed and the travel of the hollows are those published for a unit with the same parts: 4.7 turns a second, and up to 3.3 kHz for the upper one. "
             "Depth, Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 4.0f),
        percent ("depth", "Depth", 100.0f),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<AmberPhaser> (r, i);
}

void addAmberTwinPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.amber-twin-phaser";
    i.name = "Amber Twin Phaser";
    i.reference = "MXR Phase 95";
    i.method = Method::circuit;
    i.note = "Built from the published two-stage and four-stage circuits that this pedal combines; its own schematic was not found. "
             "Script Off adds the regeneration resistor of the later four-stage units, whose 24k are not confirmed; it has no effect on the two-stage voice. Mix, Level and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 4.0f),
        choice ("voice", "Voice", { "45", "90" }, 1),
        choice ("script", "Script", { "Off", "On" }, 0),
        knob ("level", "Level", 6.0f),
        percent ("mix", "Mix", 50.0f),
        note(),
    };
    addBlock<AmberTwinPhaser> (r, i);
}
} // namespace mr::modulation
