// The digital phaser with seven kinds: four, eight and ten stages in one loop, twelve as two loops of six behind each
// other, two that only ever fall or rise, and one that jumps. The one loop of 4, 8 and 10 is solved as that of the Studio Phaser is (StudioPhaser.cpp); the twelve, Fall and
// Rise with two chains that take over from each other, Step and the ceiling inside the loop are of this pedal alone.
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
// Even number of first-order all-pass stages that share one corner, with the way back around them solved in the same
// sample. The way back leaves out the lowest tones: the bass of the instrument is not what resonates.
template <int Most>
struct Ring
{
    void reset() noexcept { s.fill (0.0); low = 0.0; }
    // Returns what enters the stages and what leaves them.
    struct Out { double in, turned; };
    Out run (double x, int stages, double k, double back, double bass) noexcept
    {
        const double a = 2.0 * k - 1.0, b = 2.0 * (1.0 - k);
        double slope = 1.0, rest = 0.0;
        for (int i = 0; i < stages; ++i) { rest = a * rest + b * s[(size_t) i]; slope *= a; }
        // turned = slope * in + rest; in = ceiling (x + back * (1 - bass) * (turned - low))
        const double r = back * (1.0 - bass);
        const double in = held ((x + r * (rest - low)) / (1.0 - r * slope));
        double v = in;
        for (int i = 0; i < stages; ++i) { const double y = k * v + (1.0 - k) * s[(size_t) i], out = 2.0 * y - v; s[(size_t) i] = 2.0 * y - s[(size_t) i] + 1.0e-30; v = out; }
        const double l = bass * v + (1.0 - bass) * low;
        low = 2.0 * l - low + 1.0e-30;
        return { in, v };
    }
    // Full scale of the converters, which a resonance may reach: the manual warns of it.
    static double held (double v) noexcept
    {
        constexpr double kFull = 4.5, kKnee = 3.0;
        const double size = std::abs (v);
        return size <= kKnee ? v : std::copysign (kKnee + (kFull - kKnee) * soft ((size - kKnee) / (kFull - kKnee)), v);
    }
    std::array<double, Most> s {};
    double low = 0.0;
};

enum Kind { four, eight, ten, twelve, fall, rise, step };

struct JuniperControl { int kind; double k, k2, part, back, bass, dry, wet; };

struct JuniperVoice
{
    void prepare (double, int) { reset(); }
    void reset() noexcept { one.reset(); two.reset(); }
    double run (double x, const JuniperControl& c) noexcept
    {
        if (c.kind == fall || c.kind == rise)
        {
            // Two chains half a turn apart. Each travels the whole way in one direction and is silent when it jumps back.
            const auto a = one.run (x, 10, c.k, c.back, c.bass), b = two.run (x, 10, c.k2, c.back, c.bass);
            const double other = 1.0 - c.part;
            return c.dry * (c.part * a.in + other * b.in) + c.wet * (c.part * a.turned + other * b.turned);
        }
        if (c.kind == twelve)
        {
            // Two phasers of six in a row, each with its own sum and its own way back.
            const auto a = one.run (x, 6, c.k, c.back, c.bass);
            const auto b = two.run (0.72 * (c.dry * a.in + c.wet * a.turned), 6, c.k, c.back, c.bass);
            return 0.95 * (c.dry * b.in + c.wet * b.turned);
        }
        const auto a = one.run (x, c.kind == four ? 4 : (c.kind == eight ? 8 : 10), c.k, c.back, c.bass);
        return c.dry * a.in + c.wet * a.turned;
    }
    Ring<10> one, two;
};

class JuniperPhaser : public SweptPedal<JuniperVoice, JuniperControl>
{
public:
    enum Param { rate_, depth, res, stage, mix, level, spread, notes };
    explicit JuniperPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.5; }

private:
    void build() override { SweptPedal::build(); for (auto& a : at_) a.seconds (fs(), 0.004); way_.seconds (fs(), 0.012); }
    void panel() noexcept override
    {
        kind_ = (Kind) picked (stage);
        // The manual gives 0.2 to 16 seconds for one turn, and a filter that stands still with RATE all the way down.
        const double knob = value (rate_), hz = std::exp (std::log (1.0 / 16.0) + std::log (16.0 / 0.2) * knob / 10.0);
        speed (knob < 0.05 ? 0.0 : hz, 1.0 / 16.0, 5.0);
        reach_ = value (depth) / 10.0;
        const double r = value (res) / 10.0;
        // More stages turn faster past their corner and howl more readily.
        constexpr double most[] { 0.90, 0.88, 0.86, 0.80, 0.84, 0.84, 0.88 };
        back_ = most[kind_] * r;
        // A resonance gives what it takes from the rest: about even in loudness from end to end.
        trim_ = (kind_ == twelve ? 0.66 : 0.62) * std::pow (1.0 - back_ * back_, 0.35);
    }
    // Hertz at the bottom of the way and its length in octaves. The lowest notch lies near 100 Hz at the bottom of every kind, above the root of a guitar chord and clear of a bass string.
    struct Range { double low, octaves; };
    Range range() const noexcept
    {
        constexpr Range r[] { { 250.0, 3.7 }, { 500.0, 3.3 }, { 650.0, 3.2 }, { 400.0, 3.5 }, { 220.0, 6.0 }, { 220.0, 6.0 }, { 500.0, 3.6 } };
        return r[kind_];
    }
    double height (size_t s, double p) noexcept
    {
        if (kind_ == fall) return 1.0 - p;
        if (kind_ == rise) return p;
        if (kind_ == step)
        {
            // Eight places in a turn, each drawn anew: the same row of numbers after every start.
            const int place = std::min (7, (int) (8.0 * p));
            if (place != place_[s]) { place_[s] = place; drawn_[s] = 0.5 + 0.5 * dice_[s].next(); }
            return reach_ * drawn_[s];
        }
        return reach_ * (0.5 - 0.5 * std::cos (2.0 * kPi * p));               // starts at the lowest place, as the manual has it
    }
    double corner (double octaves) const noexcept { const double g = std::tan (kPi * std::min (range().low * std::exp2 (octaves), 0.45 * rate()) / rate()); return g / (1.0 + g); }
    void start (size_t s, double p) noexcept override { place_[s] = -1; dice_[s] = dsp::Noise (0x9E37u); drawn_[s] = 0.5; at_[s].snap (height (s, p)); way_.snap (reach_); backNow_.snap (back_); trimNow_.snap (trim_); move (s, p); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { way_.next (reach_); backNow_.next (back_, 0.002 * fs()); trimNow_.next (trim_, 0.002 * fs()); }
        const double h = height (s, p);
        if (kind_ == fall || kind_ == rise)
        {
            // One way of six octaves; the second chain is half of it away. DEPTH is how deep the notches go, and at MIN a little is left.
            const double other = h < 0.5 ? h + 0.5 : h - 0.5;
            k_[s] = corner (range().octaves * h); k2_[s] = corner (range().octaves * other);
            part_[s] = 0.5 - 0.5 * std::cos (2.0 * kPi * h);
            return;
        }
        k_[s] = corner (range().octaves * (kind_ == step ? at_[s].next (h) : (at_[s].snap (h), h)));
        part_[s] = 1.0;
    }
    JuniperControl control (int s) noexcept override
    {
        const size_t i = (size_t) s;
        const double deep = kind_ == fall || kind_ == rise ? 0.35 + 0.65 * way_.value() : 1.0, t = trimNow_.value();
        return { kind_, k_[i], k2_[i], part_[i], backNow_.value(), bass_, t * dryNow_, t * wetNow_ * deep };
    }
    void clear() noexcept override { bass_ = 2.0 * kPi * 90.0 / rate(); bass_ = 0.5 * bass_ / (1.0 + 0.5 * bass_); SweptPedal::clear(); }

    // Follows a dial within two milliseconds, however far it is thrown.
    struct Ease { double v = 0.0; void snap (double x) noexcept { v = x; } void next (double x, double samples) noexcept { v += (x - v) / samples; } double value() const noexcept { return v; } };

    Kind kind_ = four;
    std::array<Lag, 2> at_;
    Lag way_;
    Ease backNow_, trimNow_;
    std::array<dsp::Noise, 2> dice_;
    std::array<int, 2> place_ { -1, -1 };
    std::array<double, 2> drawn_ { 0.5, 0.5 }, k_ { 0.1, 0.1 }, k2_ { 0.1, 0.1 }, part_ { 1.0, 1.0 };
    double reach_ = 0.5, back_ = 0.0, trim_ = 0.6, bass_ = 0.006;
};
} // namespace

void addJuniperPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.juniper-phaser";
    i.name = "Juniper Phaser";
    i.reference = "BOSS PH-3 Phase Shifter";
    i.method = Method::behavioural;
    i.note = "All seven kinds of the STAGE switch from the owner's manual, pages 8 to 16 and the settings on 20 and 21: 4, 8 and 10 stages, 12 as two phasers of six in a row, Fall, Rise and Step. "
             "From there as well: one turn takes 0.2 to 16 seconds, the filter stands still with Rate or Depth at MIN, except that Fall and Rise go on, a turn starts at the lowest place, and Res can be driven until it distorts. "
             "The program inside is not published. Fall and Rise are made here with two chains half a turn apart that take over from each other, Step draws eight places in a turn; the range of the sweep, the strength of the resonance and its lower end at 90 Hz are ours. "
             "Mix, Level, Spread and Note are additions; Note stands for the tempo that the original takes from its pedal.";
    i.params = {
        speedKnob ("rate", "Rate", 4.5f),
        knob ("depth", "Depth", 7.0f),
        knob ("res", "Res", 3.0f),
        choice ("stage", "Stage", { "4", "8", "10", "12", "Fall", "Rise", "Step" }, 1),
    };
    addExtras (i.params, 0.8f);
    addBlock<JuniperPhaser> (r, i);
}
} // namespace mr::modulation
