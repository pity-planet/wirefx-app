// Moves every partial by the same number of hertz: one sideband of a ring modulator,
// the other one cancelled with a copy of the signal a quarter of a cycle away.
#include "Movement.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

class FrequencyShift : public ModEffect
{
public:
    enum Param { freq, direction, mix, feedback, level };
    explicit FrequencyShift (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return rings_.load (std::memory_order_relaxed); }

private:
    void build() override { carrier_.prepare (fs()); down_.seconds (fs(), 0.003); downRight_.seconds (fs(), 0.003); }
    void clear() noexcept override
    {
        carrier_.reset();
        for (auto& s : side_) { s.pair.reset(); s.last = 0.0; }
        down_.snap (wantedDown (0)); downRight_.snap (wantedDown (1));
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    bool mayLink() const noexcept override { return picked (direction) != 2; }
    double wantedDown (int side) const noexcept { return picked (direction) == 1 || (picked (direction) == 2 && side == 1) ? 1.0 : 0.0; }
    void dials() noexcept override
    {
        carrier_.setHz (value (freq));
        const double loop = value (feedback) / 100.0;
        to (loop_, loop);
        rings_.store (0.3 + 0.016 * turnsToSilence (loop), std::memory_order_relaxed); // 16 ms round the chains, in the bass
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet * std::sqrt (1.0 - loop * loop)); to (level_, dsp::dbToGain (value (level)));
    }
    void frame (double& l, double& r) noexcept override
    {
        const double c = sine (carrier_.at (0.25)), s = sine (carrier_.at());
        carrier_.advance();
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next(), loop = loop_.next();
        const auto run = [&] (Side& side, double x, double down) noexcept
        {
            const Quadrature::Pair p = side.pair.process (x + loop * side.last);
            side.last = p.i * c - (1.0 - 2.0 * down) * p.q * s; // i + jq turned by the carrier, one way or the other
            return dry * x + wet * side.last;
        };
        const double a = down_.next (wantedDown (0)), b = downRight_.next (wantedDown (1));
        l = run (side_[0], l, a);
        r = linked() ? l : run (side_[1], r, b);
    }

    struct Side { Quadrature pair; double last = 0.0; };
    std::array<Side, 2> side_;
    Phase carrier_;
    Lag down_, downRight_;
    Ramp dry_, wet_, level_, loop_;
    std::atomic<double> rings_ { 1.4 };
};
} // namespace

void addFrequencyShift (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.frequency-shift";
    i.name = "Frequency Shift";
    i.method = Method::behavioural;
    i.note = "The shift is exact, and between 20 Hz and 20 Hz below half of a sample rate of 48 kHz the other sideband stays 70 dB down. The pair of all-pass chains that does it delays low notes by a few milliseconds more than high ones. "
             "Partials pushed below zero come back from there, as they do in the hardware. Feedback and Level are additions.";
    i.params = {
        hertz ("freq", "Frequency", 0.0f, 1000.0f, 55.0f, 0.3f, false),
        choice ("direction", "Direction", { "Up", "Down", "Stereo" }, 0),
        percent ("mix", "Mix", 60.0f),
        percent ("feedback", "Feedback", 35.0f, 90.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
    };
    addBlock<FrequencyShift> (r, i);
}
} // namespace mr::modulation
