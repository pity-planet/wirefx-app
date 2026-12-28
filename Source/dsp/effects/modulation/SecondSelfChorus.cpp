// The chorus of 1977 with a clock around 43 kilohertz: long, dark, and far out of tune when
// one asks for it. A knob takes the dry sound away until only vibrato is left.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 4500.0;

struct SelfPot { int low, high; };
// Jack -> delay line, wiper of BLEND.
SelfPot selfFront (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 0.15e-6);  n.R ("a", "m", 82.0e3);
    n.R ("m", "o", 160.0e3);   n.C ("m", "o", 30.0e-12);
    n.opamp ("0", "m", "o");
    n.R ("o", "x", 10.0e3);    n.C ("o", "x", 27.0e-9);
    SelfPot p;
    p.high = n.variable ("x", "w", 5.0e3);
    p.low  = n.variable ("w", "g", 5.0e3);
    n.C ("g", "0", 5.0e-6);
    n.C ("x", "i", 0.1e-6);    n.R ("i", "0", 100.0e3);
    n.output ("i");            n.output ("w");
    return p;
}
// Delay line, wiper -> jack. Returns the resistor in line with the EDGE switch.
int selfBack (Net& n)
{
    n.input ("wet");           n.C ("wet", "a", 1.0e-6);   n.R ("a", "j", 75.0e3);
    n.input ("dry");           n.R ("dry", "j", 75.0e3);
    n.C ("j", "o", 680.0e-12); n.R ("j", "b", 36.0e3);     n.C ("b", "0", 680.0e-12);
    n.opamp ("b", "m", "o");
    n.R ("m", "o", 240.0e3);   n.R ("m", "0", 240.0e3);
    n.R ("o", "c", 1.1e3);     n.C ("c", "0", 33.0e-9);
    const int edge = n.variable ("c", "d", 1.1e3);
    n.C ("d", "0", 0.1e-6);
    n.C ("c", "z", 15.0e-6);   n.R ("z", "0", 47.0e3);
    n.output ("z");
    return edge;
}

struct SelfControl { double clock, dry, wet; };

struct SelfVoice
{
    static constexpr double kSwing = 6.3;                     // 15 V supply

    void prepare (double rate, int side)
    {
        *this = SelfVoice();
        blend = selfFront (front); edge = selfBack (back);
        [[maybe_unused]] const bool ok = front.prepare (rate) && back.prepare (rate, kFilterExact);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.35e-3 }, rate, 0x1977u + (uint32_t) side);
    }
    void reset() noexcept { front.reset(); back.reset(); line.reset(); }
    double run (double x, const SelfControl& c) noexcept
    {
        front.process (x);
        const double into = std::clamp (front.out (0), -kSwing, kSwing);
        return rail (back.process (c.wet * line.process (into, c.clock), c.dry * front.out (1)), kSwing);
    }
    Net front, back;
    SelfPot blend {};
    int edge = 0;
    Bucket line;
};

class SecondSelfChorus : public SweptPedal<SelfVoice, SelfControl>
{
public:
    enum Param { blend, rate_, depth, edge, mix, level, spread, notes };
    explicit SecondSelfChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.0; }

private:
    static constexpr double kRest = 43.0e3, kReach = 0.42;     // hertz on the drawing; how far the sweep pulls it is a guess

    void build() override { SweptPedal::build(); for (auto& l : lag_) l.seconds (fs(), 0.004); size_.seconds (fs(), 0.020); edge_.seconds (fs(), 0.012); }
    void panel() noexcept override
    {
        // The comparator turns at 58 / 120 of its swing and passes half of it, behind 255k, to the pot.
        speed (integratorHz (120.0e3, 58.0e3, 0.5, 255.0e3 + 1.0e6 * (1.0 - value (rate_) / 10.0), 0.22e-6), 0.05, 20.0);
        reach_ = kReach * value (depth) / 10.0;
        const double k = value (blend) / 10.0;                 // clockwise is vibrato
        for (auto& v : voice_) { v.front.set (v.blend.low, 10.0e3 * (1.0 - k) + 1.0); v.front.set (v.blend.high, 10.0e3 * k + 1.0); }
        soft_ = picked (edge) == 0 ? 0.0 : 1.0;
    }
    void clear() noexcept override { size_.snap (reach_); edge_.snap (soft_); SweptPedal::clear(); setEdge(); }
    void setEdge() noexcept { for (auto& v : voice_) v.back.set (v.edge, 1.1e3 * std::pow (3.0e3, edge_.value())); } // the switch opens within some milliseconds
    void start (size_t s, double p) noexcept override { lag_[s].snap (size_.value() * triangle (p)); clock_[s] = kRest * (1.0 + lag_[s].value()); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { size_.next (reach_); if (std::abs (edge_.value() - soft_) > 1.0e-4) { edge_.next (soft_); if ((tick_ = (tick_ + 1) % kStep) == 0) setEdge(); } }
        clock_[s] = kRest * (1.0 + lag_[s].next (size_.value() * triangle (p)));
    }
    SelfControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<Lag, 2> lag_;
    std::array<double, 2> clock_ { kRest, kRest };
    Lag size_, edge_;
    double reach_ = 0.1, soft_ = 1.0;
    int tick_ = 0;
};
} // namespace

void addSecondSelfChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.second-self-chorus";
    i.name = "Second Self Chorus";
    i.reference = "Electro-Harmonix Clone Theory";
    i.method = Method::circuit;
    i.note = "Input stage, the treble lift, the Chorus / Vibrato pot that fades the dry sound out, the output filter with its Edge switch and the oscillator follow the maker's drawing of October 1977, with both halves of the first delay chip in series. "
             "A transistor pulls the clock, whose frequency follows the sweep in a straight line, so the pitch falls further than it rises. The drawing gives 43 kHz, 12 ms, for its rest; that Depth pulls it by 42 % to each side is our guess. "
             "Mix, Level, Spread and Note are additions.";
    i.params = {
        knob ("blend", "Chorus / Vibrato", 0.0f),
        speedKnob ("rate", "Rate", 2.0f),
        knob ("depth", "Depth", 3.0f),
        choice ("edge", "Edge", { "Off", "On" }, 1),
    };
    addExtras (i.params, -3.5f);
    addBlock<SecondSelfChorus> (r, i);
}
} // namespace mr::modulation
