// The five small equalisers. None of the originals publishes a curve; frequencies,
// widths and ranges that the maker does print are named in the notes, the rest is ours.
#include "Sections.h"

namespace mr::filter::voicing
{
namespace
{
// Up to N sections in a row. They run at twice the usual rates, where the fitted sections
// follow their analogue models within 0.25 dB from 20 Hz to 20 kHz.
template <int N>
class SectionBlock : public FilterBlock
{
public:
    explicit SectionBlock (const EffectInfo& i) : FilterBlock (i) {}
    // Every section says how long it rings; the shapes are those of the knobs' targets.
    double tailSeconds() const noexcept override { return 0.03 + ringing(); }

protected:
    virtual double ringing() const noexcept = 0;
    virtual std::array<Shape, N> shapes() const noexcept = 0;
    virtual double levelDb() const noexcept = 0;

    void start() override
    {
        factor_ = rate() < 80000.0 ? 2 : 1;
        for (auto& s : side_) { for (auto& f : s.section) f.prepare (rate() * factor_); s.cuts.prepare (rate() * factor_); s.over.setFactor (factor_); }
    }
    void clear() noexcept override { for (auto& s : side_) { for (auto& f : s.section) f.reset(); s.cuts.reset(); s.over.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (levelDb()), 0.0 }; }
    void control() noexcept override
    {
        const int n = inner();
        if (! turning()) return;
        const auto all = shapes();
        for (size_t i = 0; i < (size_t) N; ++i)
        {
            const Shape f = fitted (all[i], rate() * factor_);
            for (auto& s : side_) s.section[i].aim (f, n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.over.process (in[i], [&s, this] (double x)
        {
            if (hasCuts()) x = s.cuts.process (x);
            for (auto& f : s.section) x = f.process (x);
            return x;
        });
    }
    virtual bool hasCuts() const noexcept { return false; }
    int inner() const noexcept { return fresh() ? 0 : kTick * factor_; }    // samples of the sections until the next tick

    struct Side { std::array<SweptFilter, N> section; Cuts cuts; dsp::Oversampler over; };
    std::array<Side, 2> side_;

private:
    int factor_ = 2;
};

// --- Three Knob Tone ------------------------------------------------------------------
class ThreeKnobTone final : public SectionBlock<3>
{
public:
    enum Param { bass, middle, treble, level, midFreq };
    using SectionBlock::SectionBlock;
protected:
    // 0 to 99 with the flat position at 50, plus and minus 15 dB.
    static double decibelsOf (double v) noexcept { return 15.0 * (v < 50.0 ? (v - 50.0) / 50.0 : (v - 50.0) / 49.0); }
    double turned (Param p) const noexcept { return decibelsOf (value (p)); }
    double ringing() const noexcept override { return std::max (bellSeconds (100.0, 0.7071, decibelsOf (target (bass))), bellSeconds (target (midFreq), 0.6, decibelsOf (target (middle)))); }
    std::array<Shape, 3> shapes() const noexcept override
    {
        return { lowShelf (100.0, 0.7071, turned (bass)), bell (value (midFreq), 0.6, turned (middle)), highShelf (3000.0, 0.7071, turned (treble)) };
    }
    double levelDb() const noexcept override { return turned (level); }
};

// --- Quick Three ------------------------------------------------------------------------
class QuickThree final : public SectionBlock<3>
{
public:
    enum Param { low, mid, midFreq, high, level };
    using SectionBlock::SectionBlock;
protected:
    double ringing() const noexcept override { return std::max (bellSeconds (150.0, 0.7071, target (low)), bellSeconds (target (midFreq), 0.8, target (mid))); }
    std::array<Shape, 3> shapes() const noexcept override
    {
        return { lowShelf (150.0, 0.7071, value (low)), bell (value (midFreq), 0.8, value (mid)), highShelf (2500.0, 0.7071, value (high)) };
    }
    double levelDb() const noexcept override { return value (level); }
};

// --- Twin Shelf -------------------------------------------------------------------------
class TwinShelf final : public SectionBlock<2>
{
public:
    enum Param { lowGain, lowFreq, highGain, highFreq, level };
    using SectionBlock::SectionBlock;
protected:
    double ringing() const noexcept override { return bellSeconds (target (lowFreq), 0.7071, target (lowGain)); }
    std::array<Shape, 2> shapes() const noexcept override
    {
        return { lowShelf (value (lowFreq), 0.7071, value (lowGain)), highShelf (value (highFreq), 0.7071, value (highGain)) };
    }
    double levelDb() const noexcept override { return value (level); }
};

// --- Triple Parametric --------------------------------------------------------------------
class TripleParametric final : public SectionBlock<3>
{
public:
    enum Param { lowGain, lowFreq, midGain, midFreq, highGain, highFreq, lowQ, midQ, highQ, lowCut, highCut, level };
    static constexpr double kLowCutOff = 20.0, kHighCutOff = 20000.0;       // the ends that mean "off"
    using SectionBlock::SectionBlock;
protected:
    double ringing() const noexcept override    // up to 2.6 seconds: Q 10 with 15 dB at 20 Hz
    {
        double longest = target (lowCut) > kLowCutOff * 1.001 ? ringSeconds (target (lowCut), 0.7071) : 0.0;
        for (const int k : { 0, 1, 2 }) longest = std::max (longest, bellSeconds (target (lowFreq + 2 * k), target (lowQ + k), target (lowGain + 2 * k)));
        return longest;
    }
    std::array<Shape, 3> shapes() const noexcept override
    {
        return { bell (value (lowFreq), value (lowQ), value (lowGain)), bell (value (midFreq), value (midQ), value (midGain)), bell (value (highFreq), value (highQ), value (highGain)) };
    }
    double levelDb() const noexcept override { return value (level); }
    bool hasCuts() const noexcept override { return true; }
    void control() noexcept override
    {
        SectionBlock::control();
        for (auto& s : side_)
            s.cuts.aim (value (lowCut), target (lowCut) > kLowCutOff * 1.001, value (highCut), target (highCut) < kHighCutOff * 0.999, inner());
    }
};

// --- Tilt Balance -------------------------------------------------------------------------
// One pole at pivot x G and one zero at pivot / G: 1 / G below, G above, 1 at the pivot.
class TiltSection
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { state_ = 0.0; left_ = 0; }
    void aim (double pivotHz, double tiltDb, int samples) noexcept
    {
        const double tilt = dsp::dbToGain (tiltDb), low = 1.0 / tilt;
        // The pole decays as the analogue one does; the gain at the pivot is exactly 1.
        const double g = std::tanh (kPi * pivotHz * tilt / fs_), at = std::tan (kPi * pivotHz / fs_);
        const double high = std::sqrt (std::max (0.0, g * g + at * at - low * low * g * g)) / at;
        const Set to { g / (1.0 + g), low, high };
        if (samples <= 0) { now_ = to; left_ = 0; return; }
        step_ = { (to.k - now_.k) / samples, (to.low - now_.low) / samples, (to.high - now_.high) / samples };
        goal_ = to; left_ = samples;
    }
    double process (double x) noexcept
    {
        if (left_ > 0) { if (--left_ == 0) now_ = goal_; else { now_.k += step_.k; now_.low += step_.low; now_.high += step_.high; } }
        const double v = (x - state_) * now_.k, below = state_ + v;
        state_ = below + v;
        return now_.low * below + now_.high * (x - below);
    }
private:
    struct Set { double k = 0.5, low = 1.0, high = 1.0; };
    double fs_ = 48000.0, state_ = 0.0;
    Set now_, step_, goal_;
    int left_ = 0;
};

class TiltBalance final : public FilterBlock
{
public:
    enum Param { tilt, center, level };
    explicit TiltBalance (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.02; }
protected:
    void start() override { for (auto& s : side_) s.prepare (rate()); }
    void clear() noexcept override { for (auto& s : side_) s.reset(); }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override { if (turning()) for (auto& s : side_) s.aim (value (center), value (tilt), fresh() ? 0 : kTick); }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) out[i] = side_[(size_t) side].process (in[i]);
    }
private:
    std::array<TiltSection, 2> side_;
};

ParamSpec dial99 (std::string id, std::string name) { return { std::move (id), std::move (name), Unit::none, 0.0f, 99.0f, 50.0f, 1.0f, {}, false }; }
} // namespace

void addPlainTones (Registry& r)
{
    addBlock<ThreeKnobTone> (r, describe ("filter.eq-tone3", "Three Knob Tone", "EQ", "BOSS ME-90 / ME-90B three-band EQ",
        "Controls, their 0 to 99 scale and the range of Mid Freq are the published ones. The maker prints no frequencies or gains: "
        "shelves at 100 Hz and 3 kHz, a very wide middle and 15 dB either way are our own.", Method::behavioural,
        { dial99 ("bass", "Bass"), dial99 ("middle", "Middle"), dial99 ("treble", "Treble"), dial99 ("level", "Level"), logDial ("midFreq", "Mid Freq", Unit::hertz, 100.0f, 2500.0f, 700.0f) }));

    addBlock<QuickThree> (r, describe ("filter.eq-quick3", "Quick Three", "EQ", "Line 6 Simple EQ",
        "Only the names of the controls are published. Shelves at 150 Hz and 2.5 kHz, the width of the middle and all ranges are our own.", Method::behavioural,
        { decibels ("low", "Low Gain", -12.0f, 12.0f, 0.0f), decibels ("mid", "Mid Gain", -12.0f, 12.0f, 0.0f), logDial ("midFreq", "Mid Freq", Unit::hertz, 125.0f, 8000.0f, 800.0f),
          decibels ("high", "High Gain", -12.0f, 12.0f, 0.0f), decibels ("level", "Level", -12.0f, 12.0f, 0.0f) }));

    addBlock<TwinShelf> (r, describe ("filter.eq-twinshelf", "Twin Shelf", "EQ", "", "", Method::utility,
        { decibels ("lowGain", "Low Gain", -15.0f, 15.0f, 0.0f), logDial ("lowFreq", "Low Freq", Unit::hertz, 40.0f, 1000.0f, 150.0f),
          decibels ("highGain", "High Gain", -15.0f, 15.0f, 0.0f), logDial ("highFreq", "High Freq", Unit::hertz, 500.0f, 12000.0f, 3000.0f), decibels ("level", "Level", -15.0f, 15.0f, 0.0f) }));

    addBlock<TripleParametric> (r, describe ("filter.eq-param3", "Triple Parametric", "EQ", "Line 6 Parametric",
        "Only the names of the controls are published. The overlapping ranges, 15 dB either way and Q from 0.1 to 10 are our own. "
        "A bell's Q counts between the points at half its gain in dB, so a cut mirrors a boost.", Method::behavioural,
        { decibels ("lowGain", "Low Gain", -15.0f, 15.0f, 0.0f), logDial ("lowFreq", "Low Freq", Unit::hertz, 20.0f, 500.0f, 110.0f),
          decibels ("midGain", "Mid Gain", -15.0f, 15.0f, 0.0f), logDial ("midFreq", "Mid Freq", Unit::hertz, 125.0f, 5000.0f, 800.0f),
          decibels ("highGain", "High Gain", -15.0f, 15.0f, 0.0f), logDial ("highFreq", "High Freq", Unit::hertz, 500.0f, 16000.0f, 3500.0f),
          logDial ("lowQ", "Low Q", Unit::none, 0.1f, 10.0f, 0.7f), logDial ("midQ", "Mid Q", Unit::none, 0.1f, 10.0f, 0.7f), logDial ("highQ", "High Q", Unit::none, 0.1f, 10.0f, 0.7f),
          logDial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 500.0f, 20.0f), logDial ("highCut", "High Cut", Unit::hertz, 1000.0f, 20000.0f, 20000.0f), decibels ("level", "Level", -15.0f, 15.0f, 0.0f) }));

    addBlock<TiltBalance> (r, describe ("filter.eq-tilt", "Tilt Balance", "EQ", "Line 6 Tilt",
        "A first-order section around the published idea of one tilt control and a centre frequency. The range of the centre is our own.", Method::behavioural,
        { decibels ("tilt", "Tilt", -6.0f, 6.0f, 0.0f), logDial ("center", "Center Freq", Unit::hertz, 150.0f, 3000.0f, 700.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) }));
}
} // namespace mr::filter::voicing
