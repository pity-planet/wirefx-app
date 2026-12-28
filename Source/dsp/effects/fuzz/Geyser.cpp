// Silicon booster into a germanium pair whose bias resistors are all on the panel,
// with a supply that the stages share through a resistor: turned down, it howls.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { drive, gate, comp, stability, level, guitar, source };

class GeyserVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 1.0;

    void prepare (double rate)
    {
        net_ = Net();
        Net& n = net_;
        guitar_.addTo (n);
        n.supply ("battery", "0", 9.0);
        stability_ = n.variable ("battery", "va", 1.0);

        const BjtModel ge1 { 1.0e-6, 75.0, 1.2, true }, ge2 { 1.0e-6, 125.0, 1.2, true };
        n.C ("jack", "b1", 10.0e-6); n.R ("b1", "c1", 220.0e3); n.R ("va", "c1", 10.0e3);
        n.bjt ("c1", "b1", "0", { 6.7e-15, 200.0, 0.74 });
        n.C ("c1", "b2", 100.0e-9); n.R ("b2", "e3", 47.0e3);
        n.bjt ("c2", "b2", "va", ge1);
        n.R ("c2", "g", 470.0); gate_ = n.variable ("g", "0", 10.0e3);
        n.bjt ("c3", "c2", "e3", ge2);
        comp_ = n.variable ("e3", "va", 9.0e3);
        drive_ = n.pot ("va", "dw", "e3", 10.0e3, Taper::linear, 0.5); n.C ("dw", "va", 10.0e-6);
        n.R ("c3", "v3", 5.1e3); level_ = n.pot ("0", "vw", "v3", 5.0e3, Taper::linear, 0.3);
        n.C ("vw", "out", 10.0e-6); n.R ("out", "0", 220.0e3);
        // The junction capacitances give the howling loop a finite switching time.
        n.C ("c2", "b2", 100.0e-12); n.C ("b2", "va", 410.0e-12);
        n.C ("c3", "c2", 100.0e-12); n.C ("c2", "e3", 410.0e-12);
        n.C ("c1", "b1", 4.0e-12);   n.C ("b1", "0", 18.0e-12);
        n.output ("out");
        n.resolveEdges (0.02);
        n.prepare (rate);
        block_.set (rate, 10.0);
    }

    void control (int role, double value) noexcept
    {
        const double x = fraction (value);
        switch (role)
        {
            case drive:     net_.setPot (drive_, x); break;
            case gate:      net_.setOhms (gate_, 10.0e3 * (1.0 - x) + 1.0); break;
            case comp:      net_.setOhms (comp_, 10.0e3 * (1.0 - x) + 1.0); break;
            case stability: net_.setOhms (stability_, 5.0e3 * (1.0 - x) + 1.0); break;
            case level:     net_.setPot (level_, x); break;
            case guitar:    volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source:    kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
        }
    }

    void   reset() noexcept             { net_.reset(); block_.reset(); noise_ = dsp::Noise(); }
    // Ten nanovolts of noise: far below hearing, enough to set off an oscillation that
    // would otherwise balance on its operating point. The high-pass is the input capacitor
    // of whatever follows; the output capacitor alone takes seconds to charge.
    double tick (double volts) noexcept { return block_.high (net_.processResolved (volts * guitar_.share() + 1.0e-8 * noise_.next())); }
    int    numNets() const noexcept     { return 1; }
    Net&   net (int) noexcept           { return net_; }

private:
    Net net_;
    Guitar guitar_;
    dsp::OnePole block_;
    dsp::Noise noise_;
    int drive_ = 0, gate_ = 0, comp_ = 0, stability_ = 0, level_ = 0, kind_ = 0;
    double volume_ = 10.0;
};
} // namespace

void addGeyser (Registry& r)
{
    addPedal<GeyserVoice> (r, Method::circuit, "fuzz.geyser", "Geyser Fuzz", "Z.Vex Fuzz Factory",
        "Booster, germanium pair, all five controls and the shared supply are solved together, so gating and howling come "
        "out of the circuit itself. Two older sources agree on the values used; a newer one differs in three of them. "
        "Transistor data and capacitances are estimates: real units differ in pitch and in where they start to howl. "
        "Guitar Volume and Pickup are additions.",
        { dial (drive, "drive", "Drive", 5.0f), dial (gate, "gate", "Gate", 0.0f), dial (comp, "comp", "Comp", 1.0f),
          dial (stability, "stab", "Stability", 10.0f), dial (level, "level", "Level", 3.0f), guitarVolume (guitar), pickup (source), trim (4.0f) });
}
} // namespace mr::fuzz
