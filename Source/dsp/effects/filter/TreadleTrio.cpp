// One treadle with two jobs and a fuzz beside it. Wah and fuzz are two circuits of their own, each solved whole; with the wah off the same
// pot under the same foot is a volume pedal.
#include "../../core/CircuitEffect.h"
#include "../drive/Net.h"
#include "FilterBlock.h"
#include "Network.h"

namespace mr::filter
{
namespace
{
class TreadleTrio final : public FilterBlock
{
public:
    enum Param { position, treadle, fuzz, fuzzLevel, order, least, most, level };
    explicit TreadleTrio (const EffectInfo& i) : FilterBlock (i, 1) { glide (position, 10.0); }
    double tailSeconds() const noexcept override { return 0.6; }

protected:
    void start() override
    {
        // The wah: one transistor with its emitter on ground, the coil from its base to a point that 10 uF hold still, a second transistor that
        // drives the other end of the resonance from the treadle. Its output is halved by two resistors of 100 k before it leaves the box.
        Netlist n; const Transistor first { 1.0e-14, 350.0, 2.0 }, second { 1.0e-14, 300.0, 2.0 };
        n.supply ("vcc", 9.0); n.C ("in", "i1", 10.0e-9); n.R ("i1", "b1", 100.0e3); n.R ("b1", "t", 1.5e3); n.R ("vcc", "c1", 22.0e3); n.npn ("c1", "b1", "0", first);
        n.R ("t", "coil", 40.0); n.L ("coil", "cold", 0.5); n.R ("cold", "0", 100.0e3); n.C ("cold", "0", 10.0e-6); n.R ("c1", "cold", 470.0e3);
        n.C ("c1", "top", 0.22e-6); pot_ = n.pot ("0", "w", "top", 100.0e3); n.C ("w", "b2", 0.22e-6); n.R ("c1", "b2", 470.0e3); n.npn ("vcc", "b2", "e2", second); n.R ("e2", "0", 10.0e3); n.C ("e2", "t", 10.0e-9);
        n.R ("top", "o", 100.0e3); n.R ("o", "0", 100.0e3); n.input ("in"); n.output ("o");
        for (auto& s : side_) { s.wah.prepare (n, 2.0 * rate()); s.over[0].setFactor (2); s.over[1].setFactor (4); }
        // The fuzz: two transistors that hold each other's bias through 150 k, the output taken across the 82 ohms above the second one.
        net_.fineSteps (0.03); net_.compile (R"(
V VA va 0 9;  IN in;  R RI in i 100;  C C1 i b1 100n;  R R1 e2 b1 150k;  C C2 b1 c1 220p;  Q Q1 c1 b1 0 BC109C;  R R2 va c1 10k;
Q Q2 c2 c1 e2 BC169B;  R R3 c2 x 2.2k;  R R4 x va 82;  R R5 e2 0 1k;  C C3 e2 0 10u;  C C4 x o 220n;  P LEVEL 0 out o 500k A;  R R6 out 0 1M;  OUT out;
)", {});
        loud_ = net_.pot ("LEVEL"); net_.prepare (4.0 * rate(), side_[0].fuzz); side_[1].fuzz = side_[0].fuzz;
        for (auto& s : side_) s.rest.set (rate(), 5.0);
    }
    void clear() noexcept override { net_.setPot (loud_, 0.1 * target (fuzzLevel)); net_.settle (side_[0].fuzz); side_[1].fuzz = side_[0].fuzz; for (auto& s : side_) { s.wah.reset(); s.rest.reset(); for (auto& o : s.over) o.reset(); } }
    void follow() noexcept override { side_[1].wah = side_[0].wah; side_[1].fuzz = side_[0].fuzz; side_[1].over = side_[0].over; side_[1].rest = side_[0].rest; }
    void control() noexcept override
    {
        const double way = fresh() ? 1.0 : 1.0 - std::exp (-1000.0 / (6.0 * tickRate())); const auto move = [&] (double* s, double to) { s[0] = fresh() ? to : s[1]; s[1] = fresh() ? to : s[1] + way * (to - s[1]); if (std::abs (s[1] - to) < 1.0e-4) s[1] = to; };
        move (wah_, selected (treadle) == 0 ? 1.0 : 0.0); move (dirt_, isOn (fuzz) ? 1.0 : 0.0); move (first_, selected (order) == 1 ? 1.0 : 0.0); if (moved (fuzzLevel)) net_.setPot (loud_, 0.1 * value (fuzzLevel));
    }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void render (int index, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) index]; const bool turns = turning();
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) (place() + i + 1) / kTick, foot = limitedTravel (between (position, t) / 10.0, between (least, t), between (most, t)), wah = wah_[0] + (wah_[1] - wah_[0]) * t, dirt = dirt_[0] + (dirt_[1] - dirt_[0]) * t, first = first_[0] + (first_[1] - first_[0]) * t;
            if (wah > 0.0 && ((place() + i) % (turns ? 2 : kTick)) == 0) s.wah.setPot (pot_, 100.0e3, 0.98 - 0.96 * std::clamp (foot, 0.0, 1.0));
            const auto under = [&] (double v) { double y = v * foot; if (wah > 0.0) y += wah * (s.over[0].process (v, [&] (double u) { return s.wah.process (u); }) - y); return y; };
            const auto rough = [&] (double v) { return dirt > 0.0 ? v + dirt * (4.0 * s.over[1].process (v, [&] (double u) { return net_.process (s.fuzz, u); }) - v) : v; };
            const double v = kFullScaleVolts * in[i]; double y = 0.0; if (first < 1.0) y += (1.0 - first) * rough (under (v)); if (first > 0.0) y += first * under (rough (v)); out[i] = s.rest.high (y) / kFullScaleVolts;
        }
    }

private:
    struct Side { Network wah; drive::Net::State fuzz; std::array<dsp::Oversampler, 2> over; dsp::OnePole rest; };
    std::array<Side, 2> side_; drive::Net net_; int pot_ = 0, loud_ = -1; double wah_[2] {}, dirt_[2] {}, first_[2] {};
};
} // namespace

void addTreadleTrio (Registry& r)
{
    EffectInfo i; i.id = "filter.treadle-trio"; i.name = "Treadle Trio"; i.category = "Wah"; i.reference = "Colorsound Wah-Fuzz-Swell"; i.method = Method::circuit;
    i.note = "All three in one box: wah, fuzz, and with the wah off the treadle as a volume pedal, which is what Swell means. The wah is solved from the drawing of the Colorsound Fuzz-Wah with its 500 mH coil and linear pot, the fuzz from the traced one-knob fuzz of the same maker and years: two silicon transistors that hold each other's bias, the output taken across 82 ohms. "
             "That the three-way box carries that very fuzz is what is told of the family (two silicon transistors), not something read from a board of it. The fuzz comes after the treadle; Order turns that round and is added, as are the ends of the travel and Level. The original's fuzz is quiet: 12 dB are added behind it.";
    i.params = { knob ("position", "Position", 5.0f), choice ("treadle", "Treadle", { "Wah", "Swell" }, 0), toggle ("fuzz", "Fuzz", false), knob ("fuzz-level", "Fuzz Level", 7.0f), choice ("order", "Order (added)", { "Treadle > Fuzz", "Fuzz > Treadle" }, 0), percent ("min", "Pedal Min", 0.0f), percent ("max", "Pedal Max", 100.0f), decibels ("level", "Level (added)", -24.0f, 18.0f, -6.0f) };
    addBlock<TreadleTrio> (r, i);
}
} // namespace mr::filter
