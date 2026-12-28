// Twelve stages of transconductance amplifiers, or six of them, with an oscillator that goes
// on into the notes one can hear.
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
// All-pass out of a low-pass: twice what the capacitor holds, less what comes in. The
// amplifier that charges it gives no more than its bias, which rounds off loud signals.
struct WalnutStage
{
    static constexpr double kRoom = 2.4;                      // volts across the input where it gives no more: a guess
    double held = 0.0;
    void reset() noexcept { held = 0.0; }
    // `g` is the tangent of the corner. For a small signal the output is a straight line in x.
    static double slope (double g) noexcept { return (g - 1.0) / (1.0 + g); }
    double offset (double share) const noexcept { return 2.0 * held * share; }
    // A cubic that ends level: straight for small signals, two thirds of kRoom at the most.
    static double bent (double u) noexcept { const double v = std::clamp (u, -1.0, 1.0); return v * (1.0 - v * v / 3.0); }
    // `share` is 1 / (1 + g): twelve of these run at a time, so none of them divides.
    double run (double x, double g, double share) noexcept
    {
        // Solved as if it were straight, then held to what the amplifier can give.
        const double step = g * kRoom * bent ((x - held) * share * (1.0 / kRoom)), v = held + step;
        held = v + step + 1.0e-30;
        return 2.0 * v - x;
    }
};

struct WalnutControl { double corner, twelve, resonance, dry, wet, drive; };

struct WalnutVoice
{
    void prepare (double rate, int) { *this = WalnutVoice(); scale = kPi / rate; input.set (rate, 12.0); low = std::tan (kPi * 90.0 / rate); low /= 1.0 + low; }
    void reset() noexcept { input.reset(); bass = 0.0; for (auto& s : stage) s.reset(); }
    double run (double x, const WalnutControl& c) noexcept
    {
        const double u = c.drive * input.high (x), in = u >= 0.0 ? 2.6 * soft (u / 2.6) : 3.0 * soft (u / 3.0);
        const double w = std::min (c.corner * scale, 1.45), g = w * (1.0 + w * w * (0.3333 + 0.1333 * w * w)); // tan, near enough
        const double k = WalnutStage::slope (g), part = 1.0 / (1.0 + g);
        const bool all = c.twelve > 1.0e-6;
        double six = 1.0, offset = 0.0;
        for (size_t i = 0; i < 6; ++i) { offset = k * offset + stage[i].offset (part); six *= k; }
        const double half = offset;
        if (all) for (size_t i = 6; i < 12; ++i) offset = k * offset + stage[i].offset (part);
        const double slope = six + c.twelve * (six * six - six), rest = half + c.twelve * (offset - half);
        // What goes back has its bass taken out by one pole: r (v - b), with b following v.
        const double share = c.resonance * (1.0 - low);
        double y = (in - share * (rest - bass)) / (1.0 + share * slope);
        y = 4.0 * soft (y / 4.0);
        for (size_t i = 0; i < 6; ++i) y = stage[i].run (y, g, part);
        const double middle = y;
        if (all) for (size_t i = 6; i < 12; ++i) y = stage[i].run (y, g, part);
        const double out = middle + c.twelve * (y - middle), step = (out - bass) * low, b = bass + step;
        bass = b + step + 1.0e-30;
        return c.dry * in + c.wet * out;
    }
    dsp::OnePole input;
    std::array<WalnutStage, 12> stage;
    double scale = 1.0, low = 0.0, bass = 0.0;
};

class WalnutPhaser : public SweptPedal<WalnutVoice, WalnutControl>
{
public:
    enum Param { amount, sweepKnob, rate_, resonance, stages, range, drive, level, output, mix, spread, notes };
    explicit WalnutPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}

private:
    void build() override { SweptPedal::build(); for (auto* l : { &place_, &reach_, &back_, &twelve_, &drive_, &other_ }) l->seconds (fs(), 0.015); }
    void panel() noexcept override
    {
        // Two ranges out of the published 0.1 to 250 Hz.
        speed ((picked (range) == 0 ? 0.1 : 5.0) * std::pow (50.0, value (rate_) / 10.0), 0.05, 300.0);
        placeTo_ = std::log (70.0) + 0.506 * value (sweepKnob);
        reachTo_ = 0.24 * value (amount);
        backTo_ = 0.088 * value (resonance);
        twelveTo_ = picked (stages) == 1 ? 1.0 : 0.0;
        driveTo_ = 0.35 * std::pow (12.0, value (drive) / 10.0);
        otherTo_ = picked (output) == 1 ? -1.0 : 1.0;
    }
    bool mayLink() const noexcept override { return SweptPedal::mayLink() && target (output) == 0.0f && other_.value() > 0.9999; }
    void clear() noexcept override { place_.snap (placeTo_); reach_.snap (reachTo_); back_.snap (backTo_); twelve_.snap (twelveTo_); drive_.snap (driveTo_); other_.snap (otherTo_); SweptPedal::clear(); }
    void start (size_t s, double p) noexcept override { corner_[s] = std::exp (place_.value() + reach_.value() * triangle (p)); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { place_.next (placeTo_); reach_.next (reachTo_); back_.next (backTo_); twelve_.next (twelveTo_); drive_.next (driveTo_); other_.next (otherTo_); }
        corner_[s] = std::clamp (std::exp (place_.value() + reach_.value() * triangle (p)), 20.0, 18000.0);
    }
    WalnutControl control (int s) noexcept override
    {
        const double after = 1.0 / std::sqrt (drive_.value());
        return { corner_[(size_t) s], twelve_.value(), back_.value(), dryNow_ * after, wetNow_ * after * (s == 0 ? 1.0 : other_.value()), drive_.value() };
    }

    Lag place_, reach_, back_, twelve_, drive_, other_;
    std::array<double, 2> corner_ { 500.0, 500.0 };
    double placeTo_ = 6.0, reachTo_ = 0.0, backTo_ = 0.0, twelveTo_ = 0.0, driveTo_ = 1.0, otherTo_ = 1.0;
};
} // namespace

void addWalnutPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.walnut-phaser";
    i.name = "Walnut Phaser";
    i.reference = "Moog MF-103 12-Stage Phaser";
    i.method = Method::behavioural;
    i.note = "Published are the six or twelve stages with three or six dips, a feedback path for the resonance, a triangle from 0.1 to 250 Hz in two ranges, the knobs and the second output. "
             "The rest is ours: every stage as a transconductance amplifier that rounds off loud signals, corners from 70 Hz to 11 kHz, 3.5 octaves of sweep to each side, a feedback without bass that lifts the ranges between the dips, and a drive stage that leans. "
             "Stereo turns the wet signal over on the right, a guess at what the second output does. Output, Mix, Spread and Note are additions.";
    i.params = {
        knob ("amount", "Amount", 5.0f),
        knob ("sweep", "Sweep", 5.0f),
        speedKnob ("rate", "Rate", 3.5f),
        knob ("resonance", "Resonance", 4.0f),
        choice ("stages", "Stages", { "6", "12" }, 1),
        choice ("range", "LFO Range", { "Lo", "Hi" }, 0),
        knob ("drive", "Drive", 4.2f),
        decibels ("level", "Output Level", -12.0f, 12.0f, -2.5f),
        choice ("output", "Output", { "Mono", "Stereo" }, 0),
        percent ("mix", "Mix", 50.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<WalnutPhaser> (r, i);
}
} // namespace mr::modulation
