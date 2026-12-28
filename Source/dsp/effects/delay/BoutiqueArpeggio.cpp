// Arpeggio Bucket. A companded chain of buckets whose clock is played by a sequencer: base time,
// interval 1, interval 2 above that, and back. What is in the chain when the clock steps comes
// out at the new clock, so the pitch of the repeats steps until the chain has been filled again.
//   in + regen > lift > compressor > low-pass > chain > low-pass > expander > fall > resonant low-pass > out, regen
#include "BoutiqueBits.h"
#include "Bucket.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class ArpeggioBucket : public EchoBlock
{
public:
    enum Param { time, int1, int2, feedback, glide, mix, tone, len0, len1, len2, slow, hold, note, level };
    static constexpr int kStages = 16384;          // four chips in a row
    static constexpr double kPeak = 1.277;         // of the resonant low-pass
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : loopTail (0.004 * timeMs (time, note), 1.12 * share (feedback)); }

private:
    void setup() override
    {
        const double fs = sampleRate();
        press_.prepare (fs, 0.6e-6); open_.prepare (fs, 0.6e-6);
        chain_.prepare (fs, kStages); chain_.setChip (kStages, 1.7, 1.1e-4);
        lift_.highShelf (fs, 2200.0, kButterworth, 5.0); fall_.highShelf (fs, 2200.0, kButterworth, -5.0); thin_.set (fs, 45.0);
        base_.prepare (fs, 60.0); fb_.prepare (fs, 15.0); balance_.prepare (fs);
        corner_.prepare (fs / kFilterStep, 60.0); lid_.prepare (fs / kFilterStep, 20.0);
    }
    void clear() noexcept override
    {
        press_.clear(); open_.clear(); chain_.clear();
        for (auto* f : { &in_, &out_, &low_ }) f->reset();
        lift_.reset(); fall_.reset(); thin_.reset();
        back_ = pitch_ = goal_ = 0.0; step_ = 0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note);
        base_.to (seconds, now);
        fb_.to ((on (hold) ? 1.5 : 1.12 * share (feedback)) / kPeak, now);
        balance_.set (share (mix), value (level), now);
        corner_.to (std::log (std::clamp (1500.0 / seconds, 2300.0, 7000.0)), now); // the filters stand still while the clock steps
        lid_.to (std::log (value (tone)), now);
        tune();
        interval_ = { 0.0, std::round (value (int1)), std::round (value (int2)) };
        constexpr double beats[3] { 1.0, 0.75, 0.5 };
        length_ = { beats[choice (len0)], beats[choice (len1)], beats[choice (len2)] };
        slow_ = on (slow) ? 2.0 : 1.0;
        ease_ = 1.0 - std::exp (-1000.0 / (5.0 * std::pow (300.0, share (glide)) * sampleRate()));
        pulse_ = seconds * sampleRate();
        if (now) left_ = pulse_ * length_[0] * slow_;
        aim();
    }
    void tune() noexcept
    {
        const double fs = sampleRate(), f = std::exp (corner_.value()) / 0.9;
        in_.set (fs, f, 0.54119610); out_.set (fs, f, 1.30656296); low_.set (fs, std::exp (lid_.value()), 1.15);
        lag_ = 0.60 / f;
    }
    void aim() noexcept { goal_ = ((step_ >= 1 ? interval_[1] : 0.0) + (step_ == 2 ? interval_[2] : 0.0)) / 12.0; }
    void sequence() noexcept
    {
        if ((left_ -= 1.0) > 0.0) return;
        do step_ = (step_ + 1) % 3; while (step_ != 0 && interval_[(size_t) step_] == 0.0); // an interval of nothing is left out
        left_ += std::max (64.0, pulse_ * length_[(size_t) step_] * slow_);
        aim();
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double top = 12.0 * sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if ((corner_.moving() || lid_.moving()) && --count_ <= 0) { count_ = kFilterStep; corner_.next(); lid_.next(); tune(); }
            sequence();
            pitch_ += ease_ * (goal_ - pitch_);
            const double clock = std::min (chain_.clockFor (base_.next() - lag_) * std::exp2 (pitch_), top), fb = fb_.next();
            balance_.next();
            const double x = lift_.process (0.5 * ((double) l[i] + r[i]) + fb * back_);
            const double pressed = press_.compress (x * kFullScaleVolts / 20.0e3);
            const double chained = chain_.process (in_.process (pressed).low, clock);
            const double opened = open_.expand (out_.process (chained).low, 20.0e3) / kFullScaleVolts;
            back_ = thin_.high (low_.process (fall_.process (opened)).low);
            const double dry = balance_.dry.value(), wet = balance_.wet.value() * back_;
            l[i] = (float) (dry * l[i] + wet); r[i] = (float) (dry * r[i] + wet);
        }
    }

    Compander press_, open_;
    Bucket chain_;
    dsp::Svf in_, out_, low_;
    dsp::Biquad lift_, fall_;
    dsp::OnePole thin_;
    Glide base_, fb_, corner_, lid_;
    Balance balance_;
    std::array<double, 3> interval_ {}, length_ { 1.0, 1.0, 1.0 };
    double left_ = 0.0, pulse_ = 24000.0, slow_ = 1.0, pitch_ = 0.0, goal_ = 0.0, ease_ = 1.0, back_ = 0.0, lag_ = 0.0;
    int step_ = 0, count_ = 0;
};
} // namespace

void addArpeggioBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.arpeggio"; i.name = "Arpeggio Bucket";
    i.reference = "Chase Bliss Thermae";
    i.note = "A bucket-brigade echo whose clock steps from the base time through two intervals and back, so that the repeats play a small tune; the second interval counts from the first. "
             "Our own design after the published controls and behaviour.";
    const std::vector<std::string> beats { "1/4", "1/8D", "1/8" };
    i.params = {
        timeParam ("time", "Time", 60.0, 1000.0, 360.0), semitoneParam ("int1", "Interval 1", -12.0, 12.0, 7.0), semitoneParam ("int2", "Interval 2", -12.0, 12.0, 5.0),
        percentParam ("feedback", "Regen", 50.0), percentParam ("glide", "Glide", 12.0), mixParam (55.0), hertzParam ("tone", "Low-Pass", 300.0, 12000.0, 5200.0, 0.4),
        choiceParam ("len0", "Base Length", beats, 0), choiceParam ("len1", "Length 1", beats, 0), choiceParam ("len2", "Length 2", beats, 0),
        switchParam ("slow", "Slow Down", false), switchParam ("hold", "Runaway", false), noteParam(), levelParam(),
    };
    addBlock<ArpeggioBucket> (r, i);
}
} // namespace mr::delay
