// Treadle wahs whose circuits are not public or that were programs to begin with.
// Every number in here that is not named as published is our own choice.
#include "FilterBlock.h"
#include "Swept.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
constexpr double kVolt = 1.0 / kFullScaleVolts;

// --- Dark Contour Wah ---------------------------------------------------------------
class DarkContourWah : public FilterBlock
{
public:
    enum Param { position, contour, mix, level, min, max };
    explicit DarkContourWah (const EffectInfo& i) : FilterBlock (i, 2) {}
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    void start() override { for (auto& s : side_) { s.wah.prepare (rate() * 2.0); s.lows.prepare (rate()); s.over.setFactor (2); } }
    void clear() noexcept override { for (auto& s : side_) { s.wah.reset(); s.lows.reset(); s.over.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }

    void control() noexcept override
    {
        // Like a coil wah the peak gets broader towards the toe.
        const double t = limitedTravel (value (position) / 10.0, value (min), value (max));
        const Shape s = wahShape (blendLog (320.0, 1500.0, t), blendLog (9.0, 2.5, t), dsp::dbToGain (20.0), dsp::dbToGain (-6.0), 100.0);
        // Contour travels in 10 ms so that the switch does not click.
        const double goal = selected (contour) == 1 ? -5.0 : 0.0;
        cut_ = fresh() ? goal : cut_ + (1.0 - std::exp (-100.0 / tickRate())) * (goal - cut_);
        for (auto& q : side_)
        {
            q.wah.aim (s, fresh() ? 0 : 2 * kTick);
            q.lows.aim (lowShelf (250.0, 0.7, cut_), fresh() ? 0 : kTick);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        // Whatever the filter adds to the plain lows meets the limiter: the peak, not the bass.
        constexpr Rail limiter { 4.0 * kVolt, 2.4 * kVolt };
        for (int i = 0; i < n; ++i)
            out[i] = s.over.process (s.lows.process (in[i]), [&] (double x)
            {
                const double all = s.wah.process (x), plain = s.wah.lowGain() * x;
                return plain + limiter (all - plain);
            });
    }

private:
    struct Side { SweptFilter wah, lows; dsp::Oversampler over; };
    std::array<Side, 2> side_;
    double cut_ = 0.0;
};

// --- Straight Line Wah ----------------------------------------------------------------
class StraightLineWah : public FilterBlock
{
public:
    enum Param { position, mix, level, min, max };
    explicit StraightLineWah (const EffectInfo& i) : FilterBlock (i) { glide (position, 10.0); }
    double tailSeconds() const noexcept override { return 0.05; }

protected:
    void start() override { for (auto& s : side_) { s.peak.prepare (rate()); s.body.prepare (rate()); } }
    void clear() noexcept override { for (auto& s : side_) { s.peak.reset(); s.body.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        // All three parts are in phase at the centre, so their gains add up there.
        constexpr double floor = 0.3162, body = 0.8, top = 5.6234; // -10 dB, the broad lift, 15 dB
        const double hz = blendLog (380.0, 2300.0, limitedTravel (value (position) / 10.0, value (min), value (max)));
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_) { s.peak.aim ({ hz, 4.0, 0.0, top - body - floor, 0.0, floor }, n); s.body.aim ({ hz, 0.6, 0.0, body, 0.0, 0.0 }, n); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.peak.process (in[i]) + s.body.process (in[i]);
    }

private:
    struct Side { SweptFilter peak, body; };
    std::array<Side, 2> side_;
};

// --- Bass Focus Wah ----------------------------------------------------------------------
class BassFocusWah : public FilterBlock
{
public:
    enum Param { position, width, boost, mix, level };
    explicit BassFocusWah (const EffectInfo& i) : FilterBlock (i, 4) {}
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    void start() override { for (auto& s : side_) { s.wah.prepare (rate() * 4.0); s.over.setFactor (4); } }
    void clear() noexcept override { for (auto& s : side_) { s.wah.reset(); s.over.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        // Published: 180 Hz to 1.8 kHz, 25 dB at the heel and 32 dB at the toe.
        const double t = value (position) / 10.0, w = value (width) / 10.0;
        const double top = dsp::dbToGain (25.0 + 7.0 * t), under = dsp::dbToGain (-3.0 - 27.0 * w);
        const Shape s { 180.0 * std::pow (10.0, t), blendLog (1.5, 9.0, w), 0.0, top - under, 0.0, under };
        for (auto& q : side_) q.wah.aim (s, fresh() ? 0 : 4 * kTick);
        gain_ = dsp::dbToGain (value (boost));
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        constexpr Rail supply { 4.0 * kVolt, 0.6 * kVolt }; // op-amps on 9 V
        for (int i = 0; i < n; ++i)
            out[i] = s.over.process (in[i], [&] (double x) { return supply (gain_ * supply (s.wah.process (x))); });
    }

private:
    struct Side { SweptFilter wah; dsp::Oversampler over; };
    std::array<Side, 2> side_;
    double gain_ = 1.0;
};

// --- Studio Wah ------------------------------------------------------------------------------
class StudioWah : public FilterBlock
{
public:
    enum Param { position, voicing, min, max, effect, direct };
    explicit StudioWah (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.05; }

protected:
    struct Voicing { double heel, toe, q, slant, peakDb, floorDb, shelfDb; }; // slant: exponent of q over frequency
    static const Voicing& of (int index) noexcept
    {
        static constexpr Voicing list[] {
            { 280.0, 1500.0, 2.8, -0.35, 16.0,  -6.0, 5.0 },    // Bold: lifted lows, broader towards the toe
            { 420.0, 2200.0, 2.2,  0.0,  12.0,  -7.0, 0.0 },    // Neutral
            { 220.0, 2600.0, 3.5, -0.15, 16.0, -10.0, 0.0 },    // Extended
        };
        return list[index];
    }
    void start() override { for (auto& s : side_) { s.wah.prepare (rate()); s.lows.prepare (rate()); } }
    void clear() noexcept override { for (auto& s : side_) { s.wah.reset(); s.lows.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { value (effect) / 100.0, value (direct) / 100.0 }; }
    void control() noexcept override
    {
        const Voicing& v = of (selected (voicing));
        const double t = limitedTravel (value (position) / 100.0, value (min), value (max)), hz = blendLog (v.heel, v.toe, t);
        const Shape goal = wahShape (hz, v.q * std::pow (hz / std::sqrt (v.heel * v.toe), v.slant), dsp::dbToGain (v.peakDb), dsp::dbToGain (v.floorDb), 100.0);
        // A change of voicing travels in a few milliseconds.
        const double c = fresh() ? 1.0 : 1.0 - std::exp (-400.0 / tickRate());
        now_.hz *= std::pow (goal.hz / now_.hz, c);
        now_.q += c * (goal.q - now_.q); now_.low += c * (goal.low - now_.low); now_.band += c * (goal.band - now_.band);
        shelf_ += c * (v.shelfDb - shelf_);
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_) { s.wah.aim (now_, n); s.lows.aim (lowShelf (180.0, 0.7, shelf_), n); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.lows.process (s.wah.process (in[i]));
    }

private:
    struct Side { SweptFilter wah, lows; };
    std::array<Side, 2> side_;
    Shape now_;
    double shelf_ = 0.0;
};

// --- Resonant Pedal Filter ------------------------------------------------------------------------
class ResonantPedalFilter : public FilterBlock
{
public:
    enum Param { position, min, max, effect, direct };
    explicit ResonantPedalFilter (const EffectInfo& i) : FilterBlock (i, 2) {}
    double tailSeconds() const noexcept override { return 0.2; }

protected:
    void start() override { for (auto& s : side_) { s.low.prepare (rate() * 2.0); s.low.setLimit (0.45); s.over.setFactor (2); } }
    void clear() noexcept override { for (auto& s : side_) { s.low.reset(); s.over.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { value (effect) / 100.0, value (direct) / 100.0 }; }
    void control() noexcept override
    {
        const double hz = blendLog (180.0, 5000.0, limitedTravel (value (position) / 100.0, value (min), value (max)));
        for (auto& s : side_) s.low.aim (hz, RingingLowpass::loopFor (dsp::dbToGain (18.0)), fresh() ? 0 : 2 * kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.over.process (in[i], [&] (double x) { return s.low.process (x); });
    }

private:
    struct Side { RingingLowpass low; dsp::Oversampler over; };
    std::array<Side, 2> side_;
};

// --- Low-Keep Bass Wah -------------------------------------------------------------------------------
class LowKeepBassWah : public FilterBlock
{
public:
    enum Param { position, min, max, effect, direct };
    explicit LowKeepBassWah (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    static constexpr double kCrossing = 140.0, kHeel = 160.0, kToe = 1300.0, kQ = 3.0, kPeak = 3.55, kFloor = 0.25;
    static constexpr int kPoints = 17;

    void start() override
    {
        for (auto& s : side_)
        {
            for (auto& f : s.low)  f.lowpass  (rate(), kCrossing, 0.70710678);
            for (auto& f : s.high) f.highpass (rate(), kCrossing, 0.70710678);
            s.wah.prepare (rate());
        }
        // Near the crossover the rising band pushes the audible peak upwards. Find the
        // centre that puts the highest point of the sum where the pedal says.
        for (int i = 0; i < kPoints; ++i)
        {
            const double wanted = blendLog (kHeel, kToe, i / (kPoints - 1.0));
            double centre = wanted;
            for (int turn = 0; turn < 12; ++turn) centre *= wanted / highest (centre);
            centre_[(size_t) i] = std::log (centre);
        }
    }
    void clear() noexcept override { for (auto& s : side_) { for (auto& f : s.low) f.reset(); for (auto& f : s.high) f.reset(); s.wah.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    void control() noexcept override
    {
        const double at = std::clamp (limitedTravel (value (position) / 100.0, value (min), value (max)), 0.0, 1.0) * (kPoints - 1);
        const int i = std::min ((int) at, kPoints - 2);
        const double hz = std::exp (dsp::lerp (centre_[(size_t) i], centre_[(size_t) i + 1], at - i));
        // Effect Level and Direct Mix act on what lies above the crossover; the lows always pass.
        const double wet = value (effect) / 100.0, dry = value (direct) / 100.0;
        for (auto& s : side_) s.wah.aim ({ hz, kQ, 0.0, wet * (kPeak - kFloor), 0.0, wet * kFloor + dry }, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
            out[i] = s.low[1].process (s.low[0].process (in[i])) + s.wah.process (s.high[1].process (s.high[0].process (in[i])));
    }

private:
    // Highest point of the sum of both paths. The two halves of the crossover have
    // the same phase, so only the wah's own phase counts.
    static double highest (double centre) noexcept
    {
        const auto level = [&] (double hz)
        {
            const double u = hz / kCrossing, u4 = u * u * u * u, x = kQ * (hz / centre - centre / hz);
            const double re = (kPeak - kFloor) / (1.0 + x * x), im = -re * x;
            return std::hypot (1.0 + u4 * (kFloor + re), u4 * im) / (1.0 + u4);
        };
        double a = centre * 0.8, b = centre * 1.3;
        for (int i = 0; i < 60; ++i)
        {
            const double p = a + (b - a) / 3.0, q = b - (b - a) / 3.0;
            if (level (p) < level (q)) a = p; else b = q;
        }
        return 0.5 * (a + b);
    }

    struct Side { std::array<dsp::Biquad, 2> low, high; SweptFilter wah; };
    std::array<Side, 2> side_;
    std::array<double, kPoints> centre_ {};
};

// --- Expression Wah --------------------------------------------------------------------------------------
class ExpressionWah : public FilterBlock
{
public:
    enum Param { position, outLevel, intensity, autoBypass, bypassEnd };
    explicit ExpressionWah (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.13; }        // Q 10 at 200 Hz

protected:
    void start() override { for (auto& s : side_) s.prepare (rate()); }
    void clear() noexcept override { for (auto& s : side_) s.reset(); rested_ = 1.0; on_ = atRest() ? 0.0 : 1.0; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { on_ * dsp::dbToGain (value (outLevel)), 1.0 - on_ }; }
    void control() noexcept override
    {
        const double q = blendLog (1.0, 10.0, value (intensity) / 10.0);
        // The low-pass share of 0.35 keeps the fundamental of a bass; the peak grows with q.
        const Shape s = peakAtCentre ({ blendLog (200.0, 2000.0, value (position) / 10.0), q, 0.35 * 1.6, 1.6 * std::pow (q, 0.6), 0.0, 0.0 });
        for (auto& f : side_) f.aim (s, fresh() ? 0 : kTick);

        // Out of the way 30 ms after the pedal has come to rest at the chosen end, back
        // as soon as it leaves; 20 ms for the crossfade either way.
        rested_ = atRest() ? rested_ + 1.0 / tickRate() : (fresh() ? rested_ : 0.0);
        const bool off = atRest() && rested_ > 0.03;
        if (! fresh()) on_ = std::clamp (on_ + (off ? -1.0 : 1.0) / (0.02 * tickRate()), 0.0, 1.0);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) out[i] = side_[(size_t) side].process (in[i]);
    }

private:
    bool atRest() const noexcept { return isOn (autoBypass) && (selected (bypassEnd) == 0 ? target (position) < 0.05 : target (position) > 9.95); }
    std::array<SweptFilter, 2> side_;
    double on_ = 1.0, rested_ = 0.0;        // 1: the wah is heard; seconds at the end of the travel
};

EffectInfo describe (const char* id, const char* name, const char* reference, const char* note, std::vector<ParamSpec> params)
{
    EffectInfo i;
    i.id = id; i.name = name; i.category = "Wah"; i.reference = reference; i.note = note;
    i.method = Method::behavioural; i.params = std::move (params);
    return i;
}
} // namespace

void addDarkContourWah (Registry& r)
{
    addBlock<DarkContourWah> (r, describe ("filter.wah-dark", "Dark Contour Wah", "Real McCoy Custom RMC1",
        "No schematic or figures are public. Follows the maker's description: dark, strong, with an extended low sweep and a contour "
        "switch. The frequencies, widths and levels are our own.",
        { knob ("position", "Position", 5.0f), choice ("contour", "Contour", { "Forward", "Back" }, 0), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -7.0f), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f) }));
}

void addStraightLineWah (Registry& r)
{
    addBlock<StraightLineWah> (r, describe ("filter.wah-straight", "Straight Line Wah", "Line 6 Vetta wah",
        "A program whose workings were never published. Here: equal treadle steps give equal musical intervals, and the peak keeps its "
        "height and width all the way. All numbers are our own.",
        { knob ("position", "Position", 5.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -4.0f), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f) }));
}

void addBassFocusWah (Registry& r)
{
    addBlock<BassFocusWah> (r, describe ("filter.wah-bassq", "Bass Focus Wah", "Dunlop Cry Baby 105Q Bass Wah",
        "Follows the published range of 180 Hz to 1.8 kHz, the gain of 25 to 32 dB and the 20 dB boost. The circuit is not public: "
        "the span of the width control and the level under the peak are our own.",
        { knob ("position", "Position", 5.0f), knob ("q", "Q Trim", 3.0f), decibels ("boost", "Vol Trim", 0.0f, 20.0f, 0.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -36.0f, 12.0f, -12.0f) }));
}

void addStudioWah (Registry& r)
{
    addBlock<StudioWah> (r, describe ("filter.wah-studio", "Studio Wah", "BOSS GX-100 / GT-1000 wah, types FAT, LIGHT and 7STRING",
        "Three voicings of a digital wah with its controls. The manual describes them in words only; ranges, widths and levels are our own.",
        { percent ("position", "Position", 50.0f), choice ("voicing", "Voicing", { "Bold", "Neutral", "Extended" }, 1), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f),
          percent ("effect", "Effect Level", 80.0f), percent ("direct", "Direct Mix", 0.0f) }));
}

void addResonantPedalFilter (Registry& r)
{
    addBlock<ResonantPedalFilter> (r, describe ("filter.wah-reso", "Resonant Pedal Filter", "BOSS GX-100 / GT-1000 wah, type RESO",
        "The manual only speaks of the resonance of a synthesiser filter. Here: a four-pole low-pass with 18 dB of resonance that levels "
        "off on loud signals. Order, range and resonance are our own.",
        { percent ("position", "Position", 50.0f), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f), percent ("effect", "Effect Level", 70.0f), percent ("direct", "Direct Mix", 0.0f) }));
}

void addLowKeepBassWah (Registry& r)
{
    addBlock<LowKeepBassWah> (r, describe ("filter.wah-lowkeep", "Low-Keep Bass Wah", "BOSS GX-100 / GT-1000 bass wah",
        "How the original keeps its lows is not published. Here a crossover at 140 Hz passes them untouched; Effect Level and Direct Mix "
        "act on what lies above it. Range and width are our own.",
        { percent ("position", "Position", 50.0f), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f), percent ("effect", "Effect Level", 80.0f), percent ("direct", "Direct Mix", 0.0f) }));
}

void addExpressionWah (Registry& r)
{
    addBlock<ExpressionWah> (r, describe ("filter.wah-expression", "Expression Wah", "Darkglass Anagram Wauwa",
        "Has the published controls. The frequency range and the span of Intensity are not published and are our own. "
        "With the bypass on, the input passes untouched once the pedal rests at the chosen end.",
        { knob ("position", "Position", 5.0f), decibels ("outLevel", "Out Level", -12.0f, 12.0f, 0.0f), knob ("intensity", "Intensity", 5.0f), toggle ("autoBypass", "Bypass at End", false), choice ("bypassEnd", "Bypass Position", { "Heel", "Toe" }, 0) }));
}
} // namespace mr::filter
