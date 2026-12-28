// The four-knob chorus of 1989, from the maker's own drawing: a soft pair of zener diodes around the lifting stage, wide
// filters around the delay line, a treble cut and a level that hear the chorus only, and a second jack that takes the
// plain guitar out of the first.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 9000.0;             // hertz: where the filters turn

// Jack behind its follower -> lifting stage. D3 and D4 are 3 V zeners back to back: they begin at two volts and hold near three.
void clearLift (Net& n)
{
    n.input ("e");
    n.C ("e", "a", 0.47e-6);   n.R ("a", "m", 47.0e3);
    n.C ("a", "x", 6.8e-9);    n.R ("x", "m", 10.0e3);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 100.0e-12);
    n.diodes ("m", "o", 5.1e-11, 0.201);
    n.opamp ("0", "m", "o");
    n.output ("o");
}
void clearBefore (Net& n)
{
    n.input ("in");
    n.C ("in", "h", 33.0e-9);  n.R ("h", "0", 100.0e3);
    n.R ("h", "a", 10.0e3);    n.C ("a", "0", 470.0e-12);
    n.R ("a", "b", 10.0e3);    n.C ("b", "e", 1.8e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "0", 220.0e-12);
    n.follower ("c", "e");
    n.C ("e", "f", 10.0e-6);   n.R ("f", "g", 4.7e3);      n.R ("g", "0", 100.0e3);
    n.output ("g");
}
// Delay line -> filter -> EQ, which is one resistor from 250k down to nothing in front of 1.2 nF. Returns that resistor.
int clearAfter (Net& n)
{
    n.input ("in");
    n.C ("in", "h", 33.0e-9);  n.R ("h", "0", 330.0e3);
    n.R ("h", "a", 10.0e3);    n.C ("a", "0", 470.0e-12);
    n.R ("a", "b", 10.0e3);    n.C ("b", "e", 1.8e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "0", 220.0e-12);
    n.follower ("c", "e");
    n.R ("e", "i", 1.0e3);
    const int eq = n.variable ("i", "k", 37.5e3);
    n.C ("k", "0", 1.2e-9);    n.C ("k", "p", 33.0e-9);    n.R ("p", "0", 1.0e6);
    n.follower ("p", "q");
    n.output ("q");
    return eq;
}
// Direct sound and chorus at the summing stage, which takes the lift away again. Returns the resistor of E.LEVEL: with it
// closed the chorus is still 16 dB below the direct sound, wide open it is 1.6 dB above.
int clearMixer (Net& n)
{
    n.input ("dry");           n.C ("dry", "d", 10.0e-6);  n.R ("d", "0", 1.0e6);     n.R ("d", "m", 47.0e3);
    n.input ("wet");
    const int level = n.variable ("wet", "v", 37.5e3);
    n.C ("v", "w", 10.0e-6);   n.R ("w", "0", 1.0e6);      n.R ("w", "m", 39.0e3);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 100.0e-12);  n.C ("m", "y", 6.8e-9);    n.R ("y", "o", 10.0e3);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 1.0e-6);    n.R ("z", "0", 100.0e3);
    n.output ("z");
    return level;
}

// The clock: a capacitor of 47p climbs through 150k from where the control voltage holds it to the threshold of the chip,
// half the supply, and is thrown back within a fixed time. A lower start means a longer way and a slower clock.
struct ClearClock
{
    static constexpr double kSupply = 8.1, kRest = 4.05, kJunction = 0.6;
    static constexpr double kFixed = 0.84e-6;                 // seconds: brings the published 100, 110 and 128 kHz of the same oscillator in the model before it
    static double hertz (double wiper) noexcept
    {
        const double held = std::max (-kJunction, 0.5 * (wiper - kJunction) - kJunction);        // follower, 4.7k over 4.7k, diode
        return 0.5 / (kFixed + 150.0e3 * 47.0e-12 * std::log ((kSupply - held) / (0.5 * kSupply)));
    }
    // Comparator and integrator run on the battery and swing 4.25 V up and 4.0 V down from the reference: 33k over 47k of
    // that is where the triangle turns, and as the two are not equal it falls a little faster than it climbs.
    static constexpr double kUp = 4.25, kDown = 4.0, kShare = 33.0 / 47.0;
    static double wave (double p) noexcept
    {
        const double t = leaning (p, kUp / (kUp + kDown));
        return kShare * (0.5 * (kUp + kDown) * t + 0.5 * (kDown - kUp));
    }
};

struct ClearControl { double clock, dry, wet; };

struct ClearVoice
{
    static constexpr double kSwing = 3.6;                     // op-amps on nine volts
    void prepare (double rate, int side)
    {
        *this = ClearVoice();
        clearLift (lift); clearBefore (before); eq = clearAfter (after); level = clearMixer (mixer);
        [[maybe_unused]] const bool ok = lift.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        input.set (rate, 1.0 / (2.0 * kPi * 1.0e6 * 47.0e-9)); second.set (rate, 1.0 / (2.0 * kPi * 100.0e3 * 1.0e-6));
        line.prepare ({ 1024, Bucket::ceilingAt (8.0), 0.25e-3 }, rate, 0xC41u + (uint32_t) side);
    }
    void reset() noexcept { lift.reset(); before.reset(); after.reset(); mixer.reset(); input.reset(); second.reset(); line.reset(); plain = 0.0; }
    double run (double x, const ClearControl& c) noexcept
    {
        const double in = rail (input.high (x), kSwing);
        plain = second.high (in);
        const double p = rail (lift.process (in), kSwing);
        const double wet = rail (after.process (line.process (before.process (p), c.clock)), kSwing);
        return rail (mixer.process (c.dry * p, c.wet * wet), kSwing);
    }
    Net lift, before, after, mixer;
    int eq = 0, level = 0;
    dsp::OnePole input, second;
    Bucket line;
    double plain = 0.0;                                       // what the second jack carries
};

class ClearwaterChorus : public SweptPedal<ClearVoice, ClearControl>
{
public:
    enum Param { elevel, tone, rate_, depth, output, mix, level, spread, notes };
    explicit ClearwaterChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    void build() override
    {
        SweptPedal::build();
        for (auto& l : lag_) l.seconds (fs(), 232.0e3 * 10.0e-9);
        both_.seconds (fs(), 0.008);
    }
    void panel() noexcept override
    {
        // 15k and what is left of a reverse-audio pot of 250k charge two capacitors of 10 uF back to back.
        speed (1.0 / (4.0 * (15.0e3 + speedPot (250.0e3, value (rate_) / 10.0)) * 5.0e-6 * ClearClock::kShare), 0.05, 20.0);
        reach_ = value (depth) / 10.0;
        for (auto& v : voice_) { v.after.set (v.eq, speedPot (250.0e3, value (tone) / 10.0) + 1.0); v.mixer.set (v.level, speedPot (250.0e3, value (elevel) / 10.0) + 1.0); }
        bothTo_ = picked (output) == 1 ? 1.0 : 0.0;
    }
    void clear() noexcept override { both_.snap (bothTo_); SweptPedal::clear(); }
    double steer (double p) const noexcept { return ClearClock::kRest + reach_ * ClearClock::wave (p); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (steer (p)); clock_[s] = ClearClock::hertz (lag_[s].value()); }
    void move (size_t s, double p) noexcept override { clock_[s] = ClearClock::hertz (lag_[s].next (steer (p))); }
    ClearControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_ * (1.0 - both_.value()), wetNow_ }; }
    void frame (double& l, double& r) noexcept override
    {
        const double s = both_.next (bothTo_);
        if (s < 1.0e-5) { SweptPedal::frame (l, r); return; }
        // A plug in the second jack: chorus alone from the first, the guitar as it came in from the second. One pedal has one input.
        const double middle = 0.5 * (l + r);
        l = dsp::lerp (l, middle, s); r = dsp::lerp (r, middle, s);
        sweep();
        const double gain = out_.next(); in_.next();
        const double a = gain * side (0, l), b = s > 0.99999 ? 0.0 : (linked() ? a : gain * side (1, r));
        l = a; r = dsp::lerp (b, gain * voice_[0].plain, s);
    }

    std::array<Lag, 2> lag_;
    Lag both_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double reach_ = 0.5, bothTo_ = 0.0;
};
} // namespace

void addClearwaterChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.clearwater-chorus";
    i.name = "Clearwater Chorus";
    i.reference = "BOSS CH-1 Super Chorus";
    i.method = Method::circuit;
    i.note = "The first version with a bucket-brigade line, part by part after the circuit diagram in the maker's service notes of April 1989: input, lifting stage with its two zener diodes, both filters, EQ, E.Level, mixer and oscillator. "
             "EQ and E.Level act on the chorus alone, and the chorus never quite goes. Output A + B is a plug in both jacks: chorus alone on the left, the plain guitar on the right. "
             "The way of the clock follows from its parts; the time it needs to turn round is set by figures measured on the CE-2, whose oscillator is built the same. The knee of the zeners, the swing of the op-amps, noise and distortion of the line are those of data sheets. The later version with a digital chip is not modelled. "
             "Mix, Level, Spread and Note are additions.";
    i.params = {
        knob ("elevel", "E.Level", 6.0f),
        knob ("eq", "EQ", 6.0f),
        speedKnob ("rate", "Rate", 5.0f),
        knob ("depth", "Depth", 5.0f),
        choice ("output", "Output", { "A (mono)", "A + B" }, 0),
    };
    addExtras (i.params, -0.6f);
    addBlock<ClearwaterChorus> (r, i);
}
} // namespace mr::modulation
