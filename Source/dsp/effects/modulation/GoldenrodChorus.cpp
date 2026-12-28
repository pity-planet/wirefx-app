// The yellow chorus of 1979 with a mains cable: a delay line of 2048 stages whose clock follows the sweep exponentially, a
// WIDTH control that fades from a delay set by hand to one that swings, and two outputs with the delayed sound in opposite phase.
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 9000.0, kUp = 4.2, kDown = 4.9;       // op-amps on 12 V, resting at 6.3 V

// Input follower -> lifting stage. Returns the resistor in line with the contact that takes 12 dB away.
int goldLift (Net& n)
{
    n.input ("d");
    n.R ("d", "m", 47.0e3);    n.R ("d", "a", 4.7e3);      n.C ("a", "m", 2.2e-9);
    n.R ("m", "o", 68.0e3);    const int contact = n.variable ("m", "o", 1.0e9);
    n.opamp ("0", "m", "o");
    n.output ("o");
    return contact;
}
void goldBefore (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 4.7e3);    n.C ("a", "0", 3.3e-9);
    n.R ("a", "b", 100.0e3);   n.C ("b", "e", 1.0e-9);     n.R ("b", "c", 18.0e3);    n.C ("c", "0", 82.0e-12);
    n.follower ("c", "e");
    n.R ("e", "f", 15.0e3);    n.C ("f", "g", 1.0e-9);     n.R ("f", "h", 15.0e3);    n.C ("h", "0", 470.0e-12);
    n.follower ("h", "g");
    n.C ("g", "i", 0.1e-6);    n.R ("i", "0", 300.0e3);
    n.output ("i");
}
// Delay line -> second stage of the output side, which takes the lift away. The contact gives back 9 dB here.
int goldAfter (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 43.0e3);   n.C ("a", "e", 470.0e-12);  n.R ("a", "b", 43.0e3);    n.C ("b", "0", 330.0e-12);
    n.follower ("b", "e");
    n.R ("e", "f", 20.0e3);    n.C ("f", "g", 2.2e-9);     n.R ("f", "h", 20.0e3);    n.C ("h", "0", 150.0e-12);
    n.follower ("h", "g");
    n.R ("g", "x", 21.0e3);    n.R ("x", "m", 47.0e3);     const int contact = n.variable ("x", "m", 1.0e9);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 2.2e-9);
    n.opamp ("0", "m", "o");
    n.output ("o");
    return contact;
}

// 2048 stages, 1024 packets of charge. The input is taken at every clock edge, between the host's samples where it falls there,
// and the output stands still until the next one; what leaves here is its mean over a sample.
class GoldLine
{
public:
    void prepare (double rate, uint32_t seed) noexcept { rate_ = rate; seed_ = seed; hiss_ = 0.35e-3 * std::sqrt (3.0 * rate / 40000.0); reset(); }
    void reset() noexcept { packet_.fill (0.0); at_ = 0; held_ = a_ = b_ = c_ = 0.0; edge_ = 0.5; noise_ = dsp::Noise (seed_); }
    double run (double d, double clock) noexcept
    {
        const double gap = rate_ / clock, k1 = 0.5 * (c_ - a_), k2 = a_ - 2.5 * b_ + 2.0 * c_ - 0.5 * d, k3 = 0.5 * (d - a_) + 1.5 * (b_ - c_);
        double area = 0.0, from = 0.0;
        while (edge_ < 1.0)
        {
            area += held_ * (edge_ - from); from = edge_;
            const double v = ((k3 * edge_ + k2) * edge_ + k1) * edge_ + b_;
            held_ = packet_[at_];                                             // went in 1024 edges ago
            packet_[at_] = v / std::sqrt (1.0 + v * v * (1.0 / (kFull * kFull)));
            at_ = (at_ + 1) & (kPackets - 1);
            edge_ += gap;
        }
        edge_ -= 1.0; area += held_ * (1.0 - from);
        a_ = b_; b_ = c_; c_ = d;
        return area + hiss_ * noise_.next() * std::sqrt (1.0e5 / clock);
    }
    static constexpr size_t kPackets = 1024;
private:
    static constexpr double kFull = 3.8;                                    // volts: 2.5 % of distortion at 1.2 V rms on this supply
    std::array<double, kPackets> packet_ {};
    size_t at_ = 0;
    double rate_ = 96000.0, held_ = 0.0, a_ = 0.0, b_ = 0.0, c_ = 0.0, edge_ = 0.5, hiss_ = 0.0;
    uint32_t seed_ = 1;
    dsp::Noise noise_;
};

struct GoldControl { double clock, dry, wet; };

struct GoldVoice
{
    void prepare (double rate, int side)
    {
        *this = GoldVoice();
        contactIn = goldLift (lift); goldBefore (before); contactOut = goldAfter (after);
        [[maybe_unused]] const bool ok = lift.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact);
        assert (ok);
        input.set (rate, 1.0 / (2.0 * kPi * 1.0e6 * 0.1e-6)); output.set (rate, 1.0 / (2.0 * kPi * 30.0e3 * 15.0e-6));
        line.prepare (rate, 0x60D1u + (uint32_t) side);
    }
    void reset() noexcept { lift.reset(); before.reset(); after.reset(); input.reset(); output.reset(); line.reset(); }
    double run (double x, const GoldControl& c) noexcept
    {
        const double d = rail (input.high (x), kUp, kDown);
        const double w = rail (after.process (line.run (before.process (rail (lift.process (d), kUp, kDown)), c.clock)), kUp, kDown);
        // Two inversions so far: this is the second output. The first one gets it through a third.
        return output.high (rail (c.dry * d + c.wet * w, kUp, kDown));
    }
    Net lift, before, after;
    dsp::OnePole input, output;
    GoldLine line;
    int contactIn = 0, contactOut = 0;
};

// Everything between the three knobs and the clock, in volts on the 12 V supply.
struct GoldSweep
{
    static constexpr double kMiddle = 12.0 * 16.0 / 29.0;                    // 13k over 16k
    // The comparator swings 4.2 V up and 5.4 V down from there, and the triangle turns at 82 / 100 of that.
    static constexpr double kHigh = 4.2, kLow = 5.4, kPart = 0.82, kSpan = kPart * (kHigh + kLow);
    static constexpr double kRising = (kSpan / kLow) / (kSpan / kLow + kSpan / kHigh);
    static double hertz (double ohms) noexcept { return 1.0 / (ohms * 7.5e-6 * (kSpan / kLow + kSpan / kHigh)); }
    static double triangle (double p) noexcept { return kPart * 0.5 * (kLow - kHigh) + 0.5 * kSpan * leaning (p, kRising); }
    // 100k into 22k and two diodes, then an amplifier with a gain of 6.56 between the rails.
    static double rounded (double volts) noexcept
    {
        double d = 0.1 * volts;
        for (int k = 0; k < 60; ++k)
        {
            const double e = d / (1.752 * circuit::kVt), i = 5.04e-9 * std::sinh (e), g = 5.04e-9 * std::cosh (e) / (1.752 * circuit::kVt);
            d -= std::clamp (((d - volts) / 100.0e3 + d / 22.0e3 + i) / (1.0 / 100.0e3 + 1.0 / 22.0e3 + g), -0.05, 0.05);
        }
        return std::clamp (kMiddle + (1.0 + 1000.0 / 180.0) * d, 1.3, 10.7);
    }
    // Wiper of MANUAL through 300k, 510k to the supply, 1M to ground.
    static double byHand (double turn) noexcept { return (12.0 / 510.0 + 12.0 * turn / 300.0) / (1.0 / 510.0 + 1.0 / 300.0 + 1.0 / 1000.0); }
    // A millionth of an ampere per volt through 3k, on top of a transistor's junction, at the base of a second one: its current,
    // and with it the clock, doubles every 6 V. The trimmer puts the long end of MANUAL at 16 ms.
    static double clock (double volts) noexcept { return 1024.0 / 0.016 * std::exp (3.0e3 * 1.0e-6 * (volts - byHand (0.0)) / circuit::kVt); }
};

class GoldenrodChorus : public SweptPedal<GoldVoice, GoldControl>
{
public:
    enum Param { manual, width, speed_, output, contact, mix, level, spread, notes };
    explicit GoldenrodChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.2; }

private:
    void build() override
    {
        SweptPedal::build();
        swing_.fill (-6.0, 6.0, GoldSweep::rounded);
        for (auto& l : lag_) l.seconds (fs(), 3.26e3 * 2.2e-6);
        side_.seconds (fs(), 0.010); pad_.seconds (fs(), 0.010);
    }
    bool mayLink() const noexcept override { return SweptPedal::mayLink() && target (output) == 0.0f && side_.value() < -0.9999; }
    void clear() noexcept override { side_.snap (sideTo_); pad_.snap (padTo_); tick_ = 0; setContact(); SweptPedal::clear(); }
    void panel() noexcept override
    {
        speed (GoldSweep::hertz (4.7e3 + speedPot (500.0e3, value (speed_) / 10.0)), 0.05, 20.0);
        hand_ = GoldSweep::byHand (value (manual) / 10.0); share_ = value (width) / 10.0;
        sideTo_ = picked (output) == 1 ? 1.0 : -1.0; padTo_ = picked (contact) == 1 ? 1.0 : 0.0;
    }
    // Both contacts close together, within some milliseconds.
    void setContact() noexcept { const double open = std::pow (1.0e6, 1.0 - pad_.value()); for (auto& v : voice_) { v.lift.set (v.contactIn, 22.0e3 * open); v.after.set (v.contactOut, 4.7e3 * open); } }
    double wiper (double p) const noexcept { return dsp::lerp (hand_, swing_ (GoldSweep::triangle (p)), share_); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (wiper (p)); clock_[s] = GoldSweep::clock (lag_[s].value()); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { side_.next (sideTo_); if (std::abs (pad_.value() - padTo_) > 1.0e-4) { pad_.next (padTo_); if ((tick_ = (tick_ + 1) % kStep) == 0) setContact(); } }
        clock_[s] = GoldSweep::clock (lag_[s].next (wiper (p)));
    }
    GoldControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, s == 0 ? -wetNow_ : wetNow_ * side_.value() }; }

    Curve swing_;
    std::array<Lag, 2> lag_;
    Lag side_, pad_;
    std::array<double, 2> clock_ { 9.0e4, 9.0e4 };
    double hand_ = 7.0, share_ = 0.5, sideTo_ = -1.0, padTo_ = 0.0;
    int tick_ = 0;
};
} // namespace

void addGoldenrodChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.goldenrod-chorus";
    i.name = "Goldenrod Chorus";
    i.reference = "MXR M-134 Stereo Chorus (1979)";
    i.method = Method::circuit;
    i.note = "The first M-134 with its three knobs, stage by stage after the maker's own drawing, number 134-4001: lift of the treble, five poles in front of a line of 2048 stages, four behind it, and the two summing stages. "
             "Width does not only open the sweep: it fades from the delay that Manual sets to the oscillator, so with Width at its end Manual is silent. The clock follows both exponentially. Output 1 carries the guitar less the delayed sound, output 2 the guitar plus it: Mono is output 1 alone, Stereo both. "
             "A few resistors that the scan leaves unclear are chosen so that the filters come out even. One transistor of the clock is taken as the diode it has to be for the parts around it to work. Its trimmer is set for a longest delay of 16 ms, the figure that the manual of the later five-knob model prints; that model has another circuit and is not this one. The two small switches inside, one before the line and one behind it, are thrown together here: closed they give 12 dB less into the line and most of it back afterwards. "
             "Mix, Level, Spread and Note are additions.";
    i.params = {
        knob ("manual", "Manual", 5.0f),
        knob ("width", "Width", 5.0f),
        speedKnob ("speed", "Speed", 4.0f),
        choice ("output", "Output", { "Mono", "Stereo" }, 0),
        choice ("contact", "Switches (inside)", { "Open", "Closed" }, 0),
    };
    addExtras (i.params, -0.8f);
    addBlock<GoldenrodChorus> (r, i);
}
} // namespace mr::modulation
