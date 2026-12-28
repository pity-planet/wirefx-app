// Octave fuzz that rectifies first and clips afterwards: JFET preamp, phase splitter,
// two transistors on one collector load, diodes, two voicings, active equaliser.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { gain, bass, treble, level, mode };

class QuarryVoice
{
public:
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        constexpr double supply = 8.3, half = supply / 2.0; // 9 V less the drop of the ripple filter
        const OpAmpModel ideal { 2.0e4 }, output { 2.0e4, 7.3, 1.5 };
        const auto npn = [] (double hfe) { return BjtModel { 1.0e-14, hfe, 3.0 }; };

        // Source follower in, linear with its output resistance 1/gm at 0.45 mA.
        front_ = Net();
        {
            Net& n = front_;
            n.input ("in");
            n.R ("in", "n1", 10.0e3); n.C ("n1", "g1", 47.0e-9); n.R ("g1", "0", 1.0e6);
            n.follower ("g1", "s"); n.R ("s", "s1", 204.0); n.R ("s1", "0", 10.0e3);
            n.C ("s1", "g2", 1.0e-6); n.R ("g2", "0", 22.0e3);
            n.output ("g2");
            n.prepare (rate);
        }
        // JFET pair and PNP output transistor in a loop with a gain of 1 + (2.2 k + pot) / 1.5 k.
        preamp_ = Net();
        {
            Net& n = preamp_;
            const JfetModel fet { 4.0e-3, -0.55, 0.01 };
            n.supply ("va", "0", supply); n.supply ("vb", "0", half);
            n.input ("g2", "vb");
            n.jfet ("d2", "g2", "s", fet); n.jfet ("va", "g3", "s", fet);
            n.R ("va", "d2", 2.2e3); n.R ("s", "0", 4.7e3);
            n.bjt ("x", "d2", "va", { 1.4e-15, 180.0, 4.0, true }); n.R ("x", "0", 1.0e3);
            n.R ("g3", "r7", 1.5e3); n.C ("r7", "0", 2.2e-6); n.C ("g3", "x", 47.0e-12); n.R ("g3", "r8", 2.2e3);
            gain_ = n.variable ("r8", "x", 7.5e3);
            // What hangs on the output, so that the loop sees its real load.
            n.R ("x", "l1", 10.0e3); n.C ("l1", "0", 33.0e-9); n.C ("l1", "l2", 1.0e-6); n.R ("l2", "0", 68.75e3);
            n.output ("x");
            n.prepare (rate);
        }
        octave_ = Net();
        {
            Net& n = octave_;
            n.supply ("va", "0", supply); n.supply ("vb", "0", half);
            n.input ("x");
            n.R ("x", "n", 10.0e3); n.C ("n", "0", 33.0e-9); n.C ("n", "b5", 1.0e-6); n.R ("va", "b5", 220.0e3); n.R ("b5", "0", 100.0e3);
            n.bjt ("c5", "b5", "e5", npn (260.0)); n.R ("va", "c5", 4.7e3); n.R ("e5", "0", 10.0e3);
            n.R ("c5", "p1", 1.0e3); n.C ("p1", "b6", 1.0e-6); n.R ("e5", "p2", 1.0e3); n.C ("p2", "b7", 1.0e-6);
            for (const char* b : { "b6", "b7" }) { n.R ("va", b, 100.0e3); n.R (b, "0", 27.0e3); }
            n.bjt ("cc", "b6", "ee", npn (289.0)); n.bjt ("cc", "b7", "ee", npn (231.0)); // measured in a unit
            n.R ("va", "cc", 10.0e3); n.R ("ee", "0", 1.8e3); n.C ("ee", "0", 47.0e-6);
            n.C ("cc", "k", 1.0e-6); n.diodePair ("k", "0", {}, {});
            // Both voicings stay connected; the switch picks an output.
            n.R ("k", "u", 10.0e3); n.C ("u", "0", 15.0e-9); n.C ("u", "u2", 1.0e-6); n.R ("u2", "i1", 10.0e3);
            n.opamp ("vb", "i1", "f1", ideal); n.R ("i1", "f1", 27.0e3); n.C ("i1", "f1", 47.0e-12);
            n.C ("k", "a1", 1.0e-9); n.R ("a1", "t", 10.0e3); n.R ("k", "m", 47.0e3); n.C ("m", "0", 47.0e-9); n.R ("m", "t", 10.0e3); n.C ("t", "0", 4.7e-9);
            n.C ("t", "a2", 1.0e-6); n.R ("a2", "i2", 10.0e3);
            n.opamp ("vb", "i2", "f2", ideal); n.R ("i2", "f2", 120.0e3); n.C ("i2", "f2", 47.0e-12);
            n.output ("f1", "vb"); n.output ("f2", "vb"); n.output ("k"); // the last one only tells where the edges are
            n.resolveEdges (0.02);
            n.prepare (rate);
        }
        equaliser_ = Net();
        {
            Net& n = equaliser_;
            n.supply ("vb", "0", half);
            n.input ("in", "vb");
            n.R ("in", "a", 1.0e3); n.R ("a", "vb", 100.0e3); n.R ("a", "p", 10.0e3);
            n.opamp ("p", "m", "o", output); n.R ("m", "o", 10.0e3); n.C ("m", "o", 47.0e-12);
            treble_ = n.pot ("p", "tw", "m", 50.0e3, Taper::linear, 0.5); n.C ("tw", "r35", 15.0e-9); n.R ("r35", "0", 3.3e3);
            bass_ = n.pot ("p", "bw", "m", 50.0e3, Taper::linear, 0.5); n.C ("bw", "gy", 150.0e-9);
            n.C ("gy", "gp", 47.0e-9); n.R ("gp", "vb", 100.0e3); n.R ("gy", "go", 3.3e3); n.follower ("gp", "go");
            n.C ("o", "l3", 1.0e-6); level_ = n.pot ("0", "lw", "l3", 50.0e3, Taper::audio, 0.8);
            n.C ("lw", "b8", 1.0e-6); n.R ("b8", "vb", 100.0e3);
            // Emitter follower at 0.35 mA, linear with its output resistance.
            n.follower ("b8", "e"); n.R ("e", "e8", 73.0); n.R ("e8", "0", 10.0e3);
            n.C ("e8", "e9", 10.0e-6); n.R ("e9", "0", 100.0e3); n.R ("e9", "out", 1.0e3); n.R ("out", "0", 1.0e6);
            n.output ("out");
            n.prepare (rate);
        }
        glide_ = 1.0 - std::exp (-1.0 / (0.003 * rate));
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case gain:   preamp_.setOhms (gain_, 50.0e3 * circuit::taperFraction (Taper::audio, fraction (value)) + 1.0); break;
            case bass:   equaliser_.setPot (bass_, fraction (value)); break;
            case treble: equaliser_.setPot (treble_, fraction (value)); break;
            case level:  equaliser_.setPot (level_, fraction (value)); break;
            case mode:   mode_ = (int) value; break;
        }
    }

    void reset() noexcept
    {
        for (int n = 0; n < 4; ++n) net (n).reset();
        rest_ = preamp_.out (0);
        for (int k = 0; k < 3; ++k) share_[(size_t) k] = k == mode_ ? 1.0 : 0.0;
    }

    double tick (double volts) noexcept
    {
        const double x = preamp_.process (front_.process (volts)) - rest_;
        octave_.process (x);
        const std::array<double, 3> path { octave_.average (0), octave_.average (1), x };
        double y = 0.0;
        for (size_t k = 0; k < 3; ++k)
        {
            share_[k] += glide_ * (((int) k == mode_ ? 1.0 : 0.0) - share_[k]);
            y += share_[k] * path[k];
        }
        return equaliser_.process (y);
    }

    int  numNets() const noexcept { return 4; }
    Net& net (int n) noexcept     { return n == 0 ? front_ : (n == 1 ? preamp_ : (n == 2 ? octave_ : equaliser_)); }

private:
    Net front_, preamp_, octave_, equaliser_;
    int gain_ = 0, bass_ = 0, treble_ = 0, level_ = 0, mode_ = 1;
    double rest_ = 0.0, glide_ = 1.0;
    std::array<double, 3> share_ {};
};
} // namespace

void addQuarry (Registry& r)
{
    addPedal<QuarryVoice> (r, Method::circuit, "fuzz.quarry", "Quarry Fuzz", "BOSS FZ-2 Hyper Fuzz (the listed original is a modified unit; what was modified is not published)",
        "The stock circuit, solved in four parts that op-amps and transistor buffers isolate. The input and output "
        "followers never clip and are linear, with their output resistance. Most values come from one build document, "
        "JFET data are estimates. In Gain Boost the original bypasses the level control; here it stays active. Direct is an addition.",
        { dial (gain, "gain", "Gain", 5.0f), dial (bass, "bass", "Bass", 5.0f), dial (treble, "treble", "Treble", 5.0f), dial (level, "level", "Level", 8.0f),
          choice (mode, "mode", "Mode", { "Fuzz I", "Fuzz II", "Gain Boost" }, 1.0f), direct(), trim (7.0f) });
}
} // namespace mr::fuzz
