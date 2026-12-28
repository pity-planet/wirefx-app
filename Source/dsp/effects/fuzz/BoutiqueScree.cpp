// Seven transistors in a row, all of them the wrong way round: with collector and emitter
// exchanged each one amplifies only a few times, and the row does the rest. Values from a
// builder's published schematic of the first version.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
// The gain that counts here is the reverse one. The simulation model in the data sheet has 1.27, one builder looks for
// 10 to 15. 3.5 lies between them and keeps the row saturated at every setting, as this first version is described.
constexpr BjtModel kBackwards { 6.0e-15, 400.0, 3.5 };
constexpr DiodeModel kGermanium { 2.0e-7, 1.35 };

constexpr double kSupply = 8.7, kThermal = 0.02585, kFoot = 390.0, kCoupling = 680.0e-9;

// The answer w of w + ln w = z, which is what a diode behind a resistor comes down to.
// One correction after a rough guess leaves an error far below a millivolt here.
inline double omega (double z) noexcept
{
    double w = z > 1.0 ? z - std::log (z) : (z > -1.0 ? 0.5671 + z * (0.3619 + z * (0.0737 + z * 0.0078)) : std::exp (z - std::exp (z)));
    if (z < -12.0) return w;
    const double r = z - w - std::log (w), t = 1.0 + w;
    return w * (1.0 + r / t * (t + 0.6667 * r) / (t + 0.1667 * r));
}
// The voltage u for which u + a exp (u / vt) = e.
struct Junction
{
    double vt = kThermal, shift = 0.0;
    void set (double a, double thermal) noexcept { vt = thermal; shift = std::log (a / thermal); }
    double drop (double e) const noexcept { return vt * omega (e / vt + shift); } // e - u, across the resistor
};

// One transistor with the capacitor in front of it. The load of the stage before, the bias
// resistor and the base form one node whose resistance never changes, so its voltage has a
// closed answer and nothing has to be iterated.
struct Backward
{
    Junction base;
    double load = 0.0, bias = 0.0, both = 0.0, stored = 0.0, inBase = 0.0, step = 0.0;
    void prepare (double rate, double loadBefore, double biasOhms) noexcept
    {
        load = 1.0 / loadBefore; bias = 1.0 / biasOhms; both = load + bias; step = 1.0 / (kCoupling * rate);
        base.set (kBackwards.is / kBackwards.br * (1.0 / both + kFoot * (kBackwards.br + 1.0)), kThermal);
    }
    // `drawn`: what the stage before takes; `floor`: the lowest voltage it can pull its output to.
    double next (double drawn, double floor) noexcept
    {
        const double open = ((kSupply - stored) * load + kSupply * bias - drawn) / both, over = base.drop (open);
        inBase = over / (1.0 / both + kFoot * (kBackwards.br + 1.0));
        double node = open - inBase / both, top = stored + node;
        const double above = top - floor;
        if (above < 0.4) { top = floor + 0.5 * (above + std::sqrt (above * above + 0.01)); node = top - stored; } // it saturates
        stored += step * (inBase - (kSupply - node) * bias);
        return kBackwards.br * inBase;
    }
};

class ScreeVoice
{
public:
    enum Role { fuzz, tone, volume };
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.8;

    void prepare (double rate)
    {
        step_ = 1.0 / rate;
        constexpr double before[4] { 120.0e3, 180.0e3, 120.0e3, 180.0e3 };
        for (size_t k = 0; k < 4; ++k) row_[k].prepare (rate, before[k], 820.0e3);
        clip_.set (kGermanium.is * kPairOhms, kGermanium.n * kThermal); pairRest_ = clip_.drop (0.0);
        setFoot (0.3);

        // Behind the first pair of diodes: tone network, sixth and seventh stage, volume.
        end_ = Net(); Net& n = end_;
        n.input ("in"); n.supply ("supply", "0", kSupply);
        const auto stage = [&n] (const char* from, const char* b, const char* foot, const char* top)
        {
            n.C (from, b, kCoupling); n.R ("supply", b, 910.0e3); n.R (foot, "0", kFoot); n.R ("supply", top, 180.0e3);
            n.bjt (foot, b, top, kBackwards);
        };
        n.R ("in", "low", 33.0e3); n.C ("low", "0", 140.0e-9); n.C ("in", "high", kCoupling); n.R ("high", "0", 33.0e3);
        tone_ = n.pot ("low", "w", "high", 100.0e3, Taper::linear, 0.5);
        stage ("w", "b6", "f6", "t6");
        n.R ("b6", "k", 27.0e3); n.diodePair ("k", "t6", kGermanium, kGermanium);
        stage ("t6", "b7", "f7", "t7");
        n.C ("t7", "v", kCoupling); volume_ = n.pot ("0", "v", "out", 1.0e6, Taper::linear, 0.5); n.R ("out", "0", 1.0e6);
        n.output ("out");
        n.prepare (rate);

    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case fuzz:   setFoot (1.0 - fraction (value)); break;
            case tone:   end_.setPot (tone_, fraction (value)); break;
            case volume: end_.setPot (volume_, fraction (value)); break;
        }
    }
    void reset() noexcept
    {
        const double first = restingBase (footOhms_, 820.0e3);
        stored_ = -kSupply + first * 820.0e3;                                   // the base stands at the supply less the drop of its bias resistor
        double top = kSupply - 120.0e3 * kBackwards.br * first;
        const double base = restingBase (kFoot, 820.0e3), node = kSupply - 820.0e3 * base;
        constexpr double load[4] { 180.0e3, 120.0e3, 180.0e3, 180.0e3 };
        for (size_t k = 0; k < 4; ++k) { row_[k].stored = top - node; top = kSupply - load[k] * kBackwards.br * base; }
        last_ = top; low_ = high_ = 0.0;
        end_.reset();
    }
    double tick (double volts) noexcept { return end_.process (front (volts)); }
    int  numNets() const noexcept { return 1; }
    Net& net (int) noexcept       { return end_; }

private:
    static constexpr double kPairOhms = 1.0 / (1.0 / 180.0e3 + 2.0 / 33.0e3), kFloor = 0.05;

    static double restingBase (double foot, double bias) noexcept
    {
        double i = 1.0e-5;
        for (int n = 0; n < 6; ++n) i = (kSupply - kThermal * std::log (i * kBackwards.br / kBackwards.is)) / (bias + foot * (kBackwards.br + 1.0));
        return i;
    }
    void setFoot (double part) noexcept
    {
        footOhms_ = kFoot + 100.0e3 * part;
        source_ = footOhms_ * (1.0 + 1.0 / kBackwards.br);
        first_.set (kBackwards.is * source_, kThermal);
    }
    // Five transistors and the first pair of diodes; the voltage at the diodes comes out.
    double front (double volts) noexcept
    {
        const double base = volts - stored_, over = first_.drop (base);
        double drawn = over / source_;
        stored_ += step_ / kCoupling * (drawn / kBackwards.br - (kSupply - base) / 820.0e3);
        double floor = 0.03 + std::min (over, kSupply * footOhms_ / (footOhms_ + 120.0e3));
        for (auto& q : row_) { drawn = q.next (drawn, floor); floor = kFloor; }

        constexpr double g = 1.0 / 33.0e3;
        const double open = ((kSupply - last_) / 180.0e3 - drawn + (low_ + high_) * g) * kPairOhms, size = std::abs (open);
        double d = std::copysign (std::max (size - clip_.drop (size) + pairRest_, 0.0), open), flow = (kSupply - last_ - d) / 180.0e3 - drawn;
        const double above = last_ + d - kFloor;
        if (above < 0.4)
        {
            d = kFloor + 0.5 * (above + std::sqrt (above * above + 0.01)) - last_;
            flow = (2.0 * d - low_ - high_) * g + 2.0 * kGermanium.is * std::sinh (std::clamp (d / clip_.vt, -12.0, 12.0));
        }
        last_ += step_ / kCoupling * flow;
        low_ += step_ / 140.0e-9 * (d - low_) * g;
        high_ += step_ / kCoupling * (d - high_) * g;
        return d;
    }

    std::array<Backward, 4> row_;
    Junction first_, clip_;
    double step_ = 0.0, stored_ = 0.0, last_ = 0.0, low_ = 0.0, high_ = 0.0, pairRest_ = 0.0, footOhms_ = kFoot, source_ = kFoot;
    Net end_;
    int tone_ = 0, volume_ = 0;
};
} // namespace

void addScree (Registry& r)
{
    addPedal<ScreeVoice> (r, Method::circuit, "fuzz.scree", "Scree Fuzz", "Death By Audio Fuzz War",
        "Seven transistors used back to front, the diodes across the tone network and those around the sixth stage, solved from a builder's published values of the first version. "
        "The first five stages have a closed answer each, the rest is solved as one circuit; the reverse gain of the transistors is an estimate and their breakdown is left out. Output Trim and the bands are ours.",
        { dial (ScreeVoice::fuzz, "fuzz", "Fuzz", 7.0f), dial (ScreeVoice::tone, "tone", "Tone", 5.5f), dial (ScreeVoice::volume, "volume", "Volume", 5.0f),
          knob (kTrim, "trim", "Output Trim", Unit::decibel, -24.0f, 12.0f, -10.0f), lowBand(), highBand() });
}
} // namespace mr::fuzz
