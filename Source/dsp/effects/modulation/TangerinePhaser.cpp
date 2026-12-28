// Ten stages, of which a string of light-emitting diodes sweeps the middle six. Four stay
// where they are, and the feedback runs around the last seven only.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct TangerineControl { std::array<double, 3> cell; double regeneration, dry, wet; };

struct TangerineVoice
{
    static constexpr double kFixed = 1.0 / 20.0e3, kBeside = 1.0 / 100.0e3; // resistors at the still and at the swept stages
    static constexpr double kSwing = 3.2;                                 // op-amps on 9 V, resting in the middle

    void prepare (double rate, int)
    {
        *this = TangerineVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 480.0e3 * 10.0e-9));
        output.set (rate, 1.0 / (2.0 * kPi * 153.1e3 * 1.0e-6));
        for (auto& s : stage) s.prepare (rate, 10.0e-9);
    }
    void reset() noexcept { input.reset(); output.reset(); for (auto& s : stage) s.reset(); }
    static double conductance (size_t i, const TangerineControl& c) noexcept { return i < 2 || i > 7 ? kFixed : kBeside + c.cell[(i - 2) / 2]; }
    double run (double x, const TangerineControl& c) noexcept
    {
        const double dry = rail (1.5 * 470.0 / 480.0 * input.high (x), kSwing);
        double y = stage[1].run (stage[0].run (dry, kFixed), kFixed);
        // The ninth stage goes back into the inverting input of the third through 15k, without
        // delay: stages four to nine are taken as one straight line to find where it settles.
        double slope = 1.0, offset = 0.0;
        for (size_t i = 3; i < 9; ++i) { const double g = conductance (i, c), k = stage[i].slope (g); offset = k * offset + stage[i].offset (g); slope *= k; }
        const double g = conductance (2, c), k = c.regeneration, pin = stage[2].pin (y, g);
        stage[2].settle (y, pin);
        y = rail (((2.0 + k) * pin - y - k * offset) / (1.0 + k * slope), kSwing);
        for (size_t i = 3; i < 10; ++i) y = stage[i].run (y, conductance (i, c));
        return output.high (0.5 * 150.0 / 153.1 * (c.dry * dry + c.wet * rail (y, kSwing)));
    }
    dsp::OnePole input, output;
    std::array<AllPass, 10> stage;
};

// Milliamperes through the diodes. A Darlington pair with 20 ohms below it hears the
// oscillator as volts across 6.2k, or across 3.9k beside that when Intensity narrows the
// sweep: exponential at the bottom, straighter at the top.
double lampCurrent (double volts, double rest) noexcept
{
    constexpr double both = 2.0 * circuit::kVt;
    double i = 1.0;
    for (int k = 0; k < 40; ++k) { const double e = both * std::log (i) + 0.020 * (i - 1.0) - (volts - rest); i = std::max (1.0e-4, i - e / (both / i + 0.020)); }
    return i;
}

class TangerinePhaser : public SweptPedal<TangerineVoice, TangerineControl>
{
public:
    enum Param { speed_, intensity, mix, level, spread, notes };
    explicit TangerinePhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.5; }

private:
    static constexpr double kThird = 1.0 / 3.0;
    static constexpr double kLow = 11.8e-6, kHigh = 39.2e-6;     // amperes the oscillator sends down
    static constexpr double kWide = 6.2e3, kNarrow = 1.0 / (1.0 / 6.2e3 + 1.0 / 3.9e3), kExtra = 51.0e-6;
    static constexpr double kRest = kWide * 0.5 * (kLow + kHigh); // centre trimmer: 1 mA in the middle of the wide sweep
    static constexpr std::array<double, 3> kSpreadOfCells { 0.0, 0.07, -0.05 }; // three double cells are never the same: a guess

    void build() override
    {
        SweptPedal::build();
        // Data sheet of the double cell: 8k at 1 mA and 1.3k at 10 mA.
        light_.fill (0.0, 0.4, [] (double v) { return std::log (8.0e3) - 0.79 * std::log (lampCurrent (v, kRest)); });
        for (auto& side : cell_) for (auto& c : side) c.prepare (fs(), 0.0035, 0.040, 8.0e3);
        for (auto* l : { &reach_, &extra_, &back_ }) l->seconds (fs(), 0.012);
    }
    void panel() noexcept override
    {
        speed (relaxationHz (4.7e3 + speedPot (500.0e3, value (speed_) / 10.0), 15.0e-6, kThird), 0.05, 20.0);
        const int at = picked (intensity);
        wide_ = at >= 2; regenerates_ = at % 2 == 1;
    }
    double volts (double p) const noexcept { return reach_.value() * (0.5 * (kLow + kHigh) + 0.5 * (kHigh - kLow) * relaxation (p, kThird) + extra_.value()); }
    void clear() noexcept override
    {
        reach_.snap (wide_ ? kWide : kNarrow); extra_.snap (wide_ ? 0.0 : kExtra); back_.snap (regenerates_ ? 10.0 / 15.0 : 0.0);
        SweptPedal::clear();
    }
    void start (size_t s, double p) noexcept override { const double v = light_ (volts (p)); for (size_t i = 0; i < 3; ++i) cell_[s][i].snap (v + kSpreadOfCells[i]); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { reach_.next (wide_ ? kWide : kNarrow); extra_.next (wide_ ? 0.0 : kExtra); back_.next (regenerates_ ? 10.0 / 15.0 : 0.0); }
        const double v = light_ (volts (p));
        for (size_t i = 0; i < 3; ++i) siemens_[s][i] = std::exp (-cell_[s][i].next (v + kSpreadOfCells[i]));
    }
    TangerineControl control (int s) noexcept override { return { siemens_[(size_t) s], back_.value(), dryNow_, wetNow_ }; }

    Curve light_;
    std::array<std::array<LitCell, 3>, 2> cell_;
    std::array<std::array<double, 3>, 2> siemens_ {};
    Lag reach_, extra_, back_;
    bool wide_ = true, regenerates_ = true;
};
} // namespace

void addTangerinePhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tangerine-phaser";
    i.name = "Tangerine Phaser";
    i.reference = "MXR Phase 100";
    i.method = Method::circuit;
    i.note = "Input stage, all ten stages with the still and the swept ones where the drawing has them, the feedback from the ninth to the third, the mixer, the oscillator and the transistor pair that drives the lights follow the published schematic. "
             "Intensity is a switch for two contacts, width of the sweep and feedback; which contact comes first on the panel is not on the drawing. "
             "The photocells follow the data sheet of the usual replacement, the time they take to darken and how much they differ are guesses. Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("speed", "Speed", 4.0f), choice ("intensity", "Intensity", { "1 Narrow", "2 Narrow, Feedback", "3 Wide", "4 Wide, Feedback" }, 3) };
    addExtras (i.params, 0.5f);
    addBlock<TangerinePhaser> (r, i);
}
} // namespace mr::modulation
