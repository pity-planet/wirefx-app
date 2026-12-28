#pragma once
// Frame for a pedal with one sweep. Behind its own dials every one of them has the same
// four of ours, Mix, Level, Spread and Note, and hears from here where the sweep stands on
// its side.

#include "Modulation.h"

namespace mr::modulation
{
template <class Voice, class Control>
class SweptPedal : public MonoPedal<Voice, Control>
{
protected:
    struct Extras { int mix, level, spread, notes; };
    SweptPedal (const EffectInfo& i, const Extras& e, int oversampling = 2) : MonoPedal<Voice, Control> (i, oversampling), extras_ (e) {}

    virtual void panel() noexcept = 0;                                // the pedal's own dials; calls speed()
    virtual void start (size_t side, double phase) noexcept = 0;      // after a reset: every lag at its first value
    virtual void move (size_t side, double phase) noexcept = 0;       // once per host sample

    void speed (double knobHz, double lowest, double highest) noexcept { turn_.setHz (this->sweepHz (extras_.notes, knobHz, lowest, highest)); }
    double hertz() const noexcept { return turn_.hz(); }

    void build() override { MonoPedal<Voice, Control>::build(); turn_.prepare (this->fs()); level_.seconds (this->fs(), 0.006); }
    void clear() noexcept override
    {
        MonoPedal<Voice, Control>::clear();
        turn_.reset(); level_.snap (levelTo_);
        for (size_t s = 0; s < 2; ++s) start (s, turn_.at ((double) s * offset_));
    }
    void dials() noexcept override
    {
        const Blend b (this->value (extras_.mix));
        this->to (dry_, b.dry); this->to (wet_, b.wet);
        this->to (this->in_, 1.0); levelTo_ = dsp::dbToGain (this->value (extras_.level));
        offset_ = this->value (extras_.spread) / 360.0;
        panel();
    }
    bool mayLink() const noexcept override { return this->target (extras_.spread) == 0.0f; }
    void beforeBlock (int n) noexcept override { this->followSong (turn_, extras_.notes, n); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s) move (s, turn_.at ((double) s * offset_));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
        // Smoothed once more behind the dial, so that a large step of it begins softly as well.
        this->out_.snap (level_.next (levelTo_));
    }

    Extras extras_;
    Phase turn_;
    Ramp dry_, wet_;
    Lag level_;
    double dryNow_ = 1.0, wetNow_ = 1.0, offset_ = 0.0, levelTo_ = 1.0;
};

// The four of ours, in the order every block has them.
inline void addExtras (std::vector<ParamSpec>& p, float level = 0.0f, float mix = 50.0f)
{
    p.push_back (percent ("mix", "Mix", mix));
    p.push_back (decibels ("level", "Level", -12.0f, 12.0f, level));
    p.push_back (degrees ("spread", "Spread", 0.0f));
    p.push_back (note());
}

// A triangle whose way up takes `up` of the time.
inline double leaning (double p, double up) noexcept { return triangle (p < 0.5 * up ? 0.25 * p / (0.5 * up) : (p < 1.0 - 0.5 * up ? 0.25 + 0.5 * (p - 0.5 * up) / (1.0 - up) : 0.75 + 0.25 * (p - 1.0 + 0.5 * up) / (0.5 * up))); }
} // namespace mr::modulation
