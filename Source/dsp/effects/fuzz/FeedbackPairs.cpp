// Two transistors in one feedback loop: the germanium and silicon versions of the
// round fuzz, and the Italian two-transistor bender. One netlist, three sets of
// values and devices.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
struct PairValues
{
    BjtModel q1, q2;
    bool mirrored;                       // positive-ground original with PNP devices
    double cIn, load1, top, load2, feedback, tail, bypass, cOut, level;
};

// Room-temperature germanium. Saturation current and reverse gain are estimates that
// put the operating point where good units have it; hFE is what builders select.
constexpr BjtModel kGermanium1 { 1.0e-6, 75.0, 1.2 }, kGermanium2 { 1.0e-6, 125.0, 1.2 };
constexpr BjtModel kBc108 { 2.0e-14, 350.0, 4.0 };

constexpr PairValues kClay  { kGermanium1, kGermanium2, true,  2.2e-6,  33.0e3, 470.0, 8.2e3, 100.0e3, 0.0,   20.0e-6, 10.0e-9, 500.0e3 };
constexpr PairValues kShale { kBc108,      kBc108,      false, 2.2e-6,  33.0e3, 330.0, 8.2e3, 100.0e3, 0.0,   20.0e-6, 10.0e-9, 500.0e3 };
constexpr PairValues kAnvil { kGermanium1, kGermanium2, true,  0.15e-6, 10.0e3, 1.0e3, 8.2e3, 47.0e3,  820.0, 15.0e-6, 4.7e-9,  50.0e3 };

enum Role { fuzz, level, guitar, source, bias, leak };

template <const PairValues& V>
class PairVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        net_ = Net();
        Net& n = net_;
        guitar_.addTo (n);
        n.supply ("battery", "0", 9.0);
        n.C ("jack", "b1", V.cIn);
        q1_ = n.bjt ("c1", "b1", "0", V.q1);
        n.R ("battery", "c1", V.load1);
        n.bjt ("c2", "c1", "e2", V.q2);
        n.R ("battery", "t", V.top);
        load2_ = n.variable ("t", "c2", V.load2);
        n.R ("b1", "e2", V.feedback);
        const char* foot = V.tail > 0.0 ? "foot" : "0";
        if (V.tail > 0.0) n.R ("foot", "0", V.tail);
        fuzz_ = n.pot (foot, "wiper", "e2", 1.0e3, Taper::linear, 1.0);
        n.C ("wiper", "0", V.bypass);
        n.C ("t", "o", V.cOut);
        level_ = n.pot ("0", "out", "o", V.level, Taper::audio, 1.0);
        n.output ("out");
        n.prepare (rate);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case fuzz:   net_.setPot (fuzz_, fraction (value)); break;
            case level:  net_.setPot (level_, fraction (value)); break;
            case guitar: volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source: kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
            // The usual trimmer in place of the collector resistor: 3.3 k, stock, 16 k.
            case bias:   net_.setOhms (load2_, value < 5.0 ? 3.3e3 + (V.load2 - 3.3e3) * value / 5.0 : V.load2 + (16.0e3 - V.load2) * (value - 5.0) / 5.0); break;
            // Collector leakage of the first transistor doubles about every ten degrees;
            // one step is that much, 2 is the device as specified and 0 has none.
            case leak:   net_.setLeakage (q1_, value < 1.0 ? 0.5 * value : std::exp2 (value - 2.0)); break;
        }
    }

    void reset() noexcept { net_.reset(); }

    // A mirrored circuit sees the signal upside down as well.
    double tick (double volts) noexcept
    {
        const double x = volts * guitar_.share();
        return V.mirrored ? -net_.process (-x) : net_.process (x);
    }

    int  numNets() const noexcept { return 1; }
    Net& net (int) noexcept       { return net_; }

private:
    Net net_;
    Guitar guitar_;
    int fuzz_ = 0, level_ = 0, load2_ = 0, q1_ = 0, kind_ = 0;
    double volume_ = 10.0;
};
} // namespace

void addClay (Registry& r)
{
    addPedal<PairVoice<kClay>> (r, Method::circuit, "fuzz.clay", "Clay Fuzz", "Arbiter Fuzz Face, germanium (1966 to about 1968)",
        "Both germanium transistors, the feedback loop, both pots and the pickup in front are solved together. "
        "The low input takes level and treble from a guitar that is full up, and gives them back when it is turned down. "
        "Gain, leakage and saturation current of the transistors are typical values, because no two of them were alike. "
        "Bias, Leakage, pickup, equaliser and Direct are additions.",
        { dial (fuzz, "fuzz", "Fuzz", 8.0f), dial (level, "level", "Level", 10.0f), guitarVolume (guitar), pickup (source),
          dial (bias, "bias", "Bias", 5.0f), dial (leak, "leak", "Leakage", 2.0f), lowBand(), midBand(), highBand(), direct(), trim (9.0f) });
}

void addShale (Registry& r)
{
    addPedal<PairVoice<kShale>> (r, Method::circuit, "fuzz.shale", "Shale Fuzz", "Dallas-Arbiter Fuzz Face, silicon (BC108)",
        "Both silicon transistors, the feedback loop, both pots and the pickup in front are solved together. "
        "The low input takes level and treble from a guitar that is full up, and gives them back when it is turned down. "
        "Transistor gain is the middle of the published range. Bias, pickup, equaliser and Direct are additions.",
        { dial (fuzz, "fuzz", "Fuzz", 8.0f), dial (level, "level", "Level", 10.0f), guitarVolume (guitar), pickup (source),
          dial (bias, "bias", "Bias", 5.0f), lowBand(), midBand(), highBand(), direct(), trim (12.0f) });
}

void addAnvil (Registry& r)
{
    addPedal<PairVoice<kAnvil>> (r, Method::circuit, "fuzz.anvil", "Anvil Fuzz", "Vox Tone Bender, two-transistor Italian version (V828)",
        "Solved like the germanium feedback fuzz, with the values of this unit. Two drawings disagree about the three "
        "capacitors; the smaller tail resistor of 820 ohm is used. The transistor data are the same estimates as in the "
        "germanium feedback fuzz. Bias, pickup, equaliser and Direct are additions.",
        { dial (fuzz, "attack", "Attack", 8.0f), dial (level, "level", "Level", 10.0f), guitarVolume (guitar), pickup (source),
          dial (bias, "bias", "Bias", 5.0f), lowBand(), midBand(), highBand(), direct(), trim (8.0f) });
}
} // namespace mr::fuzz
