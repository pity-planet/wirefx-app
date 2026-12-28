// Chorus and flanger for bass: only what lies above the low cut goes through the
// modulated delay, the untouched input carries the fundamental.
#include "Sections.h"

namespace mr::filter::voicing
{
namespace
{
constexpr double kLowCutOff = 20.0, kHighCutOff = 20000.0;      // the ends that mean "off"

// Both sides have their own delay and their own place in the cycle, so both always run.
class LowAnchorBlock : public FilterBlock
{
public:
    explicit LowAnchorBlock (const EffectInfo& i) : FilterBlock (i) {}
protected:
    bool paired() const noexcept override { return false; }
    void follow() noexcept override {}
    int  samples() const noexcept { return fresh() ? 0 : kTick; }
    // One-pole glide of a control value, once per tick.
    double nearer (double now, double goal, double ms) const noexcept { return fresh() ? goal : now + (1.0 - std::exp (-1000.0 / (ms * tickRate()))) * (goal - now); }
    void aimCuts (Cuts& c, int lowCut, int highCut) const noexcept
    {
        c.aim (value (lowCut), target (lowCut) > kLowCutOff * 1.001, value (highCut), target (highCut) < kHighCutOff * 0.999, samples());
    }
};

// A triangle from -1 to 1 whose last eighth at either end is bent into a parabola: the
// pitch glides from sharp to flat instead of flipping.
inline double roundedTriangle (double phase) noexcept
{
    const double p = phase - std::floor (phase), x = p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
    constexpr double from = 0.75, scale = 1.0 / 0.875;
    const double over = std::max (std::abs (x) - from, 0.0), y = std::abs (x) - over * over / (2.0 * (1.0 - from));
    return x < 0.0 ? -scale * y : scale * y;
}

// --- Low Anchor Chorus ------------------------------------------------------------------------
class LowAnchorChorus final : public LowAnchorBlock
{
public:
    enum Param { rateHz, depth, effect, layout, lowCut, highCut, dryBass, treble };
    enum Layout { mono, stereo1, stereo2 };
    static constexpr double kCentreMs = 7.0, kSwingMs = 2.2;
    using LowAnchorBlock::LowAnchorBlock;
    double tailSeconds() const noexcept override { return 0.05; }

protected:
    void start() override { for (auto& s : side_) { s.cuts.prepare (rate()); s.bass.prepare (rate()); s.top.prepare (rate()); s.line.prepare ((int) std::ceil (0.010 * rate()) + 4); } }
    void clear() noexcept override { phase_ = 0.0; for (auto& s : side_) { s.cuts.reset(); s.line.reset(); s.bass.reset(); s.top.reset(); } }
    void control() noexcept override
    {
        const Layout now = (Layout) selected (layout);
        if (! fresh()) phase_ += value (rateHz) / tickRate();
        phase_ -= std::floor (phase_);
        const double wave = roundedTriangle (phase_), swing = kSwingMs * value (depth) / 100.0, wet = value (effect) / 100.0;
        // Stereo 1: the input left, the delayed signal right. Stereo 2: opposite movement.
        const double wanted[2][3] { { 1.0, now == stereo1 ? 0.0 : wet, 1.0 }, { now == stereo1 ? 0.0 : 1.0, wet, now == stereo2 ? -1.0 : 1.0 } };
        for (size_t k = 0; k < side_.size(); ++k)
        {
            Side& s = side_[k];
            aimCuts (s.cuts, lowCut, highCut);
            s.dryNow = nearer (s.dryNow, wanted[k][0], 8.0);
            s.wetNow = nearer (s.wetNow, wanted[k][1], 8.0);
            s.sense  = nearer (s.sense, wanted[k][2], 60.0);        // turning round is a glide, not a jump
            s.dry.aim (s.dryNow, samples()); s.wet.aim (s.wetNow, samples());
            s.time.aim (0.001 * rate() * (kCentreMs + s.sense * swing * wave), samples());
            // At 0 dB both stay out of the way altogether. One that is turned back to it goes on flat: taken out of the way it would leave a step.
            if (! fresh() && ! s.bassOn && std::abs (value (dryBass)) > 1.0e-4) s.bass.aim (lowShelf (150.0, 0.7071, 0.0), 0);
            if (! fresh() && ! s.topOn && std::abs (value (treble)) > 1.0e-4) s.top.aim (fitted (highShelf (1800.0, 0.7071, 0.0), rate()), 0);
            s.bassOn = std::abs (value (dryBass)) > 1.0e-4 || (s.bassOn && ! fresh()); s.topOn = std::abs (value (treble)) > 1.0e-4 || (s.topOn && ! fresh());
            if (s.bassOn) s.bass.aim (lowShelf (150.0, 0.7071, value (dryBass)), samples());
            if (s.topOn) s.top.aim (fitted (highShelf (1800.0, 0.7071, value (treble)), rate()), samples());
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            s.line.push (s.cuts.process (in[i]));
            const double dry = s.bassOn ? s.bass.process (in[i]) : in[i], sum = s.dry.next() * dry + s.wet.next() * s.line.read (s.time.next());
            out[i] = s.topOn ? s.top.process (sum) : sum;
        }
    }

private:
    struct Side { Cuts cuts; SweptFilter bass, top; bool bassOn = false, topOn = false; dsp::DelayLine line; Ramp dry, wet, time; double dryNow = 1.0, wetNow = 0.0, sense = 1.0; };  // time in samples
    std::array<Side, 2> side_;
    double phase_ = 0.0;
};

// --- Low Anchor Flanger ---------------------------------------------------------------------------
class LowAnchorFlanger final : public LowAnchorBlock
{
public:
    enum Param { rateHz, depth, resonance, manual, effect, direct, turbo, wave, step, separation, lowDamp, highDamp, lowCut, highCut };
    static constexpr double kShortMs = 0.5, kLongMs = 6.5;              // published for the maker's bass flanger pedal
    static constexpr double kNormal = 0.7, kTurbo = -0.92, kDampDb = 18.0;
    using LowAnchorBlock::LowAnchorBlock;
    double tailSeconds() const noexcept override { return 0.6; }

protected:
    void start() override
    {
        for (auto& s : side_) { s.cuts.prepare (rate()); s.low.prepare (rate()); s.high.prepare (rate()); s.line.prepare ((int) std::ceil (0.001 * kLongMs * rate()) + 4); }
    }
    void clear() noexcept override
    {
        phase_ = held_ = ticks_ = 0.0;
        for (auto& s : side_) { s.cuts.reset(); s.low.reset(); s.high.reset(); s.line.reset(); }
    }
    void control() noexcept override
    {
        if (! fresh())
        {
            phase_ += value (rateHz) / tickRate(); phase_ -= std::floor (phase_);
            ticks_ += target (step) / tickRate();
        }
        // Step Rate looks at the oscillator that many times a second and holds it in between.
        const bool stepping = target (step) >= 0.05;
        if (! stepping || ticks_ >= 1.0 || fresh()) { held_ = phase_; ticks_ -= std::floor (ticks_); }

        const double d = value (depth) / 100.0;
        back_ = nearer (back_, value (resonance) / 100.0 * (isOn (turbo) ? kTurbo : kNormal), 10.0);
        for (size_t k = 0; k < side_.size(); ++k)
        {
            Side& s = side_[k];
            const double p = held_ + (k == 0 ? 0.0 : value (separation) / 360.0);
            s.shape = nearer (s.shape, selected (wave) == 1 ? 1.0 : 0.0, 10.0);
            const double triangle = 1.0 - std::abs (2.0 * (p - std::floor (p)) - 1.0), sine = 0.5 - 0.5 * std::cos (2.0 * kPi * p);
            // At full depth the sweep covers the whole range, wherever Manual stands.
            const double place = (1.0 - d) * value (manual) / 100.0 + d * dsp::lerp (triangle, sine, s.shape);
            s.place = nearer (s.place, place, stepping ? 2.0 : 0.5);
            s.time.aim (0.001 * rate() * blendLog (kShortMs, kLongMs, s.place), samples());
            aimCuts (s.cuts, lowCut, highCut);
            s.back.aim (back_, samples());
            s.wet.aim (value (effect) / 100.0 * std::sqrt (1.0 - back_ * back_), samples());    // resonance adds colour, not level
            s.dry.aim (value (direct) / 100.0, samples());
            if (! turning()) continue;
            s.low.aim (lowShelf (300.0, 0.7071, kDampDb * value (lowDamp) / 100.0), samples());
            s.high.aim (fitted (highShelf (2500.0, 0.7071, kDampDb * value (highDamp) / 100.0), rate()), samples());
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            // The line holds what went in up to the sample before; the shortest delay is far longer.
            const double late = s.line.read (s.time.next() - 1.0);
            s.line.push (s.cuts.process (in[i]) + s.back.next() * s.high.process (s.low.process (late)));
            out[i] = s.dry.next() * in[i] + s.wet.next() * late;
        }
    }

private:
    struct Side { Cuts cuts; SweptFilter low, high; dsp::DelayLine line; Ramp time, back, wet, dry; double shape = 0.0, place = 0.5; };
    std::array<Side, 2> side_;
    double phase_ = 0.0, held_ = 0.0, ticks_ = 0.0, back_ = 0.0;
};
} // namespace

void addLowAnchors (Registry& r)
{
    ParamSpec cutLow = logDial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 20000.0f, 180.0f), cutHigh = logDial ("highCut", "High Cut", Unit::hertz, 20.0f, 20000.0f, 20000.0f);
    addBlock<LowAnchorChorus> (r, describe ("filter.bass-chorus", "Low Anchor Chorus", "Modulation", "BOSS GT-1000 Chorus Bass",
        "Has the published controls and output layouts. Delay times, depth and rate in physical units are not published and are our own. Low Cut and High Cut act on the delayed signal; their outer ends switch them off. Dry Bass and Treble follow the Electro-Harmonix Bass Clone, where one shapes the lows of the unmodulated half alone and the other the top of the mix; their corners, 150 Hz and 1.8 kHz, are our own.", Method::behavioural,
        { logDial ("rate", "Rate", Unit::hertz, 0.1f, 8.0f, 0.8f, true), percent ("depth", "Depth", 45.0f), percent ("effect", "Effect Level", 60.0f),
          choice ("layout", "Layout", { "Mono", "Stereo 1", "Stereo 2" }, 0), cutLow, cutHigh, decibels ("dryBass", "Dry Bass", -12.0f, 12.0f, 0.0f), decibels ("treble", "Treble", -12.0f, 12.0f, 0.0f) }));

    cutLow.def = 100.0f;
    ParamSpec step { "step", "Step Rate", Unit::hertz, 0.0f, 20.0f, 0.0f, 1.0f, {}, true };
    ParamSpec apart { "separation", "Separation", Unit::degrees, 0.0f, 180.0f, 90.0f, 1.0f, {}, false };
    const auto damp = [] (const char* id, const char* name, float def) { return ParamSpec { id, name, Unit::percent, -100.0f, 0.0f, def, 1.0f, {}, false }; };
    addBlock<LowAnchorFlanger> (r, describe ("filter.bass-flanger", "Low Anchor Flanger", "Modulation", "BOSS GT-1000 Flanger Bass / BF-2B class",
        "Has the published controls. The digital original is not documented in milliseconds: the delay of 0.5 to 6.5 ms and the cycle of 0.1 to 16 s are those printed for the maker's bass flanger pedal. "
        "Feedback limits, damping and the course of the sweep are our own; this is not a model of the pedal's circuit.", Method::behavioural,
        { logDial ("rate", "Rate", Unit::hertz, 0.0625f, 10.0f, 0.25f, true), percent ("depth", "Depth", 60.0f), percent ("resonance", "Resonance", 45.0f), percent ("manual", "Manual", 50.0f),
          percent ("effect", "Effect Level", 60.0f), percent ("direct", "Direct Mix", 100.0f), toggle ("turbo", "Turbo", false), choice ("wave", "Waveform", { "Triangle", "Sine" }, 0),
          step, apart, damp ("lowDamp", "Low Damp", 0.0f), damp ("highDamp", "High Damp", -30.0f), cutLow, cutHigh }));
}
} // namespace mr::filter::voicing
