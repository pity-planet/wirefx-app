// Six photocells around one light: the single phasor with rate, depth and feedback.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
void singleSum (Net& n)
{
    n.input ("in");            n.input ("plus");
    n.R ("in", "m", 4.7e3);    n.R ("m", "o", 4.7e3);      n.C ("m", "o", 1.0e-9);
    n.opamp ("plus", "m", "o");
    n.output ("o");
}
struct SinglePot { int low, high; };
// Last stage, buffered input -> jack, voltage at the + input of the first stage.
SinglePot singleOutput (Net& n)
{
    n.input ("last");          n.input ("dry");
    n.C ("last", "a", 0.47e-6);
    SinglePot p;
    p.high = n.variable ("a", "k", 5.0e3);
    p.low  = n.variable ("k", "0", 5.0e3);
    n.R ("k", "p", 8.2e3);     n.R ("p", "0", 4.7e3);      n.C ("p", "0", 3.3e-9);
    n.C ("dry", "b", 1.0e-6);  n.R ("b", "q", 10.0e3);     n.R ("q", "0", 8.2e3);
    n.R ("a", "m", 10.0e3);    n.R ("m", "z", 8.2e3);      n.C ("m", "z", 820.0e-12);
    n.opamp ("q", "m", "z");
    n.C ("z", "y", 10.0e-6);   n.R ("y", "0", 100.0e3);
    n.output ("y");            n.output ("p");
    return p;
}

struct SingleControl { double siemens, dry, wet; };

struct SingleVoice
{
    static constexpr double kSwing = 10.0;                    // supplies of 11 V
    // Six cells in one can around one light. How evenly it reaches them is a guess.
    static constexpr std::array<double, 6> kLight { 1.08, 0.93, 1.02, 0.88, 1.05, 0.97 };

    void prepare (double rate, int)
    {
        *this = SingleVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 390.0e3 * 47.0e-9));
        singleSum (sum); pot = singleOutput (back); singleOutput (jack);
        [[maybe_unused]] const bool ok = sum.prepare (rate) && back.prepare (rate) && jack.prepare (rate);
        assert (ok);
        for (auto& s : stage) s.prepare (rate, 6.8e-9);
    }
    void reset() noexcept { input.reset(); sum.reset(); back.reset(); jack.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const SingleControl& c) noexcept
    {
        const double dry = input.high (x);
        std::array<double, 6> g;
        double slope = 1.0, offset = 0.0;
        for (size_t i = 0; i < 6; ++i) { g[i] = 1.0 / 220.0e3 + kLight[i] * c.siemens; const double k = stage[i].slope (g[i]); offset = k * offset + stage[i].offset (g[i]); slope *= k; }
        const double plus = back.held (1) + back.direct (1, 1) * dry, loop = back.direct (1, 0), into = sum.direct (0, 1);
        double y = rail ((sum.held (0) + sum.direct (0, 0) * dry + into * (plus + loop * offset)) / (1.0 - into * loop * slope), kSwing);
        for (size_t i = 0; i < 6; ++i) y = stage[i].run (y, g[i]);
        const double a[2] { y, dry }, b[2] { c.wet * y, c.dry * dry };
        back.processAll (a); jack.processAll (b);
        const double u[2] { dry, back.out (1) };
        sum.processAll (u);
        return rail (jack.out (0), kSwing);
    }
    dsp::OnePole input;
    Net sum, back, jack;
    SinglePot pot {};
    std::array<AllPass, 6> stage;
};

// Resistance of the cells against the voltage at the wiper of DEPTH. The driver adds the
// trimmer's share, and a diode in its divider lets the current grow faster at the top.
double singleOhms (double wiper) noexcept
{
    constexpr double sum = 1.0 / 68.0e3 + 1.0 / 47.0e3 + 1.0 / 3.6e3, trimmer = 6.5 * 47.0 / 68.0; // set to go out just at the bottom
    const double v = std::max (0.0, (wiper / 68.0e3 + trimmer / 47.0e3) / sum);
    double i = 0.0;                                           // through 10k and a diode
    for (int k = 0; k < 40; ++k)
    {
        const double d = 1.752 * circuit::kVt, s = i + 2.52e-9, error = d * std::log (s / 2.52e-9) + 10.0e3 * i - v;
        i = std::max (0.0, i - error / (d / s + 10.0e3));
    }
    const double lamp = (v * (1.0 + 220.0 / 68.0) + 220.0e3 * i) / (330.0 + 500.0);
    return std::min (2.0e6, 4.0e3 * std::pow (7.4e-3 / std::max (lamp, 1.0e-6), 0.9));
}

class SingleTowerPhaser : public SweptPedal<SingleVoice, SingleControl>
{
public:
    enum Param { rate_, depth, feedback, mix, level, spread, notes };
    explicit SingleTowerPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    void build() override
    {
        SweptPedal::build();
        light_.fill (-7.0, 7.0, [] (double v) { return std::log (singleOhms (v)); });
        for (auto& c : cell_) c.prepare (fs(), 0.004, 0.018, 10.0e3);
        for (auto& s : size_) s.seconds (fs(), 0.010);
    }
    void panel() noexcept override
    {
        const double share = potShare (25.0e3 * taperFraction (Taper::audio, value (rate_) / 10.0) + 120.0, 25.12e3, 39.0e3);
        speed (integratorHz (68.0e3, 47.0e3, share, 39.0e3, 0.47e-6), 0.05, 20.0);
        reach_ = 6.5 * (value (depth) * 1.0e3 + 560.0) / 10.56e3;
        const double k = value (feedback) / 10.0;
        for (auto& v : voice_) for (Net* n : { &v.back, &v.jack }) { n->set (v.pot.low, 10.0e3 * k + 1.0); n->set (v.pot.high, 10.0e3 * (1.0 - k) + 1.0); }
    }
    void start (size_t s, double p) noexcept override { size_[s].snap (reach_); cell_[s].snap (light_ (reach_ * triangle (p))); siemens_[s] = std::exp (-cell_[s].logOhms()); }
    void move (size_t s, double p) noexcept override { siemens_[s] = std::exp (-cell_[s].next (light_ (size_[s].next (reach_) * triangle (p)))); }
    SingleControl control (int s) noexcept override { return { siemens_[(size_t) s], dryNow_, wetNow_ }; }

    Curve light_;
    std::array<LitCell, 2> cell_;
    std::array<Lag, 2> size_;
    std::array<double, 2> siemens_ {};
    double reach_ = 6.5;
};
} // namespace

void addSingleTowerPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.single-tower-phaser";
    i.name = "Single Tower Phaser";
    i.reference = "Musitronics Mu-Tron Phasor II";
    i.method = Method::circuit;
    i.note = "Buffer, summing stage, six stages, feedback, output stage, oscillator and the bent curve of the light's driver follow the factory drawing of 1976 and a published build of it. "
             "The stages are those of one half of the double phaser; the output stage, the driver and the light are its own. "
             "Resistance, reaction time and unevenness of the six cells in their can are guesses. Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("rate", "Rate", 4.0f), knob ("depth", "Depth", 8.0f), knob ("feedback", "Feedback", 4.0f) };
    addExtras (i.params, -1.5f);
    addBlock<SingleTowerPhaser> (r, i);
}
} // namespace mr::modulation
