// Two lights with a clock of their own, each on every other one of four stages: two waves that
// run into each other and never repeat.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct CrossedControl { std::array<double, 2> siemens; double colour, dry, wet; };

struct CrossedVoice
{
    static constexpr double kFarads = 10.0e-9, kSwing = 3.5;

    void prepare (double rate, int) { *this = CrossedVoice(); input.set (rate, 10.0); for (auto& s : stage) s.prepare (rate, kFarads); }
    void reset() noexcept { input.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const CrossedControl& c) noexcept
    {
        const double in = input.high (x);
        double slope = 1.0, offset = 0.0;
        for (size_t i = 0; i < 4; ++i) { const double g = c.siemens[i & 1], k = stage[i].slope (g); offset = k * offset + stage[i].offset (g); slope *= k; }
        // Fed back upside down: the two peaks stand where the first and the second notch would.
        double y = rail ((in - c.colour * offset) / (1.0 + c.colour * slope), kSwing);
        for (size_t i = 0; i < 4; ++i) y = stage[i].run (y, c.siemens[i & 1]);
        return rail (c.dry * in + c.wet * y, kSwing);
    }
    dsp::OnePole input;
    std::array<AllPass, 4> stage;
};

class CrossedLampsPhaser : public ModEffect
{
public:
    enum Param { blend, colour, high, low, rate1, rate2, second, mode, level, spread, notes, notes2 };
    explicit CrossedLampsPhaser (const EffectInfo& i) : ModEffect (i) {}

private:
    void build() override
    {
        for (int s = 0; s < 2; ++s) { voice_[(size_t) s].prepare (rate(), s); over_[(size_t) s].setFactor (factor()); }
        for (auto& t : turn_) t.prepare (fs());
        for (auto& side : cell_) for (auto& c : side) c.prepare (fs(), 0.004, 0.012, 20.0e3);
        for (auto* l : { &lowNow_, &highNow_, &colourNow_, &join_, &alone_ }) l->seconds (fs(), 0.015);
    }
    void clear() noexcept override
    {
        for (auto& v : voice_) v.reset(); for (auto& o : over_) o.reset(); for (auto& t : turn_) t.reset();
        lowNow_.snap (low_); highNow_.snap (high_); colourNow_.snap (colour_); join_.snap (own_); alone_.snap (vibrato_);
        for (size_t s = 0; s < 2; ++s) for (size_t k = 0; k < 2; ++k) cell_[s][k].snap (light (s, k));
    }
    void unlink() noexcept override { voice_[1] = voice_[0]; over_[1] = over_[0]; }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void beforeBlock (int n) noexcept override { followSong (turn_[0], notes, n); followSong (turn_[1], notes2, n); }
    void dials() noexcept override
    {
        const auto hz = [] (double knob) { return 0.06 * std::pow (400.0, knob / 10.0); };   // 17 s to 24 Hz
        turn_[0].setHz (sweepHz (notes, hz (value (rate1)), 0.05, 20.0));
        turn_[1].setHz (sweepHz (notes2, hz (value (rate2)), 0.05, 20.0));
        // Ends of the sweep as logarithms of a frequency; the upper one cannot fall below the lower.
        low_ = std::log (60.0 * std::pow (12.0, value (low) / 10.0));
        high_ = std::max (low_, std::log (300.0 * std::pow (30.0, value (high) / 10.0)));
        colour_ = 0.085 * value (colour); own_ = picked (second) == 1 ? 1.0 : 0.0;
        const Blend b (value (blend));
        vibrato_ = picked (mode) == 1 ? 1.0 : 0.0;
        to (dry_, b.dry); to (wet_, b.wet); to (out_, dsp::dbToGain (value (level)));
        offset_ = value (spread) / 360.0;
    }
    // Where the cells of lamp k would settle: a sine that dwells at both ends of its light.
    double light (size_t side, size_t k) const noexcept
    {
        const double first = turn_[0].at ((double) side * offset_), own = turn_[1].at ((double) side * offset_);
        const double wave = k == 0 ? sine (first) : sine (first) + join_.value() * (sine (own) - sine (first));
        const double v = 0.5 + 0.5 * wave, f = lowNow_.value() + (highNow_.value() - lowNow_.value()) * v;
        return -f - std::log (2.0 * kPi * CrossedVoice::kFarads);
    }
    void frame (double& l, double& r) noexcept override
    {
        lowNow_.next (low_); highNow_.next (high_); colourNow_.next (colour_); join_.next (own_);
        std::array<CrossedControl, 2> c;
        const double only = alone_.next (vibrato_), dry = dry_.next() * (1.0 - only), w = wet_.next(), wet = w + only * (1.0 - w), out = out_.next();
        for (size_t s = 0; s < 2; ++s)
        {
            for (size_t k = 0; k < 2; ++k) c[s].siemens[k] = std::exp (-cell_[s][k].next (light (s, k)));
            c[s].colour = colourNow_.value(); c[s].dry = dry; c[s].wet = wet;
        }
        for (auto& t : turn_) t.advance();
        l = out * over_[0].process (l, [&] (double x) noexcept { return voice_[0].run (x, c[0]); });
        r = linked() ? l : out * over_[1].process (r, [&] (double x) noexcept { return voice_[1].run (x, c[1]); });
    }

    std::array<CrossedVoice, 2> voice_;
    std::array<dsp::Oversampler, 2> over_;
    std::array<Phase, 2> turn_;
    std::array<std::array<LitCell, 2>, 2> cell_;
    Lag lowNow_, highNow_, colourNow_, join_, alone_;
    Ramp dry_, wet_, out_;
    double low_ = 5.0, high_ = 8.0, colour_ = 0.0, own_ = 1.0, vibrato_ = 0.0, offset_ = 0.0;
};
} // namespace

void addCrossedLampsPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.crossed-lamps-phaser";
    i.name = "Crossed Lamps Phaser";
    i.reference = "Lovetone Doppelganger";
    i.method = Method::behavioural;
    i.note = "No schematic was found. Published are four stages with two notches, two oscillators of which the second can be switched off, Blend, Colour as feedback, a high and a low span for the sweep, and vibrato without the dry sound. "
             "The rest is ours: each oscillator lights the photocells of two stages, the second pair falls in with the first when it is off, corners from 60 Hz to 9 kHz, 17 seconds to 24 Hz, sine waves, and cells that darken slower than they brighten. "
             "Blend does nothing in Vibrato. Level, Spread and both Notes are additions.";
    i.params = {
        percent ("blend", "Blend", 50.0f),
        knob ("colour", "Colour", 4.0f),
        knob ("high", "High Span", 6.0f),
        knob ("low", "Low Span", 4.0f),
        speedKnob ("rate1", "Rate 1", 3.5f),
        speedKnob ("rate2", "Rate 2", 5.0f),
        choice ("second", "LFO 2", { "Off", "On" }, 1),
        choice ("mode", "Mode", { "Phase", "Vibrato" }, 0),
        decibels ("level", "Level", -12.0f, 12.0f, -3.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
        note ("note2", "Note 2"),
    };
    addBlock<CrossedLampsPhaser> (r, i);
}
} // namespace mr::modulation
