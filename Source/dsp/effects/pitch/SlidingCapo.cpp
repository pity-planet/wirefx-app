// Another tuning for the whole instrument: the strings move, the body and the pickups stay.
#include "BlockTools.h"

namespace mr::pitch
{
namespace capo
{
enum Param : int
{
    pInterval, pTracking, pAutoEq, pLevel, pMix, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.capo";
    i.name = "Sliding Capo";
    i.category = "Pitch";
    i.reference = "Line 6 HX Poly Capo";
    i.method = Method::behavioural;
    i.note = "A transposer for the whole instrument that leaves its body where it was: Auto EQ leads nine bands of "
             "the moved sound back to those of the played one. The method and the interval range are ours; the downward half matches a published octave of tuning down.";
    i.params = {
        knob ("interval", "Interval", Unit::semitones, -12.0f, 12.0f, -5.0f),
        pick ("tracking", "Tracking", { "X Fast", "Fast", "Stable", "X Stable" }, 2),
        knob ("autoEq", "Auto EQ", Unit::none, 0.0f, 10.0f, 8.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
    };
    return i;
}

// What makes a transposed guitar sound small or large is that its body and its pickups are
// transposed with it. Nine bands of the output are compared with the same bands of the
// input as it was then, and led back to them: the strings move, the wood stays.
class BodyKeeper
{
public:
    static constexpr size_t kBands = 9;
    void prepare (double sampleRate) noexcept
    {
        for (size_t i = 0; i < kBands; ++i)
        {
            const double hz = 95.0 * std::exp2 (0.72 * (double) i);
            for (auto& f : in_) f[i].set (sampleRate, hz, 1.6);
            for (auto& f : out_) f[i].set (sampleRate, hz, 1.6);
        }
        calm_ = 1.0 - std::exp (-1.0 / (0.05 * sampleRate)); lean_ = 1.0 - std::exp (-1.0 / (0.03 * sampleRate));
        amount_.prepare (sampleRate, 15.0);
        reset();
    }
    void reset() noexcept
    {
        for (auto* side : { &in_, &out_ }) for (auto& bank : *side) for (auto& f : bank) f.reset();
        was_.fill (0.0); is_.fill (0.0); gain_.fill (0.0); goal_.fill (0.0); amount_.snap(); turn_ = 0;
    }
    void setAmount (double share) noexcept { amount_.set (share); }
    // `was` is the input, brought to the delay of the output.
    void process (double wasLeft, double wasRight, double& left, double& right) noexcept
    {
        const double share = amount_.next();
        double add[2] { 0.0, 0.0 };
        const double was[2] { wasLeft, wasRight }, is[2] { left, right };
        const bool look = ++turn_ >= 16;
        if (look) turn_ = 0;
        for (size_t i = 0; i < kBands; ++i)
        {
            double a = 0.0, b = 0.0;
            for (size_t c = 0; c < 2; ++c)
            {
                const double x = in_[c][i].process (was[c]).band / 1.6, y = out_[c][i].process (is[c]).band / 1.6;
                a += x * x; b += y * y;
                add[c] += gain_[i] * y;
            }
            was_[i] += calm_ * (a - was_[i]); is_[i] += calm_ * (b - is_[i]);
            // By 12 dB at most, and by less where there is next to nothing.
            if (look) goal_[i] = std::clamp (std::pow ((was_[i] + 1.0e-9) / (is_[i] + 1.0e-9), 0.5 * share), 0.25, 4.0) - 1.0;
            gain_[i] += lean_ * (goal_[i] - gain_[i]);
        }
        if (share <= 0.0) return;
        left += add[0]; right += add[1];
    }
private:
    std::array<std::array<dsp::Svf, kBands>, 2> in_, out_;
    std::array<double, kBands> was_ {}, is_ {}, gain_ {}, goal_ {};
    Glide amount_;
    double calm_ = 0.001, lean_ = 0.001;
    int turn_ = 0;
};

class SlidingCapo : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        from_ = now_ = whole (pInterval); time_ = 1.0;
        shifter_.setSpeed (ratioOf (now_)); shifter_.reset(); body_.reset();
        for (auto& d : dry_) d.reset();
        mix_.snap(); level_.snap(); last_ = now_;
    }
    void process (Block& b) noexcept override
    {
        const bool stereo = ChordPath::differs (b);
        const double goal = whole (pInterval), step = 1.0 / (0.030 * fs());
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (time_ < 1.0) { time_ = std::min (1.0, time_ + step); now_ = time_ >= 1.0 ? goal : dsp::lerp (from_, goal, smoothStep (time_)); }
            if (now_ != last_) { last_ = now_; shifter_.setSpeed (ratioOf (now_)); }
            double l = b.left[i], r = b.right[i];
            dry_[0].push (l); dry_[1].push (r);
            shifter_.process (l, r, stereo);
            // Everything keeps to the delay of the shifter, and is silent with it while that changes.
            const double here = shifter_.presence(), a = here * dry_[0].tap (shifter_.delay()), c = stereo ? here * dry_[1].tap (shifter_.delay()) : a;
            if (! stereo) r = l;
            body_.process (a, c, l, r);
            const double m = mix_.next(), g = level_.next();
            b.left[i] = (float) (g * (m < 1.0 ? dsp::lerp (a, l, m) : l)); b.right[i] = (float) (g * (m < 1.0 ? dsp::lerp (c, r, m) : r));
        }
        showVoiceDelay (shifter_.latency());
    }
    int latencySamples() const noexcept override { return shifter_.latency(); }
    double tailSeconds() const noexcept override { return shifter_.latency() / fs() + 0.01; }

private:
    void setUp (int) override
    {
        shifter_.prepare (fs(), true); body_.prepare (fs());
        for (auto& d : dry_) d.prepare (8192 * (int) std::ceil (fs() / 48000.0));
        mix_.prepare (fs(), 15.0); level_.prepare (fs(), 15.0);
    }
    void changed (int index) noexcept override
    {
        switch (index)
        {
            case pInterval: from_ = now_; time_ = 0.0; break;
            case pTracking: shifter_.setTracking ((PolyShifter::Tracking) whole (pTracking)); break;
            case pAutoEq:   body_.setAmount (0.1 * value (pAutoEq)); break;
            case pMix:      mix_.set (share (pMix)); break;
            case pLevel:    level_.set (gain (pLevel)); break;
            default: break;
        }
    }

    PolyShifter shifter_;
    std::array<dsp::DelayLine, 2> dry_;
    BodyKeeper body_;
    Glide mix_, level_;
    double from_ = 0.0, now_ = 0.0, time_ = 1.0, last_ = 0.0;
};
} // namespace capo

void addSlidingCapo (Registry& r) { addBlock<capo::SlidingCapo> (r, capo::info()); }
} // namespace mr::pitch
