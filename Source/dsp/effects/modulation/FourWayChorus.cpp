// Four machines on one switch: a frozen filter, a flanger, a chorus and a short echo. Half a
// delay chip serves the first two, three halves in a row the others, all of it between a
// compressor and an expander with the feedback going through both.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
// Buffered input, output of the expander at the wiper of FEEDBACK -> what the compressor's
// cell gets, as volts at its own 20k. 18k with 4.7 nF beside it lift the treble.
void fourWayInto (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 18.0e3);   n.C ("in", "a", 4.7e-9);    n.C ("a", "b", 1.0e-6);   n.R ("b", "m", 20.0e3);
    n.input ("back");          n.C ("back", "c", 10.0e-9); n.R ("c", "m", 27.0e3);
    n.R ("m", "o", 20.0e3);
    n.opamp ("0", "m", "o");
    n.output ("o");
}
// Three poles in front of the first two chips, and behind the last filter once more.
void fourWaySteep (Net& n, double last)
{
    n.input ("in");
    n.R ("in", "a", 3.01e3);   n.C ("a", "0", 18.0e-9);
    n.R ("a", "b", 3.01e3);    n.C ("b", "e", 47.0e-9);
    n.R ("b", "c", 3.01e3);    n.C ("c", "0", last);
    n.follower ("c", "e");
    n.output ("e");
}
void fourWayRecovery (Net& n)
{
    n.input ("in");
    n.R ("in", "h", 1.2e3);    n.C ("h", "0", 1.0e-9);     n.C ("h", "k", 0.1e-6);   n.R ("k", "0", 100.0e3);
    n.R ("k", "a", 3.01e3);    n.C ("a", "o", 1.5e-9);
    n.R ("a", "b", 6.19e3);    n.C ("b", "0", 2.7e-9);
    n.opamp ("b", "m", "o");
    n.R ("m", "o", 46.4e3);    n.R ("m", "0", 15.8e3);
    n.output ("o");
}
// Expander, dry -> jack, and the top of the FEEDBACK pot.
void fourWayOut (Net& n)
{
    n.input ("wet");           n.R ("wet", "a", 1.0e3);    n.R ("a", "b", 750.0);    n.C ("b", "0", 47.0e-9);
    n.R ("a", "0", 11.0e3);
    n.R ("a", "x", 4.7e3);
    n.input ("dry");           n.R ("dry", "x", 4.7e3);
    n.C ("x", "z", 4.7e-6);    n.R ("z", "0", 47.0e3);
    n.output ("z");            n.output ("a");
}

struct FourWayControl { double clock, dry, wet, feedback, entry; bool longWay; };

struct FourWayVoice
{
    static constexpr double kSwing = 6.3;                     // 15 V supply
    static constexpr double kEven = 1.9;                      // trimmer at the expander: wet as loud as dry in the bass, 18k in front of 20k are undone

    void prepare (double rate, int side)
    {
        *this = FourWayVoice();
        fourWayInto (into); fourWaySteep (before, 2.7e-9); fourWayRecovery (after); fourWaySteep (last, 2.2e-9); fourWayOut (loop); fourWayOut (jack);
        [[maybe_unused]] const bool ok = into.prepare (rate) && before.prepare (rate, 4000.0) && after.prepare (rate, 12000.0) && last.prepare (rate, 4000.0) && loop.prepare (rate) && jack.prepare (rate);
        assert (ok);
        press.prepare (rate, 0.22e-6); expand.prepare (rate, 0.22e-6);
        const double full = Bucket::ceilingAt (15.0);
        first.prepare ({ 1024, full, 0.3e-3 }, rate, 0x7700u + (uint32_t) side);
        second.prepare ({ 512, full, 0.3e-3 }, rate, 0x7707u + (uint32_t) side);
        input.set (rate, 1.0 / (2.0 * kPi * 100.0e3 * 0.1e-6));
    }
    void reset() noexcept
    {
        input.reset(); into.reset(); before.reset(); after.reset(); last.reset(); loop.reset(); jack.reset();
        press.reset(); expand.reset(); first.reset(); second.reset(); back = 0.0;
    }
    double run (double x, const FourWayControl& c) noexcept
    {
        const double dry = rail (-input.high (x), kSwing);
        const double pressed = c.entry * press.process (into.process (dry, c.feedback * back), kSwing);
        // 47k beside the first way and 18k in front of the second leave four fifths.
        const double entry = c.longWay ? first.process (before.process (pressed), c.clock) : 0.82 * pressed;
        double y = rail (after.process (second.process (entry, c.clock)), kSwing);
        if (c.longWay) y = last.process (y);
        // The trimmer in front of the expander takes back what the filter's op-amp added.
        const double opened = rail (-kEven * expand.process (y / (c.longWay ? 3.94 : 3.94 * 0.82)), kSwing);
        const double a[2] { opened, dry }, b[2] { c.wet * opened, c.dry * dry };
        loop.processAll (a); jack.processAll (b);
        back = loop.out (1);
        // The two 4.7k take half of each; bypass goes through a divider that does the same.
        return -rail (2.0 * jack.out (0), kSwing);
    }
    dsp::OnePole input;
    Net into, before, after, last, loop, jack;
    Compressor press;
    Expander expand;
    Bucket first, second;
    double back = 0.0;
    // Another way through the chips: they and the filters start empty, the gain cells go on.
    void reroute() noexcept { before.reset(); after.reset(); last.reset(); first.reset(); second.reset(); back = 0.0; }
};

class FourWayChorus : public SweptPedal<FourWayVoice, FourWayControl>
{
public:
    enum Param { rate_, width, tune, feedback, mode, blend, mix, level, spread, notes };
    explicit FourWayChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.5; }

private:
    enum Mode { matrix, flange, chorus, echo };
    // A constant 0.1 mA fills 59 pF, or 150 pF more, up to the voltage of the sweep; two such
    // ramps make one turn of the clock.
    static constexpr double kAmperes = 100.0e-6, kSmall = 59.0e-12, kLarge = 209.0e-12, kFoot = 0.6;

    void build() override { SweptPedal::build(); for (auto& l : lag_) l.prepare (fs(), 300.0); for (auto* l : { &gain_, &rest_, &back_ }) l->seconds (fs(), 0.012); dryLag_.seconds (fs(), 0.012); }
    void panel() noexcept override
    {
        speed (integratorHz (46.4e3, 1.82e3, 1.0, 18.0e3 + speedPot (2.0e6, value (rate_) / 10.0), 25.0e-6), 0.05, 20.0);
        // One amplifier spreads the sweep and shifts it: WIDTH is its gain, and as it opens it
        // also shorts what comes from TUNE.
        const double open = 100.0e3 * taperFraction (Taper::audio, 1.0 - value (width) / 10.0) + 1.0, t = value (tune) / 10.0;
        const double other = 68.0e3 + 100.0e3 * t * (1.0 - t), leg = 2.0e3 + open * other / (open + other);
        swing_ = 0.294 * (1.0 + 46.4e3 / leg);
        shift_ = 7.5 - 46.4e3 / leg * 15.0 * (t - 0.5) * open / (open + other);
        feedback_ = 0.70 * taperFraction (Taper::audio, value (feedback) / 10.0);
        dryOn_ = picked (blend) == 1 ? 1.0 : 0.0;
    }
    void clear() noexcept override
    {
        now_ = picked (mode); fade_ = enter_ = 1.0;
        gain_.snap (swingOf()); rest_.snap (shift_); back_.snap (feedback_); dryLag_.snap (dryOn_);
        SweptPedal::clear();
    }
    // The chorus gets 1k of the 5.7k its sweep stands across; the other two do not move.
    double swingOf() const noexcept { return now_ == flange ? swing_ : (now_ == chorus ? swing_ * 1.0 / 5.7 : 0.0); }
    double clockAt (double volts) const noexcept { return kAmperes / (2.0 * (now_ >= chorus ? kLarge : kSmall) * (std::clamp (volts, 1.1, 13.5) - kFoot)); }
    double steer (double p) const noexcept { return rest_.value() + gain_.value() * triangle (p); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (steer (p)); clock_[s] = clockAt (lag_[s].value()); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { gain_.next (swingOf()); rest_.next (shift_); back_.next (feedback_); dryLag_.next (dryOn_); }
        clock_[s] = clockAt (lag_[s].next (steer (p)));
    }
    void frame (double& l, double& r) noexcept override
    {
        // Another mode sends the signal through other chips: change over in silence.
        const bool waiting = picked (mode) != now_;
        fade_ = std::clamp (fade_ + (waiting ? -1.0 : 1.0) / (0.004 * fs()), 0.0, 1.0);
        if (waiting && fade_ == 0.0) { now_ = picked (mode); for (auto& v : voice_) v.reroute(); gain_.snap (swingOf()); enter_ = 0.0; }
        // What goes into emptied lines fades in too, or its front would click one delay later.
        enter_ = std::min (1.0, enter_ + 1.0 / (0.015 * fs()));
        SweptPedal::frame (l, r);
        const double out = fade_ * fade_ * (3.0 - 2.0 * fade_);
        l *= out; r *= out;
    }
    FourWayControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_ * dryLag_.value(), wetNow_, back_.value(), enter_ * enter_ * (3.0 - 2.0 * enter_), now_ >= chorus }; }

    std::array<Lag, 2> lag_;
    Lag gain_, rest_, back_, dryLag_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double swing_ = 1.0, shift_ = 7.5, feedback_ = 0.0, dryOn_ = 1.0, fade_ = 1.0, enter_ = 1.0;
    int now_ = flange;
};
} // namespace

void addFourWayChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.four-way-chorus";
    i.name = "Four Way Chorus";
    i.reference = "Electro-Harmonix Polychorus / Echoflanger";
    i.method = Method::circuit;
    i.note = "Input, treble lift and cut, all filters, the way through one or three halves of the delay chips, feedback, blend, oscillator, the amplifier behind Width and Tune and the ramp clock follow the maker's drawings of March 1978. "
             "Compressor and expander are those of their chip, simplified to gain cells that follow the mean of the signal. The clock's trimmer is taken as 0.1 mA, which gives up to 4 ms for the filter and the flanger and 11 to 34 ms for chorus and echo. "
             "The feedback trimmer is set below howling, and two capacitors that are hard to read were taken so that the filter is stable. Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 3.5f),
        knob ("width", "Width", 6.0f),
        knob ("tune", "Tune", 5.0f),
        knob ("feedback", "Feedback", 3.0f),
        choice ("mode", "Mode", { "Filter Matrix", "Flange", "Chorus", "Slapback" }, 2),
        choice ("blend", "Blend", { "Off", "On" }, 1),
    };
    addExtras (i.params);
    addBlock<FourWayChorus> (r, i);
}
} // namespace mr::modulation
