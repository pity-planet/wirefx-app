// The op-amp sustain fuzz: a second-order low-pass in front of a single hard clipper.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { sustain, tone, level, guitar, source, toneStage };

class TuffVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        const OpAmpModel dual { 2.0e4, 8.0, 1.5 };                      // 4558 on a 9 V battery
        const SlewOpAmpModel single { 1.0e6, 0.5e6, 2.0e5, 8.0, 1.5 };  // 741

        // Op-amp outputs isolate the three parts, so they are solved one after the other.
        // The bias dividers are decoupled and carry no signal: they are supplies here.
        input_ = Net();
        {
            Net& n = input_;
            guitar_.addTo (n);
            n.supply ("half", "0", 4.5);
            n.R ("jack", "0", 1.5e6);
            n.C ("jack", "a", 0.15e-6); n.R ("a", "m1", 56.0e3);
            n.opamp ("half", "m1", "o1", dual);
            n.R ("m1", "o1", 330.0e3);
            n.output ("o1", "half");
            n.prepare (rate);
        }
        clipper_ = Net();
        {
            Net& n = clipper_;
            n.supply ("half", "0", 4.5); n.supply ("ref3", "0", 9.0 * 1.0e6 / 1.82e6);
            n.input ("o1", "half");
            n.R ("o1", "x", 10.0e3); n.R ("x", "p2", 47.0e3); n.C ("p2", "0", 10.0e-9); n.C ("x", "o2", 4.7e-9);
            n.opamp ("p2", "m2", "o2", dual);
            n.R ("m2", "o2", 560.0e3); n.R ("m2", "g", 62.0e3); n.C ("g", "0", 10.0e-6);
            sustain_ = n.pot ("foot", "wiper", "o2", 10.0e3, Taper::linear, 0.7);
            n.R ("foot", "g", 47.0);
            n.C ("wiper", "y", 4.7e-6); n.R ("y", "m3", 8.2e3);
            n.opampSlew ("ref3", "m3", "o3", single);
            n.R ("m3", "o3", 470.0e3); n.C ("m3", "o3", 15.0e-12);
            // Three diodes in series each way.
            DiodeModel string; string.n *= 3.0;
            n.diodePair ("m3", "o3", string, string);
            n.output ("o3", "ref3");
            n.resolveEdges (0.02);
            n.prepare (rate);
        }
        filter_ = Net();
        {
            Net& n = filter_;
            n.input ("o3");
            n.C ("o3", "q", 1.0e-6); n.R ("q", "lp", 5.6e3); n.C ("lp", "0", 0.12e-6);
            n.C ("o3", "hp", 0.1e-6); n.R ("hp", "0", 1.2e3);
            tone_ = n.pot ("lp", "tw", "hp", 10.0e3, Taper::linear, 0.5);
            shaped_ = n.variable ("tw", "mix", kClosed);
            around_ = n.variable ("q", "mix", kOpen);
            level_ = n.pot ("0", "out", "mix", 100.0e3, Taper::linear, 1.0);
            n.R ("out", "0", 100.0e3);
            n.output ("out");
            n.prepare (rate);
        }
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case sustain:   clipper_.setPot (sustain_, fraction (value)); break;
            case tone:      filter_.setPot (tone_, fraction (value)); break;
            case level:     filter_.setPot (level_, fraction (value)); break;
            case guitar:    volume_ = value; guitar_.set (input_, volume_, kind_); break;
            case source:    kind_ = (int) value; guitar_.set (input_, volume_, kind_); break;
            // The series resistor of the way around is ours: it makes the difference in
            // level the 6 to 7 dB that the maker gives for the later version.
            case toneStage: filter_.setOhms (shaped_, value > 0.5 ? kClosed : kOpen); filter_.setOhms (around_, value > 0.5 ? kOpen : kAround); break;
        }
    }

    void reset() noexcept
    {
        for (int n = 0; n < 3; ++n) net (n).reset();
        // What the finite gain of the op-amps leaves between output and bias.
        rest_[0] = input_.out (0); rest_[1] = clipper_.out (0);
    }
    double tick (double volts) noexcept
    {
        const double first = input_.process (volts * guitar_.share()) - rest_[0];
        return filter_.process (clipper_.processResolved (first) - rest_[1]);
    }
    int    numNets() const noexcept     { return 3; }
    Net&   net (int n) noexcept         { return n == 0 ? input_ : (n == 1 ? clipper_ : filter_); }

private:
    static constexpr double kClosed = 1.0, kOpen = 1.0e9, kAround = 47.0e3;
    Net input_, clipper_, filter_;
    Guitar guitar_;
    int sustain_ = 0, tone_ = 0, level_ = 0, shaped_ = 0, around_ = 0, kind_ = 0;
    double volume_ = 10.0, rest_[2] {};
};
} // namespace

void addTuff (Registry& r)
{
    addPedal<TuffVoice> (r, Method::circuit, "fuzz.tuff", "Tuff Sustainer", "Electro-Harmonix Big Muff Pi, op-amp version (V4, 1978); also Euthymia ICBM Fuzz, a replica of it",
        "Input stage, low-pass, clipper and tone network solved from the values of one build document. The op-amps have "
        "supply rails, the one in the clipper also its bandwidth and slew rate. Tone Stage off follows the later version; "
        "its series resistor is ours. Pickup and Direct are additions.",
        { dial (sustain, "sustain", "Sustain", 7.0f), dial (tone, "tone", "Tone", 5.0f), dial (level, "level", "Level", 9.0f),
          guitarVolume (guitar), pickup (source), onOff (toneStage, "toneOn", "Tone Stage", 1.0f), direct(), trim (4.0f) });
}
} // namespace mr::fuzz
