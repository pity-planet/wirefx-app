// Feedback amplifier into a small transformer and two germanium diodes: full-wave
// rectification doubles the frequency of the note.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { boost, level, octave, guitar, source };

class KestrelVoice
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
        const BjtModel npn { 6.7e-15, 200.0, 0.74 };

        n.C ("jack", "b1", 0.1e-6); n.C ("b1", "0", 150.0e-12); n.R ("b1", "0", 680.0e3);
        n.R ("b1", "bias", 820.0e3); n.R ("bias", "battery", 180.0e3); n.C ("bias", "0", 33.0e-6);
        n.bjt ("c1", "b1", "e1", { 6.7e-15, 300.0, 4.0, true });
        n.R ("c1", "0", 220.0e3); n.R ("c1", "z", 220.0); n.C ("z", "0", 1.0e-9);
        n.bjt ("battery", "c1", "e2", npn); n.R ("e2", "0", 22.0e3);
        n.bjt ("c3", "e2", "e3", npn); n.R ("battery", "c3", 1.2e3); n.R ("e3", "0", 470.0); n.C ("e3", "0", 220.0e-6);
        // Loop from the last collector; the boost control pulls its middle to ground.
        n.R ("e1", "y", 1.0e3); n.R ("y", "c3", 47.0e3); n.C ("y", "p", 100.0e-6);
        boost_ = n.variable ("p", "0", 300.0);

        // 600 ohm winding driven, 1.5 k winding with its centre on ground.
        n.C ("c3", "t", 33.0e-6); n.R ("t", "core", 45.0); n.L ("core", "0", 0.5);
        const double half = 0.5 * std::sqrt (1500.0 / 600.0);
        n.transformer ("core", "0", "s1", "0", half);
        n.transformer ("core", "0", "0", "s2", half);
        n.R ("s1", "a1", 32.5); n.R ("s2", "a2", 32.5);
        const DiodeModel germanium { 2.0e-7, 1.3 };
        n.diode ("a1", "sum", germanium);
        second_ = n.diode ("a2", "sum", germanium);
        level_ = n.pot ("0", "out", "sum", 500.0e3, Taper::audio, 0.55);
        n.output ("out");
        n.prepare (rate);
        block_.set (rate, 10.0);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case boost:  net_.setOhms (boost_, 1.0e3 * (1.0 - fraction (value)) + 1.0); break;
            case level:  net_.setPot (level_, fraction (value)); break;
            case octave: net_.setDiodeScale (second_, value > 0.5 ? 1.0 : 0.0); break;
            case guitar: volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source: kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
        }
    }

    void   reset() noexcept             { net_.reset(); block_.reset(); }
    // The rectifier leaves a DC component to the input capacitor of whatever follows.
    double tick (double volts) noexcept { return block_.high (net_.process (volts * guitar_.share())); }
    int    numNets() const noexcept     { return 1; }
    Net&   net (int) noexcept           { return net_; }

private:
    Net net_;
    Guitar guitar_;
    dsp::OnePole block_;
    int boost_ = 0, level_ = 0, second_ = 0, kind_ = 0;
    double volume_ = 10.0;
};
} // namespace

void addKestrel (Registry& r)
{
    addPedal<KestrelVoice> (r, Method::circuit, "fuzz.kestrel", "Kestrel Octave", "Tycobrahe Octavia",
        "Amplifier, feedback loop, transformer and both rectifier diodes are solved together, in the negative-ground form "
        "of the drawing. The transformer has its ratio, winding resistance and magnetising inductance; the inductance, "
        "which sets the bass, and the diode data are estimates. A 10 Hz high-pass stands for the input that follows. "
        "Octave off lifts one diode, a common modification. Pickup and equaliser are additions.",
        { dial (boost, "fuzz", "Fuzz", 7.0f), dial (level, "level", "Level", 5.5f), onOff (octave, "octave", "Octave", 1.0f),
          guitarVolume (guitar), pickup (source), lowBand(), midBand(), highBand(), trim (4.0f) });
}
} // namespace mr::fuzz
