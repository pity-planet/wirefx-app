// A chopper with a choice of pulses and a pattern of four beats, each of them played
// as one to sixteen pulses, held open, muted or left out.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
enum StepKind { muted, skipped, full, firstCount };  // from firstCount on: number of pulses

class StepTremolo : public ModEffect
{
public:
    enum Param { speed, depth, wave, duty, pattern, level, step1, step2, step3, step4, edge, spread, notes };
    enum Wave { square, sineWave, triangleWave, rampUp, rampDown, echo };
    explicit StepTremolo (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.0; }

private:
    void build() override { bar_.prepare (fs()); }
    void clear() noexcept override
    {
        bar_.reset();
        for (size_t s = 0; s < 2; ++s) gain_[s].snap (open (s == 1 ? offset_ : 0.0));
    }
    void dials() noexcept override
    {
        size_ = value (depth) / 100.0; duty_ = value (duty) / 100.0; offset_ = value (spread) / 360.0;
        bow_ = std::log (0.5) / std::log (1.0 - duty_);
        count_ = 0;
        for (int i = 0; i < 4; ++i) if (const int k = picked (step1 + i); k != skipped) steps_[(size_t) count_++] = k;
        if (picked (pattern) == 0) { steps_[0] = firstCount; count_ = 1; }
        if (count_ == 0) { steps_[0] = full; count_ = 1; }        // every step left out: nothing to chop
        bar_.setHz (sweepHz (notes, value (speed), 0.05, 20.0) / count_);
        for (auto& g : gain_) g.rise (fs(), 0.001 * value (edge));
        to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (bar_, notes, n); } // the pattern starts with the song

    // Every pulse is above half its height for the share `duty` of its length.
    double pulse (double p) const noexcept
    {
        switch (picked (wave))
        {
            case square:       return p < duty_ ? 1.0 : 0.0;
            case sineWave:     return 0.5 + 0.5 * sine (bend (p, duty_));
            case triangleWave: return 0.5 + 0.5 * triangle (bend (p, duty_));
            case rampUp:       return std::pow (p, bow_);
            case rampDown:     return std::pow (1.0 - p, bow_);
            default:           break;
        }
        // Four repeats in the time of one pulse, each half as loud as the one before.
        const double q = 4.0 * p;
        const int k = std::min (3, (int) q);
        return q - k < duty_ ? 1.0 / (double) (1 << k) : 0.0;
    }
    double open (double offset) const noexcept
    {
        const double at = bar_.at() * count_;                      // beats since the pattern began
        const int step = std::min (count_ - 1, (int) at), kind = steps_[(size_t) step];
        if (kind == muted) return 0.0;
        if (kind == full) return 1.0;
        return pulse (wrap ((at - step) * (kind - firstCount + 1) + offset));
    }
    void frame (double& l, double& r) noexcept override
    {
        const double level = level_.next(), a = open (0.0), b = offset_ == 0.0 ? a : open (offset_);
        l *= level * (1.0 - size_ * (1.0 - gain_[0].next (a)));
        r *= level * (1.0 - size_ * (1.0 - gain_[1].next (b)));
        bar_.advance();
    }

    Phase bar_;                                                                // one turn is the whole pattern
    std::array<int, 4> steps_ { firstCount, 0, 0, 0 };
    std::array<Edge, 2> gain_;
    Ramp level_;
    int count_ = 1;
    double size_ = 1.0, duty_ = 0.5, bow_ = 1.0, offset_ = 0.0;
};

ParamSpec step (const char* id, const char* name, int def)
{
    return choice (id, name, { "Mute", "Skip", "Full", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16" }, def);
}
} // namespace

void addStepTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.step-tremolo";
    i.name = "Four Step Chopper";
    i.reference = "Lightfoot Labs Goatkeeper";
    i.method = Method::behavioural;
    i.note = "Follows the published step and waveform choices: Speed is the beat, every step lasts one beat, and Skip shortens the pattern. The original offers 1, 2, 3, 4, 6, 8 and 16 pulses and a random step; "
             "here every count up to 16 is there and the random step is not. The pulse shapes are our own, Echo is four fading repeats. Duty, Level, Edge, Spread and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.17f, 16.0f, 2.0f, 0.292f, true),
        percent ("depth", "Depth", 100.0f),
        choice ("wave", "Wave Shape", { "Square", "Sine", "Triangle", "Ramp up", "Ramp down", "Echo" }, 0),
        percentRange ("duty", "Duty", 5.0f, 95.0f, 50.0f),
        onOff ("pattern", "Pattern", false),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        step ("step1", "Step 1", 3),
        step ("step2", "Step 2", 4),
        step ("step3", "Step 3", 5),
        step ("step4", "Step 4", 6),
        { "edge", "Edge", Unit::milliseconds, 0.2f, 20.0f, 2.0f },
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<StepTremolo> (r, i);
}
} // namespace mr::modulation
