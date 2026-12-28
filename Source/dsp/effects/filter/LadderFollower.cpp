// Transistor-ladder low-pass moved by an envelope follower.
#include "FilterBlock.h"
#include "LadderCircuit.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
class LadderFollower : public FilterBlock
{
public:
    enum Param { amount, mix, drive, cutoff, resonance, poles, speed, level };
    explicit LadderFollower (const EffectInfo& i) : FilterBlock (i, kOver) {}
    // Beyond about 7 it sings by itself: five seconds stand for "without end". Below, the
    // slowest pair of poles falls by e in 1 / (w (1 - (loop / 4) ^ 1/4)).
    double tailSeconds() const noexcept override
    {
        const double k = loopOf (target (resonance)), w = 2.0 * kPi * TransistorLadder::poleHertz (ladderTailAmps (voltsOf (target (cutoff))));
        return k > 3.9 ? 5.0 : std::min (5.0, 0.3 + 6.9078 / (w * (1.0 - std::sqrt (std::sqrt (0.25 * k)))));
    }

protected:
    static double loopOf (double knob) noexcept  { return 4.0 * resonanceAmps (knob / 10.0) / resonanceAmps (0.7); }  // sings from 7 on
    static double voltsOf (double knob) noexcept { return -0.098 + 0.178 * knob / 10.0; }                              // of the cutoff pot at the exponential source
    static constexpr int kOver = 4;

    void start() override
    {
        for (auto& s : side_)
        {
            s.over.setFactor (kOver);
            s.coupling.set (rate() * kOver, 1.0 / (2.0 * kPi * 1.01e6 * 10.0e-9));  // 10 nF into 10 k and 1 M
            s.hiss.set (rate() * kOver, 1.0 / (2.0 * kPi * 10.0e3 * 470.0e-12));    // 10 k into 470 pF
            s.entry.set (rate() * kOver, 1.0 / (2.0 * kPi * 48.0e3 * 0.22e-6));     // 0.22 uF into the ladder's divider
            s.follower.prepare (rate() * kOver);
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.over.reset(); s.coupling.reset(); s.hiss.reset(); s.entry.reset(); s.ladder.reset(); s.follower.reset(); s.dust = dsp::Noise (0x4D21u); s.g = 0.0; }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)) * kOutput, 0.0 }; }

    void control() noexcept override
    {
        for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
        to_[gain] = 1.0 + 50.0e3 * trackFraction (Track::audio, value (drive) / 10.0) / 1.5e3;
        to_[wet] = value (mix) / 10.0;
        to_[loop] = loopOf (value (resonance));
        const double goal = selected (poles) == 0 ? 1.0 : 0.0;                            // two-pole tap, crossed over
        to_[tap] = fresh() ? goal : to_[tap] + (1.0 - std::exp (-300.0 / tickRate())) * (goal - to_[tap]);
        // A full envelope of 8 V moves the cutoff by five octaves when Amount is at 10.
        to_[control_] = voltsOf (value (cutoff));
        to_[perVolt] = value (amount) / 10.0 * 5.0 * std::log (2.0) * kVt / HoldFollower::kHighest;
        if (fresh()) for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
        for (auto& s : side_) s.follower.setSmooth (selected (speed) == 1);
    }

    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        constexpr Rail supply {};
        const double toAngle = 1.0 / (8.0 * kVt * TransistorLadder::kFarads * rate() * kOver); // pi pole / fs for one ampere
        for (int i = 0; i < n; ++i)
        {
            const double t = (place() + i + 1) * (1.0 / kTick);
            double now[kCount];
            for (int k = 0; k < kCount; ++k) now[k] = from_[k] + (to_[k] - from_[k]) * t;
            const double amps = ladderTailAmps (now[control_] + now[perVolt] * s.follower.value());
            const double g = std::tan (std::min (amps * toAngle, 1.4)), step = (g - s.g) * (1.0 / kOver);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double x)
            {
                const double driven = supply (now[gain] * s.hiss.low (s.coupling.high (x)));
                s.follower.process (driven);
                s.g += step;
                // 47 k and 1 k; a microvolt of noise lets the loop start singing out of silence.
                const auto y = s.ladder.process (s.entry.high (driven) * (1.0 / 48.0) + 1.0e-6 * s.dust.next(), now[loop], s.g);
                const double filtered = 48.0 * (y.fourth + (y.second - y.fourth) * now[tap]);
                return driven + (filtered - driven) * now[wet];
            }) / kFullScaleVolts;
        }
    }

private:
    // The output amplifiers' gains are not on the drawing. Here Drive at 5, a gain of
    // six, leaves the dry signal as loud as it came in.
    static constexpr double kOutput = 1.0 / 6.0;

    enum { gain, wet, loop, tap, control_, perVolt, kCount };
    struct Side
    {
        dsp::Oversampler over;
        dsp::OnePole coupling, hiss, entry;
        TransistorLadder ladder;
        HoldFollower follower;
        dsp::Noise dust { 0x4D21u };
        double g = 0.0;
    };
    std::array<Side, 2> side_;
    double from_[kCount] {}, to_[kCount] {};
};
} // namespace

void addLadderFollower (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-ladder"; i.name = "Ladder Follower"; i.category = "Filter"; i.reference = "Moog Moogerfooger MF-101 Lowpass Filter";
    i.method = Method::circuit;
    i.note = "Drive stage, ladder with saturation in every stage, exponential source and envelope follower from the values of the drawing. "
             "The transistor arrays are reduced to their ladder equations. The resonance amplifier is linear and scaled to sing from 7 on; "
             "the envelope is scaled to a published sweep of five octaves; the output gain, which the drawing does not give, is ours. "
             "At line level Drive belongs near its start: further up the envelope is full all the time.";
    i.params = { knob ("amount", "Env Amount", 8.0f), knob ("mix", "Env Mix", 7.5f), knob ("drive", "Drive", 1.0f), knob ("cutoff", "Filter Cutoff", 4.0f), knob ("resonance", "Filter Resonance", 6.0f),
                 choice ("poles", "Filter Poles", { "2-Pole", "4-Pole" }, 0), choice ("speed", "Env Decay", { "Fast", "Smooth" }, 0), decibels ("level", "Level", -24.0f, 24.0f, 16.0f) };
    addBlock<LadderFollower> (r, i);
}
} // namespace mr::filter
