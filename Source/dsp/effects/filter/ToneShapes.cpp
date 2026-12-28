// Eight ready-made tone shapes, and lows and highs that are only added while a note starts.
#include "Attack.h"

namespace mr::filter::voicing
{
namespace
{
// --- Tone Contour ---------------------------------------------------------------------------
// One shape: two fixed sections, bells or shelves, and for one of them added harmonics.
class ContourVoice
{
public:
    enum Kind { none, bells, shelfHigh, shelfLow };
    struct Section { Kind kind = none; double hz = 1000.0, q = 0.7, db = 0.0; };
    struct Plan { Section a, b; bool rings = false, excites = false; };
    static const Plan& of (int type) noexcept
    {
        static constexpr Plan list[] {
            { { bells,      500.0, 0.7,  5.0 }, { shelfHigh, 5000.0, 0.7, -2.0 }, false, false },   // Fat
            { { bells,     2500.0, 0.8,  6.0 }, { shelfLow,   150.0, 0.7, -2.0 }, false, false },   // Presence
            { { shelfHigh, 2500.0, 0.6, -7.0 }, {},                               false, false },   // Mild
            { { shelfLow,   200.0, 0.7, -8.0 }, {},                               false, false },   // Tight
            { { shelfHigh, 3000.0, 0.6,  6.0 }, {},                               false, true },    // Enhance
            { { bells,      110.0, 4.0,  9.0 }, { bells,      420.0, 3.0,  5.0 }, true,  false },   // Resonator 1
            { { bells,       85.0, 5.0, 10.0 }, { bells,      300.0, 3.0,  6.0 }, true,  false },   // Resonator 2
            { { bells,      140.0, 4.0,  9.0 }, { bells,      650.0, 2.5,  7.0 }, true,  false },   // Resonator 3
        };
        return list[type];
    }

    void prepare (double sampleRate) noexcept
    {
        fs_ = sampleRate;
        a_.prepare (fs_); b_.prepare (fs_);
        band_.highpass (fs_, 3000.0, 0.7071);
        harmonics_.prepare (fs_, 3000.0, -26.0);
        reset();
    }
    void reset() noexcept { a_.reset(); b_.reset(); band_.reset(); harmonics_.reset(); }
    void become (int type) noexcept { type_ = type; ring_ = -1.0; }
    // ring: share of the resonators' gain, 0..1
    void tune (double ring, int samples) noexcept
    {
        const Plan& p = of (type_);
        if (ring_ == ring) return;
        if (ring_ >= 0.0 && ! p.rings) return;
        const int n = ring_ < 0.0 ? 0 : samples;
        ring_ = ring;
        const double part = p.rings ? ring : 1.0;
        a_.aim (fitted (shape (p.a, part), fs_), n);
        b_.aim (fitted (shape (p.b, part), fs_), n);
    }
    double process (double x) noexcept
    {
        const double y = b_.process (a_.process (x));
        return of (type_).excites ? y + harmonics_.process (band_.process (x)) : y;
    }

private:
    static Shape shape (const Section& s, double part) noexcept
    {
        switch (s.kind)
        {
            case bells:     return bell (s.hz, s.q, part * s.db);
            case shelfHigh: return highShelf (s.hz, s.q, part * s.db);
            case shelfLow:  return lowShelf (s.hz, s.q, part * s.db);
            case none:      break;
        }
        return flat();
    }
    double fs_ = 48000.0, ring_ = -1.0;         // ring_: what the filters are tuned to; negative: nothing yet
    int type_ = 0;
    SweptFilter a_, b_;
    dsp::Biquad band_;
    Exciter harmonics_;
};

class ToneContour final : public FilterBlock
{
public:
    enum Param { type, resonance, low, high, level };
    explicit ToneContour (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.25; }        // the lowest resonator

protected:
    void start() override
    {
        for (auto& s : side_)
        {
            s.voice.prepare (rate());
            s.voice.both ([this] (ContourVoice& v) { v.prepare (rate()); });
            s.low.prepare (rate()); s.high.prepare (rate());
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.voice.reset(); s.low.reset(); s.high.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        const double ring = value (resonance) / 100.0;
        for (auto& s : side_)
        {
            s.voice.choose (selected (type), fresh());
            s.voice.both ([&] (ContourVoice& v) { v.tune (ring, n); });
            if (! turning()) continue;
            s.low.aim (lowShelf (120.0, 0.7071, toneDb (value (low), 10.0)), n);
            s.high.aim (fitted (highShelf (4000.0, 0.7071, toneDb (value (high), 10.0)), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.high.process (s.low.process (s.voice.process (in[i])));
    }

private:
    struct Side { Switched<ContourVoice> voice; SweptFilter low, high; };
    std::array<Side, 2> side_;
};

// --- Attack Enhancer ----------------------------------------------------------------------------
class AttackEnhancer final : public FilterBlock
{
public:
    enum Param { sens, low, high, lowFreq, highFreq, level };
    explicit AttackEnhancer (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.05; }

protected:
    static constexpr double kMost = 12.0;       // dB on top of the untouched signal, at the peak of the attack

    void start() override
    {
        for (auto& s : side_)
        {
            s.attack.prepare (rate(), 45.0);
            s.low.prepare (rate()); s.high.prepare (rate());
            s.colour.prepare (rate(), 800.0, -14.0);
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.attack.reset(); s.low.reset(); s.high.reset(); s.colour.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0), 0.0 }; }
    void control() noexcept override
    {
        if (! turning()) return;
        const int n = fresh() ? 0 : kTick;
        lowGain_ = dsp::dbToGain (kMost * value (low) / 100.0) - 1.0;
        highGain_ = dsp::dbToGain (kMost * value (high) / 100.0) - 1.0;
        for (auto& s : side_)
        {
            s.attack.setThreshold (-15.0 - 0.4 * value (sens));
            s.low.aim (lowPass (value (lowFreq), 0.7071), n);
            s.high.aim (fitted (highPass (value (highFreq), 0.7071), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i], a = s.attack.process (x), top = s.high.process (x);
            out[i] = x + a * (lowGain_ * s.low.process (x) + highGain_ * (top + s.colour.process (top)));
        }
    }

private:
    struct Side { AttackSense attack; SweptFilter low, high; Exciter colour; };
    std::array<Side, 2> side_;
    double lowGain_ = 0.0, highGain_ = 0.0;
};
} // namespace

void addToneShapes (Registry& r)
{
    addBlock<ToneContour> (r, describe ("filter.tone-contour", "Tone Contour", "EQ", "BOSS GT-100 / GT-1 Tone Modify",
        "The manual names eight shapes and says in words what each lifts or cuts. The curves are our own and follow those words; "
        "Resonance acts on the three resonator shapes.", Method::behavioural,
        { choice ("type", "Type", { "Fat", "Presence", "Mild", "Tight", "Enhance", "Resonator 1", "Resonator 2", "Resonator 3" }, 0), percent ("resonance", "Resonance", 60.0f),
          tone ("low", "Low"), tone ("high", "High"), percent ("level", "Level", 50.0f) }));

    addBlock<AttackEnhancer> (r, describe ("filter.attack-enhancer", "Attack Enhancer", "EQ", "BOSS GX-1 / GT-1B / ME-90B Enhancer",
        "Controls and frequency ranges are the published ones. How strong the boost is, how long it lasts and the spread of Sens are our own.", Method::behavioural,
        { percent ("sens", "Sens", 50.0f), percent ("low", "Low", 40.0f), percent ("high", "High", 40.0f), logDial ("lowFreq", "Low Freq", Unit::hertz, 31.5f, 125.0f, 63.0f),
          logDial ("highFreq", "High Freq", Unit::hertz, 800.0f, 8000.0f, 2500.0f), percent ("level", "Level", 50.0f) }));
}
} // namespace mr::filter::voicing
