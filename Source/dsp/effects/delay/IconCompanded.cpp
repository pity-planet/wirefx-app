// A pedal with a chip of 4096 stages between the halves of a compander, solved from its netlist: treble lift by an op-amp,
// one pole more in front of the chain, lift and cut undone only at the output, so that the repeats go round with the
// lifted treble. Two production versions with other parts.
#include "Bucket.h"
#include "Lines.h"
#include "Net.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
constexpr circuit::BjtModel kFollower { 1.0e-14, 300.0, 2.0 };

// Three poles, a transistor follower, two poles, another follower: what stands behind the chain.
void behind (Net& n, double rest, double c1, double c2, double c3, double c4, double c5, double coupling)
{
    n.supply ("vc", 9.0); n.input ("i", rest);
    n.R ("i", "a", 12.5e3); n.C ("a", "0", c1); n.R ("a", "b", 10.0e3); n.C ("b", "e", c2); n.R ("b", "c", 10.0e3); n.C ("c", "0", c3);
    n.bjt ("vc", "c", "e", kFollower, Net::Use::full); n.R ("e", "0", 10.0e3);
    n.R ("e", "x", 10.0e3); n.C ("x", "y", c4); n.R ("x", "z", 10.0e3); n.C ("z", "0", c5);
    n.bjt ("vc", "z", "y", kFollower, Net::Use::full); n.R ("y", "0", 10.0e3); n.C ("y", "o", coupling); n.R ("o", "0", 6.667e3);
    n.output ("o");
}

struct RoseCircuit
{
    static constexpr int kBoards = 2;
    static constexpr double kChain = 1.13, kRectifier[2] { 0.47e-6, 0.22e-6 }, kLoad = 20.0e3; // 0.69 V at 5 V, on 8.2 V here
    static constexpr double kShort = 10.0e-3, kLong = 300.0e-3;
    static constexpr double kRepeat = 17.0e3;                                                   // 10k and the trimmer
    static double loop (double x) noexcept { return x * 20.0 / (kRepeat * 1.0e-3 + 100.0 * x * (1.0 - x)); }
    static void front (Net& n, int b)
    {
        const bool second = b == 1;
        n.supply ("vb", 4.5); n.supply ("vc", 9.0); n.input ("in");
        n.C ("in", "a", 47.0e-9); n.R ("a", "b", 1.0e3); n.R ("b", "vb", 510.0e3); n.bjt ("vc", "b", "e", kFollower, Net::Use::smallSignal); n.R ("e", "0", 10.0e3);
        n.C ("e", "c", 1.0e-6); n.R ("c", "m", second ? 10.0e3 : 47.0e3); n.R ("c", "d", second ? 1.0e3 : 10.0e3); n.C ("d", "m", second ? 18.0e-9 : 6.8e-9);
        n.R ("m", "o", second ? 10.0e3 : 47.0e3); n.C ("m", "o", second ? 470.0e-12 : 100.0e-12); n.opamp ("vb", "m", "o"); n.output ("o");
    }
    static void before (Net& n, int b)
    {
        const bool second = b == 1;
        n.supply ("vc", 8.2); n.input ("i", 3.03);
        n.R ("i", "a", 10.0e3); n.C ("a", "0", second ? 12.0e-9 : 10.0e-9); n.R ("a", "b", 10.0e3); n.C ("b", "e", second ? 100.0e-9 : 82.0e-9); n.R ("b", "c", 10.0e3); n.C ("c", "0", second ? 270.0e-12 : 330.0e-12);
        n.bjt ("vc", "c", "e", kFollower, Net::Use::full); n.R ("e", "0", 10.0e3); n.C ("e", "o", second ? 1.0e-6 : 10.0e-6); n.R ("o", "0", 100.0e3); n.output ("o");
    }
    static void after (Net& n, int b) { const bool second = b == 1; behind (n, 4.2, 2.2e-9, 39.0e-9, second ? 820.0e-12 : 1.0e-9, second ? 27.0e-9 : 39.0e-9, second ? 470.0e-12 : 820.0e-12, 10.0e-6); }
    // Input: the expander. Outputs: jack, and the volts over the resistor into the compressor.
    struct Pots { int repeat, echo; };
    static Pots mixer (Net& n, int b)
    {
        const bool second = b == 1; Pots p {};
        n.input ("x"); n.C ("x", "t", 1.0e-6); p.repeat = n.pot ("0", "r", "t", 100.0e3, circuit::Taper::linear); n.C ("r", "s", 1.0e-6); n.R ("s", "0", kRepeat);
        p.echo = n.pot ("0", "w", "t", 100.0e3, circuit::Taper::linear); n.C ("w", "v", 1.0e-6); n.R ("v", "m", second ? 10.0e3 : 47.0e3);
        n.R ("m", "o", second ? 10.0e3 : 47.0e3); n.C ("m", "o", second ? 470.0e-12 : 100.0e-12); n.C ("m", "d", second ? 18.0e-9 : 6.8e-9); n.R ("d", "o", second ? 1.0e3 : 10.0e3); n.opamp ("0", "m", "o");
        n.R ("o", "q", 470.0); n.C ("q", "out", 10.0e-6); n.R ("out", "0", 100.0e3); n.output ("out"); n.output ("s");
        return p;
    }
};

// The way through it. What it does is in the netlist.
template <class C>
class Companded : public EchoBlock
{
public:
    enum Param { time, repeat, echo, note, noise, level, direct, parts };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), C::loop (0.1 * value (repeat))); }

private:
    struct Board
    {
        Net front, before, after, mixer; typename C::Pots pots {}; Compander press, open;
        std::array<Net*, 4> nets() noexcept { return { &front, &before, &after, &mixer }; }
        void rest() noexcept { for (auto* n : nets()) n->reset(); press.clear(); open.clear(); }
    };
    Board& board() noexcept { return board_[(size_t) dip_.value()]; }

    void setup() override
    {
        const double fs = sampleRate();
        for (int b = 0; b < C::kBoards; ++b)
        {
            auto& q = board_[(size_t) b]; for (auto* n : q.nets()) *n = Net();
            C::front (q.front, b); C::before (q.before, b); C::after (q.after, b); q.pots = C::mixer (q.mixer, b);
            for (auto* n : q.nets()) { [[maybe_unused]] const bool ok = n->prepare (fs); assert (ok); }
            q.press.prepare (fs, C::kRectifier[b]); q.open.prepare (fs, C::kRectifier[b]);
        }
        chain_.prepare (fs, 4096); lift_.set (-3.3, 3.3); cell_.set (-2.5, 4.5); last_.set (-3.3, 3.3);
        time_.prepare (fs, 60.0); out_.prepare (fs, 12.0); direct_.prepare (fs, 12.0); dip_.prepare (fs); repeat_.prepare (fs / kFilterStep, 12.0); echo_.prepare (fs / kFilterStep, 12.0);
    }
    void clear() noexcept override { for (auto& b : board_) b.rest(); chain_.clear(); lift_.reset(); cell_.reset(); last_.reset(); filtered_ = back_ = 0.0; count_ = 0; }
    void turn() noexcept { auto& b = board(); b.mixer.setPot (b.pots.repeat, 0.1 * repeat_.value()); b.mixer.setPot (b.pots.echo, 0.1 * echo_.value()); }
    void update (bool now) noexcept override
    {
        time_.to (0.001 * timeMs (time, note), now); repeat_.to (value (repeat), now); echo_.to (value (echo), now); out_.to (dsp::dbToGain (value (level)), now); direct_.to (share (direct), now);
        chain_.setChip (4096, C::kChain, Bucket::noise (share (noise)));
        if constexpr (C::kBoards > 1) dip_.to (choice (parts), now); else dip_.to (0, now);
        turn();
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double lag = 0.52e-3 + 9.0 / sampleRate();                      // of filters and compander
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { board().rest(); turn(); }
            if ((repeat_.moving() || echo_.moving()) && --count_ <= 0) { count_ = kFilterStep; repeat_.next(); echo_.next(); turn(); }
            auto& b = board(); const double out = out_.next(), dry = direct_.next();
            const double e = b.after.process (chain_.process (filtered_, chain_.clockFor (time_.next() - lag)));
            const double wet = cell_.process (b.open.expand (e, C::kLoad));
            b.mixer.process (wet);
            const double lift = lift_.process (b.front.process (kFullScaleVolts * 0.5 * ((double) l[i] + r[i])));
            const double pressed = b.press.compress (lift / 20.0e3 + b.mixer.out (1) / C::kRepeat);
            filtered_ = b.before.process (std::clamp (pressed, -2.5, 4.5));
            const double w = heard * last_.process (b.mixer.out (0)) / kFullScaleVolts;
            l[i] = (float) (out * (dry * l[i] + w)); r[i] = (float) (out * (dry * r[i] + w));
        }
    }

    std::array<Board, (size_t) C::kBoards> board_;
    Bucket chain_;
    Rails lift_, cell_, last_;
    Glide time_, out_, direct_, repeat_, echo_;
    Dip dip_;
    double filtered_ = 0.0, back_ = 0.0;
    int count_ = 0;
};
} // namespace

void addRoseBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.rose-bucket"; i.name = "Rose Bucket";
    i.reference = "Ibanez AD-9"; i.method = Method::circuit;
    i.note = "Solved from published component values: treble lift, companding, filters around transistor followers, both pots. Parts changes to the second production version, which lifts the treble higher and is brighter. "
             "The chip runs on 8.2 V; its limits are scaled from data for 5 V. The switching transistors and clock noise are left out, and the dry sound passes untouched. Noise, Level, Direct Level and Parts are added.";
    i.params = {
        timeParam ("time", "Delay Time", 10.0, 300.0, 260.0), knobParam ("repeat", "Repeat", 5.5), knobParam ("echo", "Delay Level", 8.0), noteParam(),
        percentParam ("noise", "Noise", 40.0), levelParam(), percentParam ("direct", "Direct Level", 100.0), choiceParam ("parts", "Parts", { "First version", "Second version" }, 0),
    };
    addBlock<Companded<RoseCircuit>> (r, i);
}
} // namespace mr::delay
