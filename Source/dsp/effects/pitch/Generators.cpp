// Blocks that sound by themselves or multiply: two drone generators, two ring
// modulators, the oscillator that listens to loudness, and the effect sounds.
#include "SynthBlock.h"

namespace mr::pitch
{
namespace
{
// Fades a drone in and out in exactly the time given, along a cosine.
class Fade
{
public:
    void snap (bool on) noexcept { at_ = on ? 1.0 : 0.0; }
    double next (bool on, double inMs, double outMs, double sampleRate) noexcept
    {
        at_ = on ? std::min (1.0, at_ + 1000.0 / (inMs * sampleRate)) : std::max (0.0, at_ - 1000.0 / (outMs * sampleRate));
        return smoothStep (at_);
    }
private:
    double at_ = 0.0;
};
} // namespace

// ---------------------------------------------------------------------------------------
namespace triad
{
enum Param : int
{
    pNote1, pNote2, pNote3, pLevel, pDry, pPlay, pShape1, pLevel1, pPan1, pGlide1, pShape2, pLevel2, pPan2,
    pGlide2, pShape3, pLevel3, pPan3, pGlide3, pAttack, pDecay, pReference, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.triad-drone";
    i.name = "Triad Drone";
    i.category = "Synth";
    i.reference = "Line 6 HX 3 Note Generator";
    i.method = Method::behavioural;
    i.note = "A tone generator with the control names of the original; ranges are ours. The original loads "
             "bypassed; the host should do the same.";
    i.params = {
        knob ("note1", "Note 1", Unit::none, 24.0f, 96.0f, 45.0f),
        knob ("note2", "Note 2", Unit::none, 24.0f, 96.0f, 52.0f),
        knob ("note3", "Note 3", Unit::none, 24.0f, 96.0f, 57.0f),
        knob ("level", "Level", Unit::decibel, -60.0f, 0.0f, -18.0f),
        knob ("dry", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        toggle ("play", "Play", true),
        knob ("shape1", "Osc 1 Shape", Unit::none, 0.0f, 10.0f, 2.0f),
        knob ("level1", "Osc 1 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan1", "Osc 1 Pan", Unit::percent, -100.0f, 100.0f, 0.0f),
        knob ("glide1", "Osc 1 Glide", Unit::milliseconds, 0.0f, 3000.0f, 0.0f, 0.3f),
        knob ("shape2", "Osc 2 Shape", Unit::none, 0.0f, 10.0f, 2.0f),
        knob ("level2", "Osc 2 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan2", "Osc 2 Pan", Unit::percent, -100.0f, 100.0f, -30.0f),
        knob ("glide2", "Osc 2 Glide", Unit::milliseconds, 0.0f, 3000.0f, 0.0f, 0.3f),
        knob ("shape3", "Osc 3 Shape", Unit::none, 0.0f, 10.0f, 2.0f),
        knob ("level3", "Osc 3 Level", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("pan3", "Osc 3 Pan", Unit::percent, -100.0f, 100.0f, 30.0f),
        knob ("glide3", "Osc 3 Glide", Unit::milliseconds, 0.0f, 3000.0f, 0.0f, 0.3f),
        knob ("attack", "Attack", Unit::milliseconds, 5.0f, 5000.0f, 50.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 5.0f, 5000.0f, 200.0f, 0.3f),
        knob ("reference", "Reference Pitch", Unit::hertz, 430.0f, 450.0f, 440.0f),
    };
    return i;
}

class TriadDrone : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        for (auto& o : osc_) { o.phase = {}; o.from = o.now = o.to; o.time = 1.0; o.shape.snap(); o.left.snap(); o.right.snap(); o.level.snap(); }
        level_.snap(); dry_.snap(); reference_.snap(); fade_.snap (isOn (pPlay));
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            double l = 0.0, r = 0.0;
            const double a4 = reference_.next();
            for (auto& o : osc_)
            {
                if (o.time < 1.0) { o.time = std::min (1.0, o.time + o.step); o.now = o.from + (o.to - o.from) * o.time; }
                const double hz = a4 * std::exp2 ((o.now - 69.0) / 12.0);
                const double y = o.level.next() * waves_->morph (hz, o.phase.next (hz, fs()), o.shape.next(), 0.5);
                l += o.left.next() * y; r += o.right.next() * y;
            }
            const double g = level_.next() * fade_.next (isOn (pPlay), value (pAttack), value (pDecay), fs()), d = dry_.next();
            b.left[i]  = (float) (d * b.left[i]  + g * l);
            b.right[i] = (float) (d * b.right[i] + g * r);
        }
    }
    double tailSeconds() const noexcept override { return isOn (pPlay) ? 60.0 : 0.001 * value (pDecay); }

private:
    struct Osc { Phase phase; Glide shape, left, right, level; double from = 45.0, now = 45.0, to = 45.0, time = 1.0, step = 1.0; };
    void setUp (int) override
    {
        waves_ = WaveTables::get (fs());
        for (auto& o : osc_) for (auto* g : { &o.shape, &o.left, &o.right, &o.level }) g->prepare (fs(), 10.0);
        for (auto* g : { &level_, &dry_, &reference_ }) g->prepare (fs(), 10.0);
    }
    void changed (int) noexcept override
    {
        constexpr int note[3] { pNote1, pNote2, pNote3 }, shape[3] { pShape1, pShape2, pShape3 }, loud[3] { pLevel1, pLevel2, pLevel3 }, pan[3] { pPan1, pPan2, pPan3 }, glide[3] { pGlide1, pGlide2, pGlide3 };
        for (int k = 0; k < 3; ++k)
        {
            Osc& o = osc_[(size_t) k];
            const double goal = whole (note[k]);
            if (goal != o.to) { o.from = o.now; o.to = goal; o.time = 0.0; o.step = 1000.0 / (std::max (3.0, value (glide[k])) * fs()); }
            const Pan p = Pan::at (share (pan[k]));
            o.shape.set (value (shape[k]) / 10.0); o.left.set (p.left); o.right.set (p.right); o.level.set (share (loud[k]));
        }
        level_.set (gain (pLevel)); dry_.set (share (pDry)); reference_.set (value (pReference));
    }

    std::shared_ptr<const WaveTables> waves_;
    std::array<Osc, 3> osc_;
    Glide level_, dry_, reference_;
    Fade fade_;
};
} // namespace triad

// ---------------------------------------------------------------------------------------
namespace quad
{
enum Param : int
{
    pFreq1, pFreq2, pFreq3, pFreq4, pLevel, pDry, pShape1, pLevel1, pPan1, pShape2, pLevel2, pPan2, pShape3,
    pLevel3, pPan3, pShape4, pLevel4, pPan4, pAttack, pDecay, pDrift, pPlay, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.quad-drone";
    i.name = "Quad Drone";
    i.category = "Synth";
    i.reference = "Line 6 HX 4 OSC Generator";
    i.method = Method::behavioural;
    i.note = "Control names follow the original; ranges, shapes and drift are ours.";
    i.params = {
        knob ("freq1", "Osc 1 Freq", Unit::hertz, 8.0f, 8000.0f, 55.0f, 0.3f),
        knob ("freq2", "Osc 2 Freq", Unit::hertz, 8.0f, 8000.0f, 55.3f, 0.3f),
        knob ("freq3", "Osc 3 Freq", Unit::hertz, 8.0f, 8000.0f, 82.4f, 0.3f),
        knob ("freq4", "Osc 4 Freq", Unit::hertz, 8.0f, 8000.0f, 110.4f, 0.3f),
        knob ("level", "Level", Unit::decibel, -60.0f, 0.0f, -18.0f),
        knob ("dry", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("shape1", "Osc 1 Shape", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("level1", "Osc 1 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan1", "Osc 1 Pan", Unit::percent, -100.0f, 100.0f, -60.0f),
        knob ("shape2", "Osc 2 Shape", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("level2", "Osc 2 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan2", "Osc 2 Pan", Unit::percent, -100.0f, 100.0f, 60.0f),
        knob ("shape3", "Osc 3 Shape", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("level3", "Osc 3 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan3", "Osc 3 Pan", Unit::percent, -100.0f, 100.0f, -20.0f),
        knob ("shape4", "Osc 4 Shape", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("level4", "Osc 4 Level", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("pan4", "Osc 4 Pan", Unit::percent, -100.0f, 100.0f, 20.0f),
        knob ("attack", "Attack", Unit::milliseconds, 5.0f, 5000.0f, 50.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 5.0f, 5000.0f, 200.0f, 0.3f),
        knob ("drift", "Drift", Unit::percent, 0.0f, 100.0f, 0.0f),
        toggle ("play", "Play", true),
    };
    return i;
}

class QuadDrone : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        for (auto& o : osc_) { o.phase = {}; o.drift.reset(); for (auto* g : { &o.pitch, &o.shape, &o.left, &o.right, &o.level }) g->snap(); }
        level_.snap(); dry_.snap(); loose_.snap(); fade_.snap (isOn (pPlay));
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            double l = 0.0, r = 0.0;
            const double loose = loose_.next();
            for (auto& o : osc_)
            {
                // Each on its own path, up to a quarter tone away at the end of the knob.
                const double hz = std::exp2 (o.pitch.next() + loose * o.drift.next() / 24.0);
                const double y = o.level.next() * waves_->morph (hz, o.phase.next (hz, fs()), o.shape.next(), 0.5);
                l += o.left.next() * y; r += o.right.next() * y;
            }
            const double g = level_.next() * fade_.next (isOn (pPlay), value (pAttack), value (pDecay), fs()), d = dry_.next();
            b.left[i]  = (float) (d * b.left[i]  + g * l);
            b.right[i] = (float) (d * b.right[i] + g * r);
        }
    }
    double tailSeconds() const noexcept override { return isOn (pPlay) ? 60.0 : 0.001 * value (pDecay); }

private:
    struct Osc { explicit Osc (uint32_t seed) noexcept : drift (seed) {} Phase phase; Drift drift; Glide pitch, shape, left, right, level; };
    void setUp (int) override
    {
        waves_ = WaveTables::get (fs());
        double rate = 0.11;
        for (auto& o : osc_) { o.drift.prepare (fs(), rate); rate *= 1.31; for (auto* g : { &o.pitch, &o.shape, &o.left, &o.right, &o.level }) g->prepare (fs(), 10.0); }
        for (auto* g : { &level_, &dry_, &loose_ }) g->prepare (fs(), 10.0);
    }
    void changed (int) noexcept override
    {
        constexpr int freq[4] { pFreq1, pFreq2, pFreq3, pFreq4 }, shape[4] { pShape1, pShape2, pShape3, pShape4 }, loud[4] { pLevel1, pLevel2, pLevel3, pLevel4 }, pan[4] { pPan1, pPan2, pPan3, pPan4 };
        for (int k = 0; k < 4; ++k)
        {
            Osc& o = osc_[(size_t) k];
            const Pan p = Pan::at (share (pan[k]));
            o.pitch.set (std::log2 (value (freq[k]))); o.shape.set (value (shape[k]) / 10.0); o.left.set (p.left); o.right.set (p.right); o.level.set (share (loud[k]));
        }
        level_.set (gain (pLevel)); dry_.set (share (pDry)); loose_.set (share (pDrift));
    }

    std::shared_ptr<const WaveTables> waves_;
    std::array<Osc, 4> osc_ { Osc (0xD201u), Osc (0xD202u), Osc (0xD203u), Osc (0xD204u) };
    Glide level_, dry_, loose_;
    Fade fade_;
};
} // namespace quad

// ---------------------------------------------------------------------------------------
namespace fixedring
{
enum Param : int
{
    pWave, pMix, pLevel, pTune, pSustain, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.fixed-ring";
    i.name = "Fixed Ring";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Saturn 5 Ring Mod";
    i.method = Method::behavioural;
    i.note = "Constant carrier per setting and its musical limit are published. The eight carriers are our own.";
    i.params = {
        pick ("wave", "Wave", { "A2 sine", "E3 sine", "A3 sine", "E4 sine", "A2 square", "D3 square", "G3 square", "C4 square" }, 6),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 6.5f),
        knob ("tune", "Tune", Unit::semitones, -7.0f, 7.0f, 0.0f),
        knob ("sustain", "Sustain", Unit::percent, 0.0f, 100.0f, 70.0f),
    };
    return i;
}

struct Carrier { int midi; bool square; };
constexpr Carrier kCarriers[8] { { 45, false }, { 52, false }, { 57, false }, { 64, false }, { 45, true }, { 50, true }, { 55, true }, { 60, true } };

class FixedRing : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override { phase_ = {}; envelope_.reset(); over_.reset(); mix_.snap(); level_.snap(); pitch_.snap(); hold_.snap(); square_.snap(); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            // Quiet notes are lifted towards -20 dBFS; at full Sustain by two thirds of the way.
            const double e = envelope_.process (std::abs (x)) * 1.5707963;
            const double lift = std::pow (std::clamp (0.1 / std::max (e, 1.0e-4), 0.25, 30.0), 0.67 * hold_.next());
            const double hz = std::exp2 (pitch_.next()), fast = 2.0 * fs(), square = square_.next();
            const double y = over_.process (x * lift, [&] (double v)
            {
                const double p = phase_.next (hz, fast);
                double w = square < 1.0 ? (1.0 - square) * std::sin (2.0 * kPi * p) : 0.0;
                if (square > 0.0) w += square * 0.8 * (waves_->rounded (hz, p) - waves_->rounded (hz, p + 0.5));
                return v * w;
            });
            const double m = mix_.next(), g = level_.next();
            b.left[i]  = (float) (g * ((1.0 - m) * b.left[i]  + m * y));
            b.right[i] = (float) (g * ((1.0 - m) * b.right[i] + m * y));
        }
    }

private:
    void setUp (int) override
    {
        waves_ = WaveTables::get (fs());
        envelope_.prepare (fs()); envelope_.set (8.0, 120.0);
        over_.setFactor (2);
        for (auto* g : { &mix_, &level_, &pitch_, &hold_ }) g->prepare (fs(), 6.0);
        square_.prepare (fs(), 12.0);
    }
    void changed (int) noexcept override
    {
        mix_.set (share (pMix)); level_.set (gain (pLevel)); hold_.set (share (pSustain));
        square_.set (kCarriers[whole (pWave)].square ? 1.0 : 0.0);
        pitch_.set (std::log2 (440.0) + (kCarriers[whole (pWave)].midi - 69 + value (pTune)) / 12.0);
    }

    std::shared_ptr<const WaveTables> waves_;
    Phase phase_;
    dsp::Envelope envelope_;
    dsp::Oversampler over_;
    Glide mix_, level_, pitch_, hold_, square_;
};
} // namespace fixedring

// ---------------------------------------------------------------------------------------
namespace clang
{
enum Param : int
{
    pOctave, pPitch, pMix, pFmAmount, pShape, pLevel, pDuty, pLowCut, pHighCut, pFmShape, pFmDuty, pFmOctave,
    pFmPitch, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.tuned-clang";
    i.name = "Tuned Clang";
    i.category = "Synth";
    i.reference = "Line 6 HX Pitch Ring Mod";
    i.method = Method::behavioural;
    i.note = "Control names follow the original; ranges, the tuning reference and the way the two sides differ are "
             "ours.";
    i.params = {
        knob ("octave", "Octave", Unit::none, -4.0f, 4.0f, 0.0f),
        knob ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("fmAmount", "FM Amount", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("shape", "Shape", Unit::none, 0.0f, 10.0f, 2.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 3.0f),
        knob ("duty", "Duty Cycle", Unit::percent, 5.0f, 95.0f, 50.0f),
        knob ("lowCut", "Low Cut", Unit::hertz, 20.0f, 1000.0f, 20.0f, 0.3f),
        knob ("highCut", "High Cut", Unit::hertz, 500.0f, 20000.0f, 16000.0f, 0.3f),
        knob ("fmShape", "FM Shape", Unit::none, 0.0f, 10.0f, 0.0f),
        knob ("fmDuty", "FM Duty", Unit::percent, 5.0f, 95.0f, 50.0f),
        knob ("fmOctave", "FM Octave", Unit::none, -6.0f, 4.0f, 0.0f),
        knob ("fmPitch", "FM Pitch", Unit::semitones, -12.0f, 12.0f, 7.0f),
    };
    return i;
}

class TunedClang : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        carrier_ = other_ = {};
        for (auto& o : over_) o.reset();
        for (auto& f : low_) f.reset();
        for (auto* g : { &mix_, &level_, &pitch_, &bend_, &index_, &shape_, &duty_, &bendShape_, &bendDuty_, &floor_ }) g->snap();
        for (auto& f : high_) f.reset();
        cut();
    }
    void process (Block& b) noexcept override
    {
        const double fast = 4.0 * fs();
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double hz = std::exp2 (pitch_.next()), by = std::exp2 (bend_.next()), index = index_.next();
            const double shape = shape_.next(), duty = duty_.next(), shape2 = bendShape_.next(), duty2 = bendDuty_.next();
            // The carrier is calculated once for both sides: the left sees it as it is, the
            // right a quarter of a period later.
            double now[4], late[4];
            const double highest = hz + index * by;            // one table for the whole swing, so none comes and goes
            for (int k = 0; k < 4; ++k)
            {
                const double q = other_.next (by, fast);
                const double f = index > 0.0 ? hz + index * by * waves_->morph (by, q, shape2, duty2) : hz;
                const double p = carrier_.next (f, fast);
                now[k] = waves_->morph (highest, p, shape, duty); late[k] = waves_->morph (highest, p - 0.25, shape, duty);
            }
            const double m = mix_.next(), g = level_.next();
            if (floor_.value() != floor_.target()) { floor_.next(); cut(); }
            float* side[2] { b.left + i, b.right + i };
            for (int c = 0; c < 2; ++c)
            {
                const size_t n = (size_t) c;
                const double* w = c == 0 ? now : late;
                int k = 0;
                const double x = *side[c];
                double y = over_[n].process (x, [&] (double v) { return v * w[k++]; });
                y = high_[n].process (low_[n].process (y).high);
                *side[c] = (float) (g * ((1.0 - m) * x + m * y));
            }
        }
    }

private:
    void setUp (int) override
    {
        waves_ = WaveTables::get (fs());
        for (auto& o : over_) o.setFactor (4);
        for (auto* g : { &mix_, &level_, &pitch_, &bend_, &index_, &shape_, &duty_, &bendShape_, &bendDuty_, &floor_ }) g->prepare (fs(), g == &bend_ ? 30.0 : 6.0);
        for (auto& f : high_) f.prepare (fs(), 20000.0);
    }
    void cut() noexcept { for (auto& f : low_) f.set (fs(), std::exp2 (floor_.value()), 0.7071); }
    void changed (int) noexcept override
    {
        mix_.set (share (pMix)); level_.set (gain (pLevel));
        pitch_.set (std::log2 (220.0) + whole (pOctave) + value (pPitch) / 12.0);
        bend_.set (std::log2 (220.0) + whole (pFmOctave) + value (pFmPitch) / 12.0);
        index_.set (0.8 * value (pFmAmount)); shape_.set (value (pShape) / 10.0); duty_.set (share (pDuty));
        bendShape_.set (value (pFmShape) / 10.0); bendDuty_.set (share (pFmDuty));
        floor_.set (std::log2 (value (pLowCut)));
        for (auto& f : high_) f.set (value (pHighCut));
    }

    std::shared_ptr<const WaveTables> waves_;
    Phase carrier_, other_;
    std::array<dsp::Oversampler, 2> over_;
    std::array<dsp::Svf, 2> low_;
    std::array<ToneCut, 2> high_;
    Glide mix_, level_, pitch_, bend_, index_, shape_, duty_, bendShape_, bendDuty_, floor_;
};
} // namespace clang

// ---------------------------------------------------------------------------------------
namespace nerve
{
enum Param : int
{
    pFrequency, pQ, pSpeed, pDepth, pMix, pSens, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.nerve";
    i.name = "Nerve Synth";
    i.category = "Synth";
    i.reference = "Line 6 M-series Octisynth";
    i.method = Method::behavioural;
    i.note = "Parts and controls follow the maker's guide (ring modulator, voltage-controlled oscillator and "
             "vibrato, sensitive to playing level). Amounts are ours.";
    i.params = {
        knob ("frequency", "Frequency", Unit::hertz, 80.0f, 4000.0f, 500.0f, 0.3f),
        knob ("q", "Q", Unit::none, 0.5f, 12.0f, 4.0f, 0.3f),
        knob ("speed", "Speed", Unit::hertz, 0.1f, 10.0f, 4.0f, 0.3f, true),
        knob ("depth", "Depth", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("sens", "Sensitivity", Unit::decibel, -20.0f, 20.0f, 0.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

class NerveSynth : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        power_ = calm_ = 0.0; phase_ = {}; sway_.reset(); line_.reset(); over_.reset();
        for (auto& f : bands_) f.reset();
        for (auto* g : { &mix_, &level_, &base_, &q_, &swing_, &lift_ }) g->snap();
        height_ = 0.0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            // Loudness over two time constants of 14 ms: the pitch of the string leaves
            // almost no trace in it.
            power_ += slow_ * (x * x - power_); calm_ += slow_ * (power_ - calm_);
            const double loud = std::sqrt (2.0 * calm_), db = dsp::gainToDb (loud) + lift_.next();
            // An octave for every 11 dB, from 60 Hz at -60 dBFS on.
            const double goal = std::clamp ((db + 60.0) / 11.0, 0.0, 6.2);
            height_ += slow_ * (goal - height_);
            const double hz = 60.0 * std::exp2 (height_);

            const double y = over_.process (x, [&] (double v)
            {
                const double w = std::sin (2.0 * kPi * phase_.next (hz, 2.0 * fs()));
                return 1.6 * v * w + 0.35 * loud * w;
            });
            // Two peaks that climb half as fast as the oscillator.
            const double f = std::exp2 (base_.next() + 0.5 * (height_ - 3.0)), q = q_.next();
            bands_[0].set (fs(), f, q); bands_[1].set (fs(), 2.7 * f, q);
            const double colour = (bands_[0].process (y).band + 0.7 * bands_[1].process (y).band) / std::sqrt (q);
            const double sum = 0.45 * y + 1.5 * colour;

            // Vibrato on the sum: a delay that swings.
            line_.push (sum);
            sway_.advance (value (pSpeed), fs());
            const double v = line_.read (0.0045 * fs() + swing_.next() * sway_.sine());

            const double m = mix_.next(), g = level_.next();
            b.left[i]  = (float) (g * ((1.0 - m) * b.left[i]  + m * v));
            b.right[i] = (float) (g * ((1.0 - m) * b.right[i] + m * v));
        }
        showVoiceDelay (0.0045 * fs());
        pitchNow_.store ((float) (60.0 * std::exp2 (height_)), std::memory_order_relaxed);
    }
    double tailSeconds() const noexcept override { return 0.15; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? PitchBlock::readoutName (0) : "Oscillator"; } // Hz
    float readout (int i) const noexcept override { return i == 0 ? PitchBlock::readout (0) : pitchNow_.load (std::memory_order_relaxed); }

private:
    void setUp (int) override
    {
        slow_ = 1.0 - std::exp (-1.0 / (0.014 * fs()));
        line_.prepare ((int) (0.01 * fs())); over_.setFactor (2);
        for (auto* g : { &mix_, &level_, &base_, &q_, &lift_ }) g->prepare (fs(), 8.0);
        swing_.prepare (fs(), 40.0);
    }
    void changed (int) noexcept override
    {
        mix_.set (share (pMix)); level_.set (gain (pLevel)); base_.set (std::log2 (value (pFrequency)));
        q_.set (value (pQ)); lift_.set (value (pSens));
        // Up to 50 cents either way whatever the speed, as long as the delay reaches.
        swing_.set (std::min (0.0293 / (2.0 * kPi * value (pSpeed)), 0.004) * fs() * share (pDepth));
    }

    std::array<dsp::Svf, 2> bands_;
    dsp::DelayLine line_;
    dsp::Oversampler over_;
    Phase phase_;
    Sway sway_;
    Glide mix_, level_, base_, q_, swing_, lift_;
    std::atomic<float> pitchNow_ { 60.0f };
    double power_ = 0.0, calm_ = 0.0, slow_ = 0.0, height_ = 0.0;
};
} // namespace nerve

// ---------------------------------------------------------------------------------------
namespace noises
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pRange, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.lab-noises";
    i.name = "Lab Noises";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Synth FX";
    i.method = Method::behavioural;
    i.note = "Published only as special-effect sounds that are not meant to be musical, with eight settings, "
             "low-pass and decay. The eight settings themselves are our own.";
    i.params = {
        pick ("wave", "Wave", { "Falling zap", "Rising zap", "Siren", "Random steps", "Bubbles", "Falling object", "Metal ring", "Wind" }, 0),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 6000.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 10.0f, 3000.0f, 800.0f, 0.3f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("range", "Range", Unit::percent, 0.0f, 100.0f, 60.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class LabNoises : public SynthBlock
{
public:
    explicit LabNoises (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) {}
    // A program runs to its end, whatever the string does.
    double tailSeconds() const noexcept override { return 0.1 + 0.001 * value (pDecay); }
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); }
    void resetVoice() noexcept override
    {
        a_ = b_ = {}; filter_.reset(); body_.reset(); cut_.snap(); random_ = dsp::Noise (0x1ABu);
        time_ = 1.0; loud_ = 0.0; root_ = 220.0; held_ = 0.0; slot_ = -1; ready_ = 0.0;
    }
    void tune() noexcept override { cut_.set (std::log2 (value (pFilter))); setRelease (12.0); }
    Sides voice() noexcept override
    {
        if (note_.started())
        {
            time_ = 0.0; slot_ = -1; ready_ = 0.0;
            root_ = note_.hertz(); loud_ = std::max (0.6 * note_.strength(), note_.level());
        }
        double y = 0.0;
        if (time_ < 1.0)
        {
            const double u = time_, range = share (pRange), seconds = 0.001 * value (pDecay);
            time_ += 1000.0 / (value (pDecay) * fs());
            y = program (whole (pWave), u, range, seconds);
            // No click at either end.
            ready_ = std::min (1.0, ready_ + 1.0 / (0.002 * fs()));
            y *= loud_ * ready_ * std::min (1.0, (1.0 - u) * seconds / 0.006);
        }
        filter_.set (fs(), std::exp2 (cut_.next()), 0.7071);
        y = filter_.process (y).low;
        return { y, y };
    }
    // One sample of a program at the place u, 0 to 1.
    double program (int which, double u, double range, double seconds) noexcept
    {
        const auto pair = [&] (double hz, double other) { return waves_->falling (hz, a_.next (hz, fs())) + waves_->pulse (hz * other, b_.next (hz * other, fs()), 0.5); };
        const auto fresh = [&] (int count) { const int s = (int) (u * count); if (s == slot_) return false; slot_ = s; return true; };
        switch (which)
        {
            case 0: return 0.6 * pair (root_ * std::exp2 (4.0 * range * (1.0 - u) * (1.0 - u)), 1.005);                         // falling zap
            case 1: return 0.6 * pair (std::min (root_ * std::exp2 (4.0 * range * u * u), 9000.0), 1.005);                       // rising zap
            case 2: return 0.6 * pair (2.0 * root_ * std::exp2 (range * std::sin (2.0 * kPi * u * std::max (2.0, std::round (3.0 * seconds)))), 1.01) * (1.0 - 0.6 * u); // siren
            case 3:                                                                                                              // random steps
                if (fresh (12)) held_ = 2.5 * range * random_.next();
                return 0.65 * pair (root_ * std::exp2 (1.0 + held_), 2.0) * (1.0 - 0.7 * u);
            case 4:                                                                                                              // bubbles
            {
                const int count = std::max (4, (int) (12.0 * seconds));
                if (fresh (count)) held_ = random_.next();
                const double w = u * count - slot_, hz = root_ * std::exp2 (1.5 + range * held_ + 1.6 * range * w);
                return 1.4 * std::sin (2.0 * kPi * a_.next (hz, fs())) * std::exp (-5.0 * w) * std::min (1.0, 25.0 * w) * std::min (1.0, 12.0 * (1.0 - w));
            }
            case 5:                                                                                                              // falling object
            {
                const double whistle = root_ * std::exp2 (2.0 + 3.0 * range * (1.0 - u) - 2.0 * range * u * u) * (1.0 + 0.012 * std::sin (2.0 * kPi * 6.5 * u * seconds));
                return (1.1 * std::sin (2.0 * kPi * a_.next (whistle, fs())) + 0.3 * std::sin (2.0 * kPi * b_.next (2.0 * whistle, fs()))) * (0.35 + 0.65 * u);
            }
            case 6:                                                                                                              // metal ring
            {
                const double f = root_ * (1.0 + range), g = f * 2.756;
                const double p = std::sin (2.0 * kPi * a_.next (f, fs())), q = std::sin (2.0 * kPi * b_.next (g, fs()));
                return (1.5 * p * q + 0.45 * q + 0.35 * p) * std::exp (-4.5 * u);
            }
            default:                                                                                                             // wind
            {
                const double gust = std::sin (2.0 * kPi * u) + 0.6 * std::sin (2.0 * kPi * 2.7 * u + 1.0);
                body_.set (fs(), std::min (2.0 * root_ * std::exp2 (1.1 * range * gust), 8000.0), 6.0);
                return 1.6 * body_.process (random_.next()).band * std::sin (kPi * u);
            }
        }
    }
    Phase a_, b_;
    dsp::Svf filter_, body_;
    dsp::Noise random_;
    Glide cut_;
    double time_ = 1.0, loud_ = 0.0, root_ = 220.0, held_ = 0.0, ready_ = 0.0;
    int slot_ = -1;
};
} // namespace noises

void addGenerators (Registry& r)
{
    addBlock<triad::TriadDrone> (r, triad::info());
    addBlock<quad::QuadDrone> (r, quad::info());
    addBlock<fixedring::FixedRing> (r, fixedring::info());
    addBlock<clang::TunedClang> (r, clang::info());
    addBlock<nerve::NerveSynth> (r, nerve::info());
    addBlock<noises::LabNoises> (r, noises::info());
}
} // namespace mr::pitch
