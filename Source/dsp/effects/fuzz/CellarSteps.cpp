// A fuzz and the note two octaves below, cut out of the same envelope.
//
// One op-amp makes a square of everything, a second one with a little hysteresis turns it into a
// clock, two flip-flops divide that by four. Neither the square nor the divided one has a level of
// its own: both are the voltage of a peak rectifier, chopped by a transistor. That is why the pedal
// stops as if a door were shut, and why the top of every low wave sags.
//
//   input network, op-amp with its feedback      solved, the op-amp with its slope and its limits
//   coupling and Schmitt trigger                 one pole, the moment of the crossing between two samples
//   voltage doubler                              one diode at a time, solved
//   two choppers, blend, output network          solved; a chopper that moves within a step counts for
//                                                the part of the step in which it was there
//
// Volts from the bias rail in front of the trigger, from ground behind it.

#include "../drive/ChipDrive.h"
#include "../dynamics/Kernel.h"
#include "../filter/FilterBlock.h"

namespace mr::fuzz
{
namespace
{
class CellarCircuit
{
public:
    static constexpr double kSupply = 8.7;          // behind the diode that guards against a wrong plug

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        // 150k and 10 nF into 1M beside 1 nF: two real poles.
        const double b = 150.0e3 * 10.0e-9 + 1.0e6 * 1.0e-9 + 1.0e6 * 10.0e-9, c = 150.0e3 * 10.0e-9 * 1.0e6 * 1.0e-9, root = std::sqrt (b * b - 4.0 * c);
        const double slow = 0.5 * (b + root), fast = 0.5 * (b - root);
        inGain_ = 1.0e6 * 10.0e-9 / slow; inK_ = 0.5 / (rate * slow + 0.5); topK_ = 0.5 / (rate * fast + 0.5);
        // 470k beside 300 pF against 1k and 10 uF.
        r4_ = 0.5 / (rate * 10.0e-6); g3_ = 300.0e-12 * rate * (1.0 + drive::chip::kLinger); y1_ = 1.0 / (1.0e3 + r4_);
        const double over = 1.0 / 470.0e3 + g3_, all = 1.0 / (over + y1_);
        share_ = over * all; from1_ = y1_ * all * r4_; from3_ = all;
        amp_.prepare (kChip, rate, share_); amp_.loop (share_);
        crossK_ = 0.5 / (rate * 47.0e-9 * 56.0e3 + 0.5);
        r6_ = 0.5 / (rate * 1.0e-6); per7_ = 1.0 / (rate * 1.0e-6);
        r8_ = 0.5 / (rate * 47.0e-9); g9_ = 2.0 * rate * 10.0e-9;
        setBlend (0.5); reset();
    }
    // Share of the blend track between the octave's end and its grounded wiper.
    void setBlend (double fraction) noexcept { gA_ = 1.0 / (kTrack * (1.0 - fraction) + 1.0); gB_ = 1.0 / (kTrack * fraction + 1.0); }
    void setDivider (int octaves) noexcept   { octaves_ = octaves; }

    void reset() noexcept
    {
        amp = {}; in_ = top_ = leg_ = back_ = cross_ = held_ = 0.0;
        high_ = true; one_ = two_ = false;
        e6_ = envelope_ = diode_ = 0.0; e8_ = h9_ = 0.0;
    }

    double run (double volts) noexcept
    {
        double step = (volts - in_) * inK_; const double low = step + in_; in_ = low + step;
        step = ((volts - low) * inGain_ - top_) * topK_; const double b = step + top_; top_ = b + step;
        const double foot = from1_ * leg_ - from3_ * back_, y = amp_.run (amp, b, foot), n = share_ * y + foot;
        leg_ += 2.0 * (n - leg_ * r4_) * y1_;
        back_ = (1.0 + drive::chip::kLinger) * g3_ * (y - n) - drive::chip::kLinger * back_;

        // The clock: how much of the step had passed when the trigger turned over; 1: it did not.
        step = (y - cross_) * crossK_; const double drift = step + cross_; cross_ = drift + step;
        const double v = y - drift, edge = high_ ? kMargin : -kMargin;
        double was = 1.0; const bool lowBefore = ! high_, divided = octaves_ > 1 ? two_ : one_;
        if (high_ ? v > edge : v < edge)
        {
            was = std::clamp ((edge - held_) / (v - held_), 0.0, 1.0);
            high_ = ! high_;
            if (! high_) { one_ = ! one_; if (one_) two_ = ! two_; }     // the transistor lets go: a rising clock
        }
        held_ = v;
        const auto part = [was] (bool before, bool now) { return (before ? was : 0.0) + (now ? 1.0 - was : 0.0); };
        const double fuzzOn = part (lowBefore, ! high_), octaveOn = part (divided, octaves_ > 1 ? two_ : one_);

        // The doubler charges in one direction and lifts in the other.
        const double open = y - e6_; double amps = 0.0;
        if (open > envelope_ + 0.2)
        {
            diode_ = dynamics::solvePort (open - envelope_, -(kAmpOhms + r6_ + 0.5 * per7_), std::max (diode_, 0.0), kDiode.vt, amps, count_, conduct);
            envelope_ += amps * per7_;
        }
        else if (open < -0.2) { diode_ = dynamics::solvePort (-open, -(kAmpOhms + r6_), std::max (diode_, 0.0), kDiode.vt, amps, count_, conduct); amps = -amps; }
        else diode_ = 0.0;
        e6_ += 2.0 * r6_ * amps;

        // Both choppers: 56k and 56k from the envelope while it is open, 56k from ground while it is shut.
        const double g1 = fuzzOn * kG + (1.0 - fuzzOn) * 0.5 * kG, g2 = octaveOn * kG + (1.0 - octaveOn) * 0.5 * kG;
        const double i1 = (1.0 - fuzzOn) * 0.5 * kG * envelope_, i2 = (1.0 - octaveOn) * 0.5 * kG * envelope_;
        const double sa = 1.0 / (g1 + gA_ + kG), sb = 1.0 / (g2 + gB_ + kG);
        const double thr = 1.0 / (2.0 * kG - kG * kG * (sa + sb)), thv = kG * (i1 * sa + i2 * sb) * thr;
        const double k = 1.0 / (thr + r8_), o = ((thv - e8_) * k + h9_) / (k + g9_ + 1.0 / kTrack), i8 = (thv - e8_ - o) * k;
        e8_ += 2.0 * r8_ * i8; h9_ = 2.0 * g9_ * o - h9_;
        const double m = thv - i8 * thr, a = (i1 + kG * m) * sa, c = (i2 + kG * m) * sb;
        const double drain = envelope_ * kG * (1.0 + fuzzOn + octaveOn) + 0.5 * kG * ((1.0 - fuzzOn) * (envelope_ - a) + (1.0 - octaveOn) * (envelope_ - c));
        envelope_ = std::max (0.0, envelope_ - drain * per7_);
        if (envelope_ < 1.0e-12) envelope_ = 0.0;
        return o;
    }
    double envelope() const noexcept    { return envelope_; }
    long long failures() const noexcept { return count_.failures; }

    drive::chip::OpAmp::State amp;

private:
    // RC4558 on one supply: 3 MHz, 1.7 V/us, and it stays a volt away from either end.
    static constexpr drive::chip::Chip kChip { 3.0e6, 1.7e6, 1.7e6, 1.0e5, 3.3 };
    static constexpr double kTrack = 50.0e3, kG = 1.0 / 56.0e3, kMargin = 3.3 * 10.0 / 1010.0, kAmpOhms = 120.0;
    static constexpr dynamics::Junction kDiode {};
    static constexpr auto conduct = [] (double v, double& i, double& d) { kDiode.eval (v, i, d); };

    drive::chip::OpAmp amp_;
    dynamics::SolverCount count_;
    double rate_ = 192000.0, inGain_ = 1.0, inK_ = 0.0, topK_ = 1.0, r4_ = 0.0, g3_ = 0.0, y1_ = 0.0, share_ = 1.0, from1_ = 0.0, from3_ = 0.0;
    double crossK_ = 0.0, r6_ = 0.0, per7_ = 0.0, r8_ = 0.0, g9_ = 0.0, gA_ = 1.0, gB_ = 1.0;
    double in_ = 0.0, top_ = 0.0, leg_ = 0.0, back_ = 0.0, cross_ = 0.0, held_ = 0.0, e6_ = 0.0, envelope_ = 0.0, diode_ = 0.0, e8_ = 0.0, h9_ = 0.0;
    int octaves_ = 2;
    bool high_ = true, one_ = false, two_ = false;
};

class CellarSteps : public filter::FilterBlock
{
public:
    enum Param { output, blendKnob, octaves, mix };
    explicit CellarSteps (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.25; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Envelope"; }           // volts
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 4;
    static constexpr double kTrim = 1.9;            // the original stays below what goes in; this brings Output at 8 to it

    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver); } }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override
    {
        const double m = value (mix) / 100.0;
        return { m * kTrim * filter::trackFraction (filter::Track::audio, value (output) / 10.0), 1.0 - m };
    }
    void control() noexcept override
    {
        for (auto& s : side_) { s.circuit.setBlend (filter::trackFraction (filter::Track::audio, value (blendKnob) / 10.0)); s.circuit.setDivider (selected (octaves) == 0 ? 2 : 1); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.circuit.run (v); }) / kFullScaleVolts;
        if (side == 0) shown_.store ((float) s.circuit.envelope(), std::memory_order_relaxed);
    }

private:
    struct Side { dsp::Oversampler over; CellarCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addCellarSteps (Registry& r)
{
    using namespace filter;
    EffectInfo i;
    i.id = "fuzz.cellar"; i.name = "Cellar Steps"; i.category = "Fuzz"; i.reference = "MXR Blue Box";
    i.method = Method::circuit;
    i.note = "Solved from the values of a published redrawing: input network, op-amp with its slope and limits, trigger, voltage doubler, both choppers and the output network. "
             "The two flip-flops are logic. The transistors that chop are switches, and the op-amp's limits are a data sheet's, not a measured pedal's. "
             "It follows one note at a time, best above the fifth fret. A fixed gain of 6 dB behind the circuit, One down and Mix are additions.";
    i.params = { knob ("output", "Output", 8.0f), knob ("blend", "Blend", 6.5f),
                 choice ("octaves", "Octave", { "Two down", "One down" }, 0), percent ("mix", "Mix", 100.0f) };
    addBlock<CellarSteps> (r, i);
}
} // namespace mr::fuzz
