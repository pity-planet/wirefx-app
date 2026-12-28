// The small reissue of the green Russian sustain fuzz, from what two people found on its board. Beside Peat Sustainer,
// the Russian one of the 1990s: 110 nF between the stages instead of 100, 500 pF across them instead of 470,
// 2.2M across the input, and four BC547.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { sustain, tone, level, guitar, source };

class TurfVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        const BjtModel bc547 { 1.8e-14, 290.0, 4.0 };     // middle of the B group
        const double between = 110.0e-9, across = 500.0e-12, clipping = 47.0e-9, foot = 390.0;
        net_ = Net();
        Net& n = net_;
        guitar_.addTo (n);
        n.supply ("battery", "0", 9.0);
        n.R ("jack", "0", 2.2e6);

        // Input stage: the only one whose transistor can be driven into saturation.
        n.R ("jack", "i1", 39.0e3); n.C ("i1", "b1", between);
        n.R ("b1", "0", 100.0e3); n.R ("b1", "c1", 470.0e3); n.C ("b1", "c1", across); n.R ("battery", "c1", 12.0e3); n.R ("e1", "0", foot);
        n.bjt ("c1", "b1", "e1", bc547);
        n.C ("c1", "s3", between); n.R ("s1", "0", 1.0e3);
        sustain_ = n.pot ("s1", "s2", "s3", 100.0e3, Taper::linear, 0.7);

        // Two clipping stages, alike.
        const char* const from[2] { "s2", "c2" };
        const char* const names[2][5] { { "i2", "b2", "c2", "e2", "d2" }, { "i3", "b3", "c3", "e3", "d3" } };
        for (int k = 0; k < 2; ++k)
        {
            const auto& [in, b, c, e, d] = names[k];
            n.C (from[k], in, between); n.R (in, b, 10.0e3);
            n.R (b, "0", 100.0e3); n.R (b, c, 470.0e3); n.C (b, c, across); n.R ("battery", c, 12.0e3); n.R (e, "0", foot);
            n.bjtForward (c, b, e, bc547);
            n.C (b, d, clipping); n.diodePair (d, c, {}, {});
        }

        // Tone, then the stage that makes up for it.
        n.R ("c3", "lp", 20.0e3); n.C ("lp", "0", 10.0e-9); n.C ("c3", "hp", 3.9e-9); n.R ("hp", "0", 22.0e3);
        tone_ = n.pot ("lp", "tw", "hp", 100.0e3, Taper::linear, 0.5);
        n.C ("tw", "b4", between); n.R ("b4", "0", 100.0e3); n.R ("battery", "b4", 470.0e3);
        n.bjtForward ("c4", "b4", "e4", bc547); n.R ("battery", "c4", 10.0e3); n.R ("e4", "0", 2.7e3);
        n.C ("c4", "o", between);
        level_ = n.pot ("0", "out", "o", 100.0e3, Taper::linear, 1.0);
        n.output ("out");
        n.prepare (rate);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case sustain: net_.setPot (sustain_, fraction (value)); break;
            case tone:    net_.setPot (tone_, fraction (value)); break;
            case level:   net_.setPot (level_, fraction (value)); break;
            case guitar:  volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source:  kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
        }
    }

    void   reset() noexcept             { net_.reset(); }
    double tick (double volts) noexcept { return net_.process (volts * guitar_.share()); }
    int    numNets() const noexcept     { return 1; }
    Net&   net (int) noexcept           { return net_; }

private:
    Net net_;
    Guitar guitar_;
    int sustain_ = 0, tone_ = 0, level_ = 0, kind_ = 0;
    double volume_ = 10.0;
};
} // namespace

void addTurf (Registry& r)
{
    addPedal<TurfVoice> (r, Method::circuit, "fuzz.turf", "Turf Sustainer", "Electro-Harmonix Green Russian Big Muff Pi (nano reissue, 2017)",
        "All four transistor stages, both diode clippers and the tone network are solved together. The values are those of the Russian units, which two people who opened the reissue found on its board, "
        "with what they found different: two capacitors in place of each coupling capacitor, 110 nF together, 500 pF across the stages and 2.2M at the input; a review counts four BC547. "
        "By these figures it is close to Peat Sustainer. A listener reports a little more mids around 2 kHz; no part that would explain it is known, and none was invented. Pickup, equaliser and Direct are additions.",
        { dial (sustain, "sustain", "Sustain", 7.0f), dial (tone, "tone", "Tone", 5.0f), dial (level, "level", "Volume", 4.7f),
          guitarVolume (guitar), pickup (source), lowBand(), midBand(), highBand(), direct(), trim (1.5f) });
}
} // namespace mr::fuzz
