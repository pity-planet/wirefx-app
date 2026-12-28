// Two-pole filters moved by the pick or by an oscillator. Both share the filter and the
// structure of the levels; only what moves them differs. Controls are published, all
// frequencies and times are our own.
#include "FilterBlock.h"
#include "MotionDsp.h"

namespace mr::filter
{
namespace
{
class SweepVoice : public FilterBlock
{
public:
    explicit SweepVoice (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.02 + ringSeconds (std::max (lowest(), kLowest), sharpness (tuned())); }

protected:
    static constexpr double kLowest = 25.0;                              // Hz; no centre goes below
    static double sharpness (double resonance) noexcept { return threePointLog (0.7, 4.0, 14.0, resonance / 100.0); }
    virtual double lowest() const noexcept = 0;                          // centre from which it rings longest, Hz
    virtual double tuned() const noexcept = 0;                           // the Resonance control
    // The peak of the band-pass stays where it is at every Q. The other two ring louder
    // with more Q, so their pass bands step back by its root.
    static constexpr double kPeak = 4.4;
    struct Side { SweptFilter filter, lows; };

    void start() override { for (auto& s : side_) { s.filter.prepare (rate()); s.lows.prepare (rate()); } }
    void clear() noexcept override { for (auto& s : side_) { s.filter.reset(); s.lows.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }

    // hz of the centre, resonance from 0 to 100, type as in the list, and how much of the
    // band below 100 Hz goes past the filter.
    void place (double hz, double resonance, int type, double kept) noexcept
    {
        outputs_.choose (type, tickRate(), fresh());
        kept_ = kept;
        const double q = sharpness (resonance), pass = kPeak * std::pow (std::max (q, 1.0), -0.5);
        const Shape s { std::clamp (hz, kLowest, 14000.0), q, pass * outputs_.low.value, kPeak * outputs_.band.value, pass * outputs_.high.value, 0.0 };
        for (auto& side : side_)
        {
            side.filter.aim (s, fresh() ? 0 : kTick);
            if (fresh()) side.lows.aim ({ 100.0, 0.7071, 1.0, 0.0, 0.0, 0.0 }, 0);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        if (kept_ == 0.0) { for (int i = 0; i < n; ++i) out[i] = s.filter.process (in[i]); return; }
        for (int i = 0; i < n; ++i)
        {
            const double low = kept_ * s.lows.process (in[i]);
            out[i] = low + s.filter.process (in[i] - low);
        }
    }

private:
    std::array<Side, 2> side_;
    Outputs outputs_;
    double kept_ = 0.0;
};

// --- Touch Sweep ----------------------------------------------------------------------
class TouchSweep : public SweepVoice
{
public:
    enum Param { sens, frequency, resonance, decay, type, polarity, effect, direct, range };
    explicit TouchSweep (const EffectInfo& i) : SweepVoice (i) {}

protected:
    static constexpr double kFull = 0.354;      // a peak of -9 dBFS sweeps all the way
    static double restHz (double t, double wide) noexcept { return blendLog (blendLog (150.0, 3000.0, t), blendLog (70.0, 1500.0, t), wide); }
    double lowest() const noexcept override { return restHz (target (frequency) / 100.0, selected (range) == 1 ? 1.0 : 0.0) * (selected (polarity) == 1 ? 1.0 : std::exp2 (-3.0 * target (sens) / 100.0)); }
    double tuned() const noexcept override  { return target (resonance); }
    void start() override { SweepVoice::start(); pick_.prepare (rate()); }
    void clear() noexcept override { SweepVoice::clear(); pick_.reset(); }
    Blend blend() const noexcept override { return { value (effect) / 100.0, value (direct) / 100.0 }; }
    void listen (const double* l, const double* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) pick_.process (std::max (std::abs (l[i]), std::abs (r[i])));
    }
    void control() noexcept override
    {
        pick_.set (3.0, blendLog (40.0, 1200.0, value (decay) / 100.0));
        const bool low = selected (range) == 1;
        const double wide = bass_.toward (low ? 1.0 : 0.0, 5.0, tickRate(), fresh());
        const double turn = way_.toward (selected (polarity) == 1 ? 1.0 : -1.0, 5.0, tickRate(), fresh());
        // The sweep is counted in octaves: 3 of them for a full peak with Sens at 100.
        constexpr Rail full { 1.0, 0.2 };
        const double octaves = 3.0 * value (sens) / 100.0 * full (pick_.value() / kFull) * turn;
        place (restHz (value (frequency) / 100.0, wide) * std::exp2 (octaves), value (resonance), low ? std::min (selected (type), 1) : selected (type), wide);
    }

private:
    PickDetector pick_;
    Ease bass_, way_;
};

// --- Cycle Sweep ------------------------------------------------------------------------
class CycleSweep : public SweepVoice
{
public:
    enum Param { rateHz, depth, frequency, resonance, type, wave, effect, direct };
    explicit CycleSweep (const EffectInfo& i) : SweepVoice (i) { glide (rateHz, 0.0); }

protected:
    double lowest() const noexcept override { return blendLog (150.0, 3000.0, target (frequency) / 100.0) * std::exp2 (-1.65 * target (depth) / 100.0); }
    double tuned() const noexcept override  { return target (resonance); }
    void clear() noexcept override { SweepVoice::clear(); lfo_.prepare (tickRate()); }
    Blend blend() const noexcept override { return { value (effect) / 100.0, value (direct) / 100.0 }; }
    void control() noexcept override
    {
        lfo_.setRate (value (rateHz));
        if (! fresh()) lfo_.advance();
        const double round = shape_.toward (selected (wave) == 1 ? 1.0 : 0.0, 10.0, tickRate(), fresh());
        lfo_.setShape (dsp::Lfo::Shape::triangle); const double straight = lfo_.at();
        lfo_.setShape (dsp::Lfo::Shape::sine);     const double swing = straight + (lfo_.at() - straight) * round;
        // 3.3 octaves from one end to the other, half of them on each side of the centre.
        place (blendLog (150.0, 3000.0, value (frequency) / 100.0) * std::exp2 (1.65 * value (depth) / 100.0 * swing), value (resonance), selected (type), 0.0);
    }

private:
    dsp::Lfo lfo_;
    Ease shape_;
};
} // namespace

void addTouchSweep (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-touch"; i.name = "Touch Sweep"; i.category = "Filter"; i.reference = "BOSS GX-100 / GT-1000 Touch Wah and Bass Touch Wah";
    i.method = Method::behavioural;
    i.note = "Controls, filter types and the way it reacts to the pick are published; the frequencies, the 3 octaves of sweep and the decay times are our own. "
             "Range Bass is the separate bass effect of the original: an octave lower, the band below 100 Hz stays dry, and HPF works as BPF because that effect has none.";
    i.params = { percent ("sens", "Sens", 50.0f), percent ("frequency", "Frequency", 35.0f), percent ("resonance", "Resonance", 50.0f), percent ("decay", "Decay", 40.0f), choice ("filter", "Filter", { "LPF", "BPF", "HPF" }, 1),
                 choice ("polarity", "Polarity", { "Down", "Up" }, 1), percent ("effect", "Effect Level", 80.0f), percent ("direct", "Direct Mix", 0.0f), choice ("range", "Range", { "Guitar", "Bass" }, 0) };
    addBlock<TouchSweep> (r, i);
}

void addCycleSweep (Registry& r)
{
    EffectInfo i;
    i.id = "filter.lfo-sweep"; i.name = "Cycle Sweep"; i.category = "Filter"; i.reference = "BOSS GX-100 / GT-1000 Auto Wah";
    i.method = Method::behavioural;
    i.note = "Controls, filter types and waveforms are published; the original counts its rate from 0 to 100, so the range in hertz is our own, like the frequencies and the 3.3 octaves of full depth.";
    i.params = { logDial ("rate", "Rate", Unit::hertz, 0.1f, 10.0f, 1.6f, true), percent ("depth", "Depth", 60.0f), percent ("frequency", "Frequency", 50.0f), percent ("resonance", "Resonance", 50.0f), choice ("filter", "Filter", { "LPF", "BPF", "HPF" }, 1),
                 choice ("wave", "Waveform", { "Triangle", "Sine" }, 0), percent ("effect", "Effect Level", 80.0f), percent ("direct", "Direct Mix", 0.0f) };
    addBlock<CycleSweep> (r, i);
}
} // namespace mr::filter
