// Filters for a bass that answer the pick.
//
//   Cross Sweep    one detector -> a resonance that climbs and one that falls, each at a speed of its own
//   Talking Pair   one detector -> two resonances a fixed distance apart that move together, fuzz in front of them
//   Split Motion   string -> octave, fuzz and filter in one of four orders, the plain string beside it
#include "FilterBlock.h"
#include "Strikes.h"
#include "../pitch/BlockTools.h"

namespace mr::filter
{
namespace
{

// ------------------------------------------------------------------------------------------
class CrossSweep : public FilterBlock
{
public:
    enum { pBlend, pThreshold, pUp, pDown, pResonance, pRange, pDirect, pLevel, count };
    explicit CrossSweep (const EffectInfo& info) : FilterBlock (info) {}
    double tailSeconds() const noexcept override { return 0.5; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Rising filter" : "Falling filter"; }
    float readout (int i) const noexcept override { return shown_[i == 0 ? 0 : 1].load (std::memory_order_relaxed); }

private:
    struct Way { double place = 0.0; bool back = false; };         // 0 at rest, 1 at the far end
    struct Side { dsp::Svf up[2], down[2]; };
    void start() override { watch_.prepare (rate()); ear_.prepare (rate(), 4.0, 140.0); }
    void clear() noexcept override
    {
        watch_.reset(); ear_.reset(); way_[0] = way_[1] = {}; push_ = 0.0;
        for (auto& s : side_) { for (auto& f : s.up) f.reset(); for (auto& f : s.down) f.reset(); }
        tune();
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    void listen (const double* l, const double* r, int n) noexcept override
    {
        const double fs = rate();
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.5 * (l[i] + r[i]);
            const bool begins = watch_.process (x);
            const double over = dsp::gainToDb (ear_.process (x)) - value (pThreshold);
            // How far above the threshold the note stands decides how fast both travel.
            if (begins) { push_ = 0.0; for (auto& w : way_) w.back = true; }
            if (watch_.since() < (int) (0.03 * fs)) push_ = std::max (push_, std::clamp (over / 24.0, 0.0, 1.2));
            const bool alive = over > -6.0;
            for (int k = 0; k < 2; ++k)
            {
                Way& w = way_[k];
                // A new note takes both back to where they start before they set out again.
                if (w.back) { w.place -= 1.0 / (0.005 * fs); if (w.place <= 0.0) { w.place = 0.0; w.back = false; } continue; }
                const double seconds = travel_[k] * std::exp2 (1.6 * (0.6 - push_));
                if (alive) w.place += (1.0 - w.place) / (seconds * fs);
                else       w.place -= w.place / (0.12 * fs);
            }
        }
    }
    void control() noexcept override
    {
        watch_.setThreshold (target (pThreshold));
        for (int k = 0; k < 2; ++k) travel_[k] = blendLog (0.9, 0.018, 0.1 * value (k == 0 ? pUp : pDown));
        if (turning() || at_[0] != way_[0].place || at_[1] != way_[1].place) tune();
    }
    void tune() noexcept
    {
        at_[0] = way_[0].place; at_[1] = way_[1].place;
        const double depth = 0.45 + 0.55 * std::min (1.0, push_), top = selected (pRange) == 0 ? 1100.0 : 2600.0, q = 1.2 + 0.85 * value (pResonance);
        const double up = 75.0 * std::pow (top / 75.0, depth * at_[0]), down = top * std::pow (75.0 / top, depth * at_[1]);
        for (auto& s : side_)
        {
            s.up[0].set (rate(), up, q); s.up[1].set (rate(), 1.6 * up, 0.8);
            s.down[0].set (rate(), down, q); s.down[1].set (rate(), 1.6 * down, 0.8);
        }
        trim_ = 1.0 / std::pow (q, 0.35);
        shown_[0].store ((float) up, std::memory_order_relaxed); shown_[1].store ((float) down, std::memory_order_relaxed);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        // Equal at the middle; each alone at its end.
        const double b = 0.01 * value (pBlend), up = std::sin (0.5 * kPi * b) * trim_ * 1.25, down = std::cos (0.5 * kPi * b) * trim_ * 1.25;
        for (int i = 0; i < n; ++i)
        {
            const double u = s.up[1].process (s.up[0].process (in[i]).low).low, d = s.down[1].process (s.down[0].process (in[i]).low).low;
            out[i] = up * u + down * d;
        }
    }
    Blend blend() const noexcept override { const double g = dsp::dbToGain (value (pLevel)); return { g, 0.01 * g * value (pDirect) }; }

    Strikes watch_;
    Follower ear_;
    Way way_[2];
    std::array<Side, 2> side_;
    double push_ = 0.0, travel_[2] { 0.1, 0.1 }, at_[2] {}, trim_ = 1.0;
    std::atomic<float> shown_[2] { 75.0f, 1100.0f };
};

EffectInfo crossSweep()
{
    EffectInfo i;
    i.id = "filter.cross-sweep"; i.name = "Cross Sweep"; i.category = "Filter"; i.reference = "Aguilar Filter Twin";
    i.note = "Two equal resonant low-passes that start from opposite ends with every note: one climbs, one falls, and they meet on the way. Each has a speed of its own, and a stronger note or a lower "
             "threshold makes both faster. Our own design after the published controls; the filters, frequencies and times are ours. Resonance, Range and Direct are additions.";
    i.params = { percent ("blend", "Blend", 50.0f), decibels ("threshold", "Threshold", -60.0f, -10.0f, -40.0f), knob ("up", "Speed Up", 5.5f), knob ("down", "Speed Down", 6.0f),
                 knob ("resonance", "Resonance", 5.5f), choice ("range", "Range", { "Deep", "Wide" }, 1), percent ("direct", "Direct", 0.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    return i;
}

// ------------------------------------------------------------------------------------------
class TalkingPair : public FilterBlock
{
public:
    enum { pResponse, pFuzz, pSpread, pResonance, pDecay, pLows, pLevel, count };
    explicit TalkingPair (const EffectInfo& info) : FilterBlock (info) {}
    double tailSeconds() const noexcept override { return 0.5; }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Lower peak" : "Upper peak"; }
    float readout (int i) const noexcept override { return shown_[i == 0 ? 0 : 1].load (std::memory_order_relaxed); }

private:
    struct Side { dsp::Svf peak[2], low; dsp::Oversampler over; dsp::OnePole block; };
    void start() override { for (auto& s : side_) { s.over.setFactor (rate() > 100000.0 ? 2 : 4); s.low.set (rate(), 95.0, 0.7071); s.block.set (rate(), 40.0); } up_ = 1.0 - std::exp (-1.0 / (0.006 * rate())); }
    void clear() noexcept override { env_ = top_ = 0.0; for (auto& s : side_) { for (auto& f : s.peak) f.reset(); s.low.reset(); s.over.reset(); s.block.reset(); } fuzz_ = isOn (pFuzz) ? 1.0 : 0.0; tune(); }
    void follow() noexcept override { side_[1] = side_[0]; }
    void listen (const double* l, const double* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = std::max (std::abs (l[i]), std::abs (r[i]));
            top_ = std::max (a, top_ * fall_);
            env_ += up_ * (top_ - env_);
        }
    }
    void control() noexcept override
    {
        fall_ = std::exp (-1000.0 / (value (pDecay) * rate()));
        fuzz_ += 0.06 * ((isOn (pFuzz) ? 1.0 : 0.0) - fuzz_);
        tune();
    }
    void tune() noexcept
    {
        // Response is the gain in front of the detector: how much of the way a note goes.
        const double way = 1.0 - std::exp (-env_ * dsp::dbToGain (-4.0 + 3.2 * value (pResponse)));
        const double q = 2.5 + 1.1 * value (pResonance), low = 170.0 * std::exp2 (2.4 * way), high = low * value (pSpread);
        for (auto& s : side_) { s.peak[0].set (rate(), low, q); s.peak[1].set (rate(), std::min (high, 0.4 * rate()), 1.2 * q); }
        for (int k = 0; k < 2; ++k) { const double g = (k == 0 ? 1.9 : 2.3) / std::pow (q, 0.62); from_[k] = fresh() ? g : gain_[k]; gain_[k] = g; }
        shown_[0].store ((float) low, std::memory_order_relaxed); shown_[1].store ((float) high, std::memory_order_relaxed);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        const double lows = 0.1 * value (pLows);
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i], bottom = s.low.process (x).low;
            const double hard = 0.24 * s.block.high (s.over.process (x, [] (double v) noexcept { const double u = 60.0 * v + 0.25, w = u * u; return u / std::sqrt (std::sqrt (1.0 + w * w)) - 0.24975645; }));
            const double v = x + fuzz_ * (hard - x);
            const double t = (place() + i + 1.0) / kTick;
            out[i] = dsp::lerp (from_[0], gain_[0], t) * s.peak[0].process (v).band + dsp::lerp (from_[1], gain_[1], t) * s.peak[1].process (v).band + lows * bottom;
        }
    }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (pLevel)), 0.0 }; }

    std::array<Side, 2> side_;
    double env_ = 0.0, top_ = 0.0, fall_ = 0.99, up_ = 0.01, fuzz_ = 1.0, gain_[2] { 1.0, 1.0 }, from_[2] { 1.0, 1.0 };
    std::atomic<float> shown_[2] { 170.0f, 500.0f };
};

EffectInfo talkingPair()
{
    EffectInfo i;
    i.id = "filter.talking-pair"; i.name = "Talking Pair"; i.category = "Filter"; i.reference = "Electro-Harmonix Bassballs";
    i.note = "Two resonances a fixed distance apart climb together with the level of the note, the way two formants of a voice do, and a switch puts a fuzz in front of them. "
             "Our own design after the published functions; frequencies, resonance and the fuzz are ours. Spread, Resonance, Decay and Lows are additions.";
    i.params = { knob ("response", "Response", 5.0f), toggle ("fuzz", "Distortion", true), { "spread", "Spread", Unit::ratio, 1.6f, 5.0f, 2.9f }, knob ("resonance", "Resonance", 6.0f),
                 logDial ("decay", "Decay", Unit::milliseconds, 40.0f, 1500.0f, 220.0f, true), knob ("lows", "Lows", 6.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    return i;
}

// ------------------------------------------------------------------------------------------
class SplitMotion : public FilterBlock
{
public:
    enum { pOrder, pFrequency, pSense, pResonance, pDrive, pOctave, pMotion, pSpeed, pType, pDirect, pLevel, count };
    explicit SplitMotion (const EffectInfo& info) : FilterBlock (info) {}
    double tailSeconds() const noexcept override { return 0.4; }

private:
    void start() override
    {
        tracker_.prepare (rate()); tracker_.setRange (pitch::NoteRange::bass()); shifter_.prepare (rate()); shifter_.setSpeed (2.0);
        over_.setFactor (rate() > 100000.0 ? 2 : 4); block_.set (rate(), 28.0); watch_.prepare (rate()); watch_.setThreshold (-48.0); up_ = 1.0 - std::exp (-1.0 / (0.005 * rate()));
    }
    void clear() noexcept override
    {
        tracker_.reset(); shifter_.reset(); over_.reset(); block_.reset(); for (auto& f : filter_) f.reset(); watch_.reset();
        env_ = top_ = sway_ = move_ = 0.0; order_ = selected (pOrder); type_ = selected (pType); dip_ = 1.0; std::fill (std::begin (made_), std::end (made_), 0.0); tune();
    }
    bool paired() const noexcept override { return true; }
    void follow() noexcept override {}
    // One voice for both sides: it is a single note that is followed.
    void listen (const double* l, const double* r, int n) noexcept override
    {
        const double drive = dsp::dbToGain (0.5 * value (pDrive)), wet = 0.01 * value (pOctave), back = 1.0 / std::pow (drive, 0.55), step = 1.0 / (0.008 * rate());
        const auto fuzz = [&] (double x) noexcept { return back * block_.high (over_.process (x, [drive] (double v) noexcept { const double u = drive * 3.0 * v + 0.1; return 0.45 * (u / std::sqrt (1.0 + u * u) - 0.0995037190); })); };
        const auto sweep = [&] (double x) noexcept
        {
            const auto o = filter_[0].process (x);
            const double y = type_ == 0 ? filter_[1].process (o.low).low : (type_ == 1 ? 2.0 * o.band / q_ : o.high);
            return peakTrim_ * y;
        };
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.5 * (l[i] + r[i]);
            tracker_.push (x);
            const double a = std::abs (x); top_ = std::max (a, top_ * fall_); env_ += up_ * (top_ - env_);
            if (watch_.process (x)) sway_ = 0.0;
            sway_ += sweepStep_; sway_ -= std::floor (sway_);
            const bool same = order_ == selected (pOrder) && type_ == selected (pType);
            dip_ = std::clamp (dip_ + (same ? step : -step), 0.0, 1.0);
            if (! same && dip_ <= 0.0) { order_ = selected (pOrder); type_ = selected (pType); }
            const double high = shifter_.next (tracker_), both = x + wet * (high - x);
            double y;
            switch (order_)
            {
                case 0:  y = sweep (fuzz (both)); break;                    // Octave > Fuzz > Filter
                case 1:  y = fuzz (1.6 * sweep (both)); break;              // Octave > Filter > Fuzz
                case 2:  y = 0.7 * (sweep (both) + fuzz (x)); break;        // Octave > Filter beside Fuzz
                default: y = sweep (fuzz (x)) + wet * high; break;          // Fuzz > Filter, Octave beside
            }
            made_[(size_t) (place() + i)] = dip_ * y;
        }
    }
    void control() noexcept override
    {
        fall_ = std::exp (-1000.0 / (0.7 * value (pSpeed) * rate())); sweepStep_ = 1000.0 / (value (pSpeed) * rate());
        tune();
    }
    void tune() noexcept
    {
        q_ = 0.8 + 0.09 * value (pResonance);
        const double heard = std::clamp (env_ * 3.2, 0.0, 1.0), sense = 0.045 * value (pSense), sway = 0.5 + 0.5 * std::cos (2.0 * kPi * sway_);
        double octaves = 0.0;
        switch (selected (pMotion)) { case 0: octaves = heard; break; case 1: octaves = -heard; break; default: octaves = sway; break; }
        move_ += 0.25 * (octaves - move_);
        const double hz = std::clamp (value (pFrequency) * std::exp2 (sense * move_), 40.0, 0.4 * rate());
        filter_[0].set (rate(), hz, q_); filter_[1].set (rate(), 1.3 * hz, 0.7071); peakTrim_ = 1.15 / std::pow (q_, 0.2);
    }
    void render (int, const double*, double* out, int n) noexcept override { for (int i = 0; i < n; ++i) out[i] = made_[(size_t) (place() + i)]; }
    Blend blend() const noexcept override { const double g = dsp::dbToGain (value (pLevel)); return { g, 0.01 * g * value (pDirect) }; }

    pitch::Tracker tracker_;
    pitch::MonoVoice shifter_;
    dsp::Oversampler over_;
    dsp::OnePole block_;
    dsp::Svf filter_[2];
    Strikes watch_;
    double made_[kTick] {}, env_ = 0.0, top_ = 0.0, fall_ = 0.99, up_ = 0.1, sway_ = 0.0, sweepStep_ = 0.0, dip_ = 1.0, q_ = 1.0, peakTrim_ = 1.0, move_ = 0.0;
    int order_ = 0, type_ = 0;
};

EffectInfo splitMotion()
{
    EffectInfo i;
    i.id = "filter.split-motion"; i.name = "Split Motion"; i.category = "Filter"; i.reference = "Source Audio Spectrum Intelligent Filter";
    i.note = "Octave above, distortion and a moving filter in one of four orders, with the plain string beside them. The filter follows the pick up or down, or a cycle that starts again with every note. "
             "Our own design after the published functions; orders, filters and ranges are ours.";
    i.params = { choice ("order", "Order", { "Octave > Fuzz > Filter", "Octave > Filter > Fuzz", "Filter + Fuzz", "Filter + Octave" }, 0), logDial ("frequency", "Frequency", Unit::hertz, 60.0f, 4000.0f, 220.0f),
                 percent ("sense", "Sense", 75.0f), percent ("resonance", "Resonance", 50.0f), percent ("drive", "Drive", 45.0f), percent ("octave", "Octave", 45.0f),
                 choice ("motion", "Motion", { "Pick Up", "Pick Down", "Cycle" }, 0), logDial ("speed", "Decay / Rate", Unit::milliseconds, 60.0f, 4000.0f, 350.0f, true),
                 choice ("type", "Filter", { "Low-pass", "Band-pass", "High-pass" }, 0), percent ("direct", "Direct", 50.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    return i;
}
} // namespace

void addBassFilters (Registry& r)
{
    addBlock<CrossSweep> (r, crossSweep());
    addBlock<TalkingPair> (r, talkingPair());
    addBlock<SplitMotion> (r, splitMotion());
}
} // namespace mr::filter
