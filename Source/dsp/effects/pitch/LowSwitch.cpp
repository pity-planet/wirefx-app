// Octave divider that turns the wave over and lets two filters decide how much of the trick is heard.
//
// Every second time the string's wave passes its last peak, a transistor turns an amplifier from plus to
// minus. Two things make this one what it is. The transistor's gate moves through 13.5k and 22 nF, so it
// does not switch, it leans over within a third of a millisecond. And both filters are made of capacitors that
// a pot lifts off the ground: High Filter lets the fuzz of the turning through, Bass Filter is a resonant
// low-pass that Sub puts in. Sub also takes the treble away from what the detector sees, or gives it back.
//
//   detector filter, both filters                     solved nets
//   amplifier with its two couplings and the switch   solved by hand, the switch is a resistance that moves
//   peak holders, comparators, latch, flip-flop       logic with the drawn time constant; the moment of a
//                                                     crossing is taken between two samples
#include "PitchBlock.h"

#include "../../core/CircuitEffect.h"
#include "../dynamics/Kernel.h"

namespace mr::pitch
{
namespace
{
class LowSwitchCircuit
{
public:
    void prepare (double rate) noexcept
    {
        rate_ = rate; in_.set (rate, 1.0 / (2.0 * kPi * 100.0e-9 * 100.0e3)); mellow_.set (rate, 1.0 / (2.0 * kPi * 10.0e3 * 22.0e-9));
        g5_ = 2.0 * rate * 100.0e-9; perStep_ = 1.0 / rate;
        slack_ = std::exp (-1.0 / (rate * 180.0e3 * 50.0e-9)); buildDetector (true); buildFilters (true); reset();
    }
    void setSub (bool on) noexcept { if (on != sub_) { sub_ = on; buildDetector (false); } }
    // Ohms of the two pots.
    void setFilters (double high, double bass) noexcept { high_ = high; bass_ = bass; buildFilters (false); }
    void reset() noexcept
    {
        const double zero[1] { 0.0 }; in_.reset(); mellow_.reset(); detector_.settle (zero); filters_.settle (zero);
        top_ = bottom_ = before_ = gapBefore_ = 0.0; set_ = turned_ = false; gate_ = 0.0; h5_ = h6_ = 0.0;
    }
    struct Out { double dry, high, bass; };
    Out run (double volts) noexcept
    {
        const double f = in_.high (volts), u[1] { f };
        // --- who is next: the wave against its own last peaks
        const double o = std::clamp (detector_.out (0, u), -3.4, 3.2); detector_.advance (u);
        const double fast = o * 100.0 / 110.0, slow = mellow_.low (o);
        const double middle = 0.5 * (top_ + bottom_), half = 0.5 * (top_ - bottom_) * slack_;
        top_ = std::max (middle + half, slow); bottom_ = std::min (middle - half, slow);
        double part = 1.0; const bool was = turned_; const double gap = fast - top_;
        if (gap > kMargin) { if (set_) { set_ = false; turned_ = ! turned_; part = gap > gapBefore_ ? std::clamp ((kMargin - gapBefore_) / (gap - gapBefore_), 0.0, 1.0) : 0.0; } }
        else if (fast < bottom_ - kMargin) set_ = true;
        gapBefore_ = gap;

        // --- the gate leans over: 27k from the flip-flop, 27k to ground, 22 nF
        const auto lean = [this] (double t, bool on) { gate_ += (1.0 - std::exp (-t * perStep_ / (13.5e3 * 22.0e-9))) * ((on ? 0.0 : -4.4) - gate_); };
        if (was == turned_) gate_ += kLean() * ((turned_ ? 0.0 : -4.4) - gate_); else { lean (part, was); lean (1.0 - part, turned_); }
        const double open = std::clamp (1.0 - gate_ / kPinch, 0.0, 1.0), gj = open / 350.0 + 1.0 / 150.0e3;

        // --- 100 nF, the switch to ground, 100 nF, 100k; then 10k, 27k and 15k round the op-amp
        const double g6 = g5_, gp = 1.0 / 100.0e3, tie = g6 / (g6 + gp), w = (g5_ * f - h5_ + h6_ * (1.0 - tie)) / (g5_ + gj + g6 * (1.0 - tie)), p = (g6 * w - h6_) / (g6 + gp);
        h5_ = 2.0 * g5_ * (f - w) - h5_; h6_ = 2.0 * g6 * (w - p) - h6_;
        const double y = std::clamp (p * (1.0 + 15.0e3 * (1.0 / 10.0e3 + 1.0 / 27.0e3)) - 1.5 * f, -3.8, 3.2), v[1] { y };
        const Out out { f, filters_.out (0, v), std::clamp (filters_.out (1, v), -3.8, 3.2) }; filters_.advance (v);
        return out;
    }
private:
    static constexpr double kMargin = 1.5e-3, kPinch = -1.8;
    double kLean() const noexcept { return lean_; }
    void buildDetector (bool rest) noexcept
    {
        // 1 the string, 2 inverting input, 3 out, 4 between the two 22 nF, 5 their far end, 6 below 22k
        dynamics::Net<6, 2, 3, 1, 1> n;
        n.source (1, 0); n.opamp (1, 2, 3); n.r (3, 2, 33.0e3); n.c (2, 4, 22.0e-9); n.c (4, 5, 22.0e-9); n.r (4, 0, 18.0e3); n.r (3, 5, 15.0e3); n.r (2, 6, 22.0e3); n.c (6, 0, 100.0e-9);
        if (! sub_) n.r (5, 0, 680.0);
        n.out (0, 3);
        if (rest) n.reduce (rate_, detector_); else n.reduceMoving (rate_, detector_);
        lean_ = 1.0 - std::exp (-perStep_ / (13.5e3 * 22.0e-9));
    }
    void buildFilters (bool rest) noexcept
    {
        // 1 the amplifier, 2 and 3 behind 4.7k and 22k, 4 below their capacitors, 5 behind 18k, 6 the second op-amp, 7 its output, 8 its other input
        dynamics::Net<8, 2, 6, 1, 2> n;
        n.source (1, 0); n.r (1, 2, 4.7e3); n.c (2, 4, 150.0e-9); n.r (2, 3, 22.0e3); n.c (3, 4, 150.0e-9); n.r (4, 0, high_ + 1.0); n.c (4, 0, 22.0e-9);
        n.r (3, 5, 18.0e3); n.c (5, 7, 47.0e-9); n.r (5, 6, bass_ + 1.0); n.c (6, 0, 22.0e-9); n.opamp (6, 8, 7); n.r (8, 0, 47.0e3); n.r (8, 7, 47.0e3); n.c (8, 7, 22.0e-9);
        n.out (0, 3); n.out (1, 7);
        if (rest) n.reduce (rate_, filters_); else n.reduceMoving (rate_, filters_);
    }
    dsp::OnePole in_, mellow_;
    dynamics::Net<6, 2, 3, 1, 1>::Model detector_ {};
    dynamics::Net<8, 2, 6, 1, 2>::Model filters_ {};
    double rate_ = 96000.0, perStep_ = 1.0, g5_ = 0.0, slack_ = 1.0, lean_ = 0.0, high_ = 50.0e3, bass_ = 50.0e3;
    double top_ = 0.0, bottom_ = 0.0, before_ = 0.0, gapBefore_ = 0.0, gate_ = 0.0, h5_ = 0.0, h6_ = 0.0;
    bool sub_ = true, set_ = false, turned_ = false;
};

class LowSwitch : public PitchBlock
{
public:
    enum Param { high, bass, sub, blend, level };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return 0.3; }
    void reset() noexcept override
    {
        for (auto* g : { &high_, &bass_, &blend_, &level_, &sub_ }) g->snap();
        circuit_.setSub (isOn (sub)); circuit_.setFilters (high_.value(), bass_.value()); circuit_.reset(); over_.reset(); count_ = 0; showVoiceDelay (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0)
            {
                count_ = kStep; const double h = high_.value(), l = bass_.value();
                if (high_.next() != h || bass_.next() != l) circuit_.setFilters (high_.value(), bass_.value());
                circuit_.setSub (sub_.target() > 0.5);
            }
            const double m = blend_.next(), s = sub_.next();
            const double y = over_.process (mono (b, i) * kFullScaleVolts, [&] (double v) { const auto o = circuit_.run (v); return (1.0 - m) * o.dry + m * (o.high + s * (o.bass - o.high)); });
            b.left[i] = b.right[i] = (float) (level_.next() * y / kFullScaleVolts);
        }
    }
private:
    static constexpr int kOver = 2, kStep = 16;
    void setUp (int) override
    {
        over_.setFactor (kOver); circuit_.prepare (fs() * kOver);
        high_.prepare (fs() / kStep, 12.0); bass_.prepare (fs() / kStep, 12.0); blend_.prepare (fs(), 10.0); level_.prepare (fs(), 10.0); sub_.prepare (fs(), 6.0);
    }
    void changed (int) noexcept override
    {
        // Bass Filter sinks to the left, High Filter opens to the right.
        high_.set (100.0e3 * value (high) / 10.0); bass_.set (100.0e3 * (1.0 - value (bass) / 10.0)); blend_.set (value (blend) / 10.0); level_.set (gain (level)); sub_.set (isOn (sub) ? 1.0 : 0.0);
    }
    LowSwitchCircuit circuit_;
    dsp::Oversampler over_;
    Glide high_, bass_, blend_, level_, sub_;
    int count_ = 0;
};
} // namespace

void addLowSwitch (Registry& r)
{
    EffectInfo i;
    i.id = "pitch.low-switch"; i.name = "Low Switch"; i.category = "Pitch"; i.reference = "Electro-Harmonix Octave Multiplexer"; i.method = Method::circuit;
    i.note = "Solved from the values of a published redrawing: the filter in front of the detector, the amplifier that is turned over with the slow gate of its transistor, both tone filters and the blend. "
             "Peak holders, comparators and flip-flops are logic with the drawn time constant. The transistor's resistance and pinch-off are typical, the comparators' margin is ours. "
             "It follows one note at a time. The separate dry output is left out; Level is an addition.";
    i.params = { knob ("high", "High Filter", Unit::none, 0.0f, 10.0f, 4.0f), knob ("bass", "Bass Filter", Unit::none, 0.0f, 10.0f, 5.0f), toggle ("sub", "Sub", true),
                 knob ("blend", "Blend", Unit::none, 0.0f, 10.0f, 6.0f), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -4.0f) };
    addBlock<LowSwitch> (r, i);
}
} // namespace mr::pitch
