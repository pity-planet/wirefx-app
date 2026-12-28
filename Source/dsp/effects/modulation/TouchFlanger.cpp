// A flanger whose delay is moved by an oscillator, by hand, or by how loud or how
// bright the playing is.
#include "Movement.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

class TouchFlanger : public ModEffect
{
public:
    enum Param { source, speed, depth, manual, recycle, mix, phasing, dynamics, tracking, detector, lag, decay, longest, level, notes };
    explicit TouchFlanger (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return rings_.load (std::memory_order_relaxed); }

private:
    static constexpr double kShortest = 0.26e-3; // seconds, published with the 6.4 ms of the other end
    static constexpr double kMost = 12.0e-3;
    static constexpr double kCeiling = 6.0;      // volts in the loop
    static constexpr int kHear = 8;              // samples between two looks at the detectors

    void build() override
    {
        for (auto& s : side_) { s.over.setFactor (factor()); s.line.prepare ((int) (kMost * rate()) + 8); }
        turn_.prepare (fs());
        place_.seconds (fs(), 0.0015); polarity_.seconds (fs(), 0.010); span_.seconds (fs(), 0.020); loop_.seconds (fs(), 0.010);
        hand_.prepare (fs());
        for (auto& e : envelope_) e.prepare (fs());
        envelope_[0].set (0.5, 25.0); envelope_[1].set (2.0, 30.0); envelope_[2].set (2.0, 30.0);
        split_.set (fs(), 1000.0);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.over.reset(); s.line.reset(); }
        for (auto& e : envelope_) e.reset();
        turn_.reset(); split_.reset();
        heard_ = 0.0; tick_ = 0;
        hand_.snap (wantedHand());
        place_.snap (goal()); polarity_.snap (wantedPolarity()); span_.snap (wantedSpan_); loop_.snap (wantedLoop_);
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.25, 4.0));
        size_ = 0.5 * value (depth) / 100.0;
        rest_ = value (manual) / 100.0; reach_ = value (dynamics) / 100.0;
        wantedLoop_ = 0.95 * value (recycle) / 100.0;
        quicker_ = 1.0 - std::exp (-kHear / (0.001 * value (lag) * fs()));
        slower_ = 1.0 - std::exp (-kHear / (0.001 * value (decay) * fs()));
        wantedSpan_ = std::log (0.001 * value (longest) / kShortest);
        rings_.store (0.3 + 0.001 * value (longest) * turnsToSilence (wantedLoop_), std::memory_order_relaxed);
        const EvenBlend b (value (mix));
        to (dry_, b.dry);
        to (wet_, b.wet * std::pow (1.0 - wantedLoop_ * wantedLoop_, 0.35));
        to (level_, dsp::dbToGain (value (level)));
    }
    // What moves the delay and which way, as one number.
    int wantedHand() const noexcept { return 2 * picked (source) + picked (tracking); }
    double wantedPolarity() const noexcept { return picked (phasing) == 1 ? -1.0 : 1.0; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }

    // How hard or how brightly it is being played, 0 to 1. The level counts from -50 to
    // -10 dBFS, the balance from 24 dB more below 1 kHz to 6 dB more above it.
    double look() const noexcept
    {
        const double loud = dsp::gainToDb (envelope_[0].value());
        if (picked (detector) == 0) return std::clamp ((loud + 50.0) / 40.0, 0.0, 1.0);
        if (loud < -60.0) return 0.0;
        return std::clamp ((dsp::gainToDb ((envelope_[2].value() + 1.0e-7) / (envelope_[1].value() + 1.0e-7)) + 24.0) / 30.0, 0.0, 1.0);
    }
    // 0 is the shortest delay, 1 the longest, even in octaves between them.
    double goal() const noexcept
    {
        const bool reversed = hand_.now() % 2 == 1;
        switch (hand_.now() / 2)
        {
            case 0:  return 0.5 + (reversed ? -size_ : size_) * triangle (turn_.at());
            case 1:  return reversed ? 1.0 - rest_ : rest_; // the reversal is there for the hand as well
            // The playing pushes the delay away from Manual, to the short end or to the long one.
            default: return reversed ? rest_ + (1.0 - rest_) * reach_ * heard_ : rest_ * (1.0 - reach_ * heard_);
        }
    }
    void frame (double& l, double& r) noexcept override
    {
        const double mid = 0.5 * (l + r) / kFullScaleVolts, low = split_.low (mid);
        envelope_[0].process (std::max (std::abs (l), std::abs (r)) / kFullScaleVolts);
        envelope_[1].process (std::abs (low)); envelope_[2].process (std::abs (mid - low));
        if (tick_ == 0) { const double x = look(); heard_ += (x > heard_ ? quicker_ : slower_) * (x - heard_); }
        if (++tick_ == kHear) tick_ = 0;

        // Another hand on the delay puts it somewhere else at once: meanwhile the wet sound is out.
        if (hand_.step (wantedHand())) place_.snap (goal());
        const double there = hand_.gain();
        const double delay = kShortest * std::exp (span_.next (wantedSpan_) * place_.next (goal())) * rate() - 1.0; // one sample passes between reading and writing
        turn_.advance();
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next() * polarity_.next (wantedPolarity()) * there, loop = loop_.next (wantedLoop_) * there;
        const auto run = [&] (Side& s, double x) noexcept
        {
            return s.over.process (x, [&] (double v) noexcept
            {
                const double y = s.line.read (delay);
                s.line.push (v + loop * kCeiling * soft (y / kCeiling));
                return dry * v + wet * y;
            });
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    struct Side { dsp::Oversampler over; dsp::DelayLine line; };
    std::array<Side, 2> side_;
    Phase turn_;
    std::array<dsp::Envelope, 3> envelope_;      // whole signal, below 1 kHz, above it
    dsp::OnePole split_;
    parts::Changeover hand_;
    Lag place_, polarity_, span_, loop_;
    Ramp dry_, wet_, level_;
    double size_ = 0.35, rest_ = 0.5, reach_ = 0.6, wantedLoop_ = 0.0, wantedSpan_ = 3.2, quicker_ = 1.0, slower_ = 1.0, heard_ = 0.0;
    std::atomic<double> rings_ { 2.0 };
    int tick_ = 0;
};
} // namespace

void addTouchFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.dynamic-flanger";
    i.name = "Touch Flanger";
    i.reference = "MicMix Dynaflanger 265 (one model table names it, another calls the model an original of its maker)";
    i.method = Method::behavioural;
    i.note = "Follows the published delay from 0.26 to 6.4 ms, the oscillator from 0.25 to 4 Hz and the control sources of the rack unit. "
             "Its filters, noise reduction and detector constants are not known and not imitated: the ranges of both detectors, the sweep even in octaves and Manual as the point the playing pushes away from are our choice. "
             "Lag and Decay are the times for 63 % of the way. As on the unit, one control source works at a time, and the reversal acts on all of them. A longer Max Delay, Level and Note are additions.";
    i.params = {
        choice ("source", "Control", { "Oscillator", "Manual", "Envelope" }, 2),
        hertz ("rate", "Rate", 0.25f, 4.0f, 0.5f, 0.431f, true),
        percent ("depth", "Depth", 70.0f),
        percent ("manual", "Manual", 50.0f),
        percent ("recycle", "Recycle", 30.0f),
        percent ("mix", "Mix", 50.0f),
        choice ("phasing", "Phasing", { "Positive", "Negative" }, 0),
        percent ("dynamics", "Dynamics", 60.0f),
        choice ("tracking", "Tracking", { "Normal", "Inverted" }, 0),
        choice ("detector", "Detector", { "Level", "Spectrum" }, 0),
        dial ("lag", "Lag", Unit::milliseconds, 1.0f, 500.0f, 40.0f, 0.22f),
        dial ("decay", "Decay", Unit::milliseconds, 20.0f, 2000.0f, 300.0f, 0.289f),
        dial ("maxdelay", "Max Delay", Unit::milliseconds, 1.0f, 12.0f, 6.4f, 1.0f, true),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<TouchFlanger> (r, i);
}
} // namespace mr::modulation
