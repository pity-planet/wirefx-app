// Four stages at half the level, with straightened transistors and a resonance control: the
// clean, green one.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct CloverPot { int low, high; };
// Input and last stage -> the point the stages hang on. The pot is RES.
CloverPot cloverSum (Net& n)
{
    n.input ("in");            n.input ("wet");
    n.C ("in", "a", 1.0e-6);   n.R ("a", "m", 47.0e3);     n.R ("m", "o", 47.0e3);   n.C ("m", "o", 47.0e-12);
    n.C ("wet", "h", 1.0e-6);
    CloverPot p;
    p.high = n.variable ("h", "k", 25.0e3);
    p.low  = n.variable ("k", "0", 25.0e3);
    n.R ("k", "b", 12.0e3);    n.C ("b", "p", 33.0e-9);    n.R ("p", "0", 47.0e3);   n.C ("p", "0", 100.0e-12);
    n.opamp ("p", "m", "o");
    n.output ("o");
    return p;
}
void cloverMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 47.0e3);
    n.input ("wet");           n.R ("wet", "m", 22.0e3);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 47.0e-12);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 1.0e-6);    n.R ("z", "0", 100.0e3);
    n.output ("z");
}

struct CloverControl { double open, dry, wet; };

struct CloverVoice
{
    static constexpr double kBeta = 0.56e-3;                  // 3.5 mA and pinched off at -2.5 V: the middle of its grade
    static constexpr double kFixed = 1.0 / 100.0e3, kUp = 3.3, kDown = 2.9;

    void prepare (double rate, int)
    {
        *this = CloverVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 480.0e3 * 47.0e-9));
        pot = cloverSum (sum); cloverMixer (mixer);
        [[maybe_unused]] const bool ok = sum.prepare (rate) && mixer.prepare (rate);
        assert (ok);
        for (auto& s : stage) s.prepare (rate, 10.0e-9);
    }
    void reset() noexcept { input.reset(); sum.reset(); mixer.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const CloverControl& c) noexcept
    {
        const double in = 470.0 / 480.0 * input.high (x), g = kFixed + BentStage::conductance (kBeta, c.open);
        double slope = 0.5, offset = 0.0;                    // two 1.5k halve what the stages get
        for (auto& s : stage) { const double k = s.slope (g); offset = k * offset + s.offset (g); slope *= k; }
        const double back = sum.direct (0, 1);
        const double p = rail ((sum.held (0) + sum.direct (0, 0) * in + back * offset) / (1.0 - back * slope), kUp, kDown);
        double y = 0.5 * p;
        for (auto& s : stage) y = s.run (y, kFixed, kBeta, c.open);
        sum.process (in, y);
        return rail (mixer.process (c.dry * p, c.wet * y), kUp, kDown);
    }
    dsp::OnePole input;
    Net sum, mixer;
    CloverPot pot {};
    std::array<HalfDrainStage, 4> stage;
};

class CloverPhaser : public SweptPedal<CloverVoice, CloverControl>
{
public:
    enum Param { rate_, depth, res, mix, level, spread, notes };
    explicit CloverPhaser (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    // 150k against 470k: the capacitor swings by 0.87 V to each side. DEPTH stands between 68k
    // and 10k, so a little sweep is left at zero; 2.2M against 1M take two thirds more.
    static constexpr double kDivider = 150.0 / 620.0, kSwing = 0.87 / 3.2, kMost = 110.0 / 178.0;
    static double reach (double knob) noexcept { return kSwing * (10.0 + 10.0 * knob) / 178.0; }

    void build() override { SweptPedal::build(); for (auto& g : gate_) g.seconds (fs(), 40.0e-9 * 770.0e3); size_.seconds (fs(), 0.010); }
    void panel() noexcept override
    {
        speed (relaxationHz (4.7e3 + speedPot (1.0e6, value (rate_) / 10.0), 15.0e-6, kDivider), 0.05, 20.0);
        reach_ = reach (value (depth));
        const double k = value (res) / 10.0;
        for (auto& v : voice_) { v.sum.set (v.pot.low, 50.0e3 * k + 1.0); v.sum.set (v.pot.high, 50.0e3 * (1.0 - k) + 1.0); }
    }
    void clear() noexcept override { size_.snap (reach_); SweptPedal::clear(); }
    double steer (double p) const noexcept { return kSwing * kMost * 1.03 + size_.value() * relaxation (p, kDivider); } // trimmed just not to close
    void start (size_t s, double p) noexcept override { gate_[s].snap (steer (p)); }
    void move (size_t s, double p) noexcept override { if (s == 0) size_.next (reach_); gate_[s].next (steer (p)); }
    CloverControl control (int s) noexcept override { return { gate_[(size_t) s].value(), dryNow_, wetNow_ }; }

    std::array<Lag, 2> gate_;
    Lag size_;
    double reach_ = 0.1;
};
} // namespace

void addCloverPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.clover-phaser";
    i.name = "Clover Phaser";
    i.reference = "BOSS PH-1R";
    i.method = Method::circuit;
    i.note = "Input, the halved level at the stages, four stages with half of the signal on each gate, resonance, mixer and oscillator follow a published trace of the pedal. With Res at 0 it is the older PH-1 on paper. "
             "Not on the trace and taken from data sheets or guessed: the transistors, the Res pot of 50k and the bias trimmer, set so that the channels just stay open. Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("rate", "Rate", 4.5f), knob ("depth", "Depth", 8.0f), knob ("res", "Res", 4.0f) };
    addExtras (i.params, -6.5f);
    addBlock<CloverPhaser> (r, i);
}
} // namespace mr::modulation
