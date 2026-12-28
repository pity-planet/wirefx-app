// Two six-stage photocell phasers with two sweep generators: in series, side by
// side, or each with an input of its own.
#include "PhaserVoices.h"

namespace mr::modulation
{
namespace networks
{
void towerSum (Net& n)
{
    n.input ("in");            n.input ("plus");
    n.R ("in", "m", 4.7e3);    n.R ("m", "o", 4.7e3);      n.C ("m", "o", 1.0e-9);
    n.opamp ("plus", "m", "o");
    n.output ("o");
}

TowerMix towerOutput (Net& n)
{
    n.input ("in");            n.input ("dry");
    TowerMix t;
    n.C ("in", "a", 0.47e-6);
    t.feedback.high = n.variable ("a", "k", 5.0e3);
    t.feedback.low  = n.variable ("k", "0", 5.0e3);
    n.R ("k", "p", 6.2e3);     n.R ("p", "0", 4.7e3);      n.C ("p", "0", 3.3e-9);
    n.R ("a", "m", 4.7e3);     n.R ("m", "z", 4.7e3);      n.C ("m", "z", 1.0e-9);
    n.opamp ("0", "m", "z");
    n.C ("z", "y", 0.15e-6);
    t.wet = n.variable ("y", "o", 12.0e3);  // 4.7k and the trimmer, set to match the direct side
    t.dry = n.variable ("dry", "o", 12.0e3);
    n.C ("o", "0", 470.0e-12);
    n.output ("o");            n.output ("p");
    return t;
}
} // namespace networks

namespace
{
// Resistance of the cells against the sweep voltage at the driver, worked out from
// its parts: the diode in the feedback divider makes the current grow faster and
// faster, so that the sweep sounds even.
double steadyOhms (double sweep) noexcept
{
    constexpr double toPlus = (1.0 / 47.0e3) / (2.0 / 47.0e3 + 1.0 / 3.9e3);
    const double v = std::max (0.0, toPlus * (sweep + 5.44));        // offset trimmer: just alight at the bottom
    double i = 0.0;                                                   // through 10k and a diode
    for (int k = 0; k < 40; ++k)
    {
        const double d = 1.752 * circuit::kVt, s = i + 2.52e-9, error = d * std::log (s / 2.52e-9) + 10.0e3 * i - v;
        i = std::max (0.0, i - error / (d / s + 10.0e3));
    }
    const double lamp = (v * (1.0 + 220.0e3 / 68.0e3) + 220.0e3 * i) / (220.0 + 500.0); // amperes in the light
    return std::min (1.0e6, 3.0e3 * std::pow (13.5e-3 / std::max (lamp, 1.0e-6), 1.05)); // cells: an assumed power law
}

class TwoTowerPhaser : public ModEffect
{
public:
    enum Param { rateA, depthA, feedbackA, depthB, feedbackB, routing, rateB, shapeA, shapeB, sourceB, sync, pedal, mix, notesA, notesB, level };
    using ModEffect::ModEffect;

private:
    void build() override
    {
        over_.enable (factor() > 1);
        for (size_t t = 0; t < 2; ++t)
        {
            tower_[t].prepare (rate());
            cell_[t].prepare (fs(), 0.003, 0.025);
            turn_[t].prepare (fs());
            corner_[t].seconds (fs(), 10.0e3 * 2.2e-6);
        }
        light_.fill (-6.0, 6.0, [] (double v) { return std::log (steadyOhms (v)); });
    }
    void clear() noexcept override
    {
        over_.reset();
        for (size_t t = 0; t < 2; ++t) { tower_[t].reset(); turn_[t].reset(); corner_[t].snap (0.0); }
        for (size_t t = 0; t < 2; ++t) cell_[t].snap (std::exp (light_ (steer (t))));
        routed_ = picked (routing); fade_ = 1.0;
    }
    void dials() noexcept override
    {
        for (int t = 0; t < 2; ++t)
        {
            // 68k / 47k size the triangle; the pot passes on a part of the square. Its
            // taper is not on the drawing: audio puts the slow speeds in reach.
            const double share = potShare (25.0e3 * taperFraction (Taper::audio, value (t == 0 ? rateA : rateB) / 10.0) + 120.0, 25.12e3, 39.0e3);
            turn_[(size_t) t].setHz (sweepHz (t == 0 ? notesA : notesB, integratorHz (68.0e3, 47.0e3, share, 39.0e3, 0.47e-6), 0.05, 20.0));
            size_[(size_t) t] = (value (t == 0 ? depthA : depthB) * 1.0e3 + 560.0) / 10.56e3;
            const double k = value (t == 0 ? feedbackA : feedbackB) / 10.0;
            Tower& w = tower_[(size_t) t];
            w.mix.set (w.parts.feedback.low, 10.0e3 * k + 1.0); w.mix.set (w.parts.feedback.high, 10.0e3 * (1.0 - k) + 1.0);
            const Blend b (value (mix));
            w.mix.set (w.parts.wet, 12.0e3 / std::max (b.wet, 1.0e-7)); w.mix.set (w.parts.dry, 12.0e3 / std::max (b.dry, 1.0e-7));
        }
        foot_ = value (pedal) / 50.0 - 1.0;
        to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_[0], notesA, n); followSong (turn_[1], notesB, n); }

    // Volts at the lamp driver of phasor t: triangles and squares of 9.3 V, halved.
    double generator (size_t g) noexcept
    {
        const double p = turn_[g].at(), square = corner_[g].next (p < 0.5 ? 1.0 : -1.0);
        return picked (g == 0 ? shapeA : shapeB) == 1 ? square : triangle (p);
    }
    double steer (size_t t) noexcept
    {
        if (t == 0) { wave_[0] = generator (0); wave_[1] = generator (1); return 4.67 * size_[0] * wave_[0]; }
        const double v = picked (sourceB) == 2 ? foot_ : wave_[(size_t) picked (sourceB)];
        return 4.67 * size_[1] * (picked (sync) == 1 ? -v : v);
    }
    void frame (double& l, double& r) noexcept override
    {
        double g[2];
        for (size_t t = 0; t < 2; ++t) g[t] = 1.0 / 220.0e3 + 1.0 / cell_[t].next (std::exp (light_ (steer (t))));
        for (auto& p : turn_) p.advance();
        // Rewiring changes what the towers hear at once: do it in silence.
        const bool waiting = routed_ != picked (routing);
        fade_ = std::clamp (fade_ + (waiting ? -1.0 : 1.0) / (0.004 * fs()), 0.0, 1.0);
        if (waiting && fade_ == 0.0) routed_ = picked (routing);
        over_.process (l, r, [&] (double& a, double& b) noexcept
        {
            const double both = 0.5 * (a + b);
            if (routed_ == 0)      a = b = tower_[1].run (tower_[0].run (both, g[0]), g[1]);
            else if (routed_ == 1) { a = tower_[0].run (both, g[0]); b = tower_[1].run (both, g[1]); }
            else                   { a = tower_[0].run (a, g[0]); b = tower_[1].run (b, g[1]); }
        });
        const double out = level_.next() * fade_;
        l *= out; r *= out;
    }

    StereoOversampler over_;
    std::array<Tower, 2> tower_;
    std::array<Photocell, 2> cell_;
    std::array<Phase, 2> turn_;
    std::array<Lag, 2> corner_;
    std::array<double, 2> size_ { 1.0, 1.0 }, wave_ {};
    Curve light_;
    Ramp level_;
    double foot_ = 0.0, fade_ = 1.0;
    int routed_ = 0;
};
} // namespace

void addTwoTowerPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.two-tower-phaser";
    i.name = "Two Tower Phaser";
    i.reference = "Musitronics Mu-Tron Bi-Phase";
    i.method = Method::circuit;
    i.note = "Phase stages, feedback, mixer, generators and the curve of the lamp driver follow the factory drawings. "
             "The photocells are a power law from 3k to 150k with assumed reaction times, and the rate pots are taken as audio taper; the drawing names neither. "
             "Series sends the output of phasor B to both sides, Parallel gives A left and B right, Dual Input also feeds them from left and right. Mix, Level and both Notes are additions.";
    i.params = {
        speedKnob ("rateA", "Rate A", 3.0f),
        knob ("depthA", "Depth A", 8.0f, 1.0f),
        knob ("feedbackA", "Feedback A", 3.0f),
        knob ("depthB", "Depth B", 8.0f, 1.0f),
        knob ("feedbackB", "Feedback B", 3.0f),
        choice ("routing", "Routing", { "Series", "Parallel", "Dual Input" }, 0),
        speedKnob ("rateB", "Rate B", 4.0f),
        choice ("shapeA", "Shape A", { "Sine", "Square" }, 0),
        choice ("shapeB", "Shape B", { "Sine", "Square" }, 0),
        choice ("sourceB", "Source B", { "Generator 1", "Generator 2", "Pedal" }, 0),
        choice ("sync", "Sweep Sync", { "Normal", "Reverse" }, 0),
        percent ("pedal", "Pedal", 50.0f),
        percent ("mix", "Mix", 50.0f),
        note ("noteA", "Note A"),
        note ("noteB", "Note B"),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
    };
    addBlock<TwoTowerPhaser> (r, i);
}
} // namespace mr::modulation
