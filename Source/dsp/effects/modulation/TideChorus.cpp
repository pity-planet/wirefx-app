// A long, dark delay line whose clock slows down more and more at the top of the sweep: the
// deep chorus of one knob and one switch.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 5000.0;        // hertz: where the filters turn

void tideEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 33.0e-9);  n.R ("a", "0", 220.0e3);
    n.opamp ("a", "m", "o");
    n.R ("m", "o", 33.0e3);    n.R ("m", "g", 6.8e3);      n.C ("g", "0", 10.0e-9);
    n.output ("o");
}
void tideAntiAlias (Net& n)
{
    n.input ("in");
    n.C ("in", "t", 1.0e-6);   n.R ("t", "0", 25.0e3);     // bias trimmer in its middle
    n.R ("t", "a", 3.3e3);     n.C ("a", "0", 3.3e-9);
    n.R ("a", "b", 10.0e3);    n.C ("b", "e", 15.0e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "0", 470.0e-12);
    n.follower ("c", "e");
    n.output ("e");
}
void tideRecovery (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 10.0e3);   n.C ("a", "0", 4.7e-9);
    n.R ("a", "b", 39.0e3);    n.C ("b", "e", 2.7e-9);
    n.R ("b", "c", 39.0e3);    n.C ("c", "0", 180.0e-12);
    n.follower ("c", "e");
    n.output ("e");
}
void tideMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "x", 22.0e3);
    n.input ("wet");           n.C ("wet", "w", 1.0e-6);   n.R ("w", "0", 220.0e3);  n.R ("w", "x", 20.0e3);
    n.R ("x", "m", 10.0e3);    n.R ("m", "o", 33.0e3);     n.R ("m", "q", 6.8e3);    n.C ("q", "o", 10.0e-9);
    n.opamp ("0", "m", "o");
    n.R ("o", "r", 1.0e3);     n.C ("r", "z", 1.0e-6);     n.R ("z", "0", 100.0e3);
    n.output ("z");
}

struct TideControl { double clock, dry, wet; };

struct TideVoice
{
    static constexpr double kUp = 3.3, kDown = 3.2;        // op-amps between 1.3 and 7.8 V on a 9.1 V rail, resting at 4.55 V

    void prepare (double rate, int side)
    {
        *this = TideVoice();
        tideEmphasis (emphasis); tideAntiAlias (before); tideRecovery (after); tideMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (8.49), 0.25e-3 }, rate, 0x51DEu + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); }
    double run (double x, const TideControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kUp, kDown);
        const double wet = after.process (line.process (before.process (p), c.clock));
        return rail (mixer.process (c.dry * p, c.wet * wet), kUp, kDown);
    }
    Net emphasis, before, after, mixer;
    Bucket line;
};

// Timer chip as the clock: 150 pF run down through 39k towards the sweep voltage until they
// pass half the supply, and are filled again quickly through a diode. The nearer the sweep
// voltage comes to that threshold, the longer it takes.
struct SaggingClock
{
    static constexpr double kSupply = 8.49, kSeconds = 39.0e3 * (150.0e-12 + 15.0e-12); // 15 pF for pins and board: a guess
    static constexpr double kFill = 0.35e-6;               // filling and switching: a guess from the data sheet
    static double hertz (double volts) noexcept { return 0.5 / (kFill + kSeconds * std::log ((1.5 * kSupply - volts) / (0.5 * kSupply - volts))); }
};

class TideChorus : public SweptPedal<TideVoice, TideControl>
{
public:
    enum Param { rate_, depth_, mix, level, spread, notes };
    explicit TideChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    // The comparator turns the triangle at 0.86 and 2.80 V; it pulls with 3.52 V on the way down
    // and pushes with 4.06 V on the way up.
    static constexpr double kLow = 0.86, kHigh = 2.80, kFalling = 3.52, kRising = 4.06, kUp = kFalling / (kFalling + kRising);

    void build() override { SweptPedal::build(); clocks_.fill (0.0, 3.0, [] (double v) { return SaggingClock::hertz (v); }); for (auto& t : tap_) t.seconds (fs(), 10.0e-6 * 1.72e3); }
    void panel() noexcept override
    {
        const double ohms = 47.0e3 + speedPot (1.0e6, value (rate_) / 10.0);
        speed (1.0 / ((kHigh - kLow) * ohms * 2.2e-6 * (1.0 / kFalling + 1.0 / kRising)), 0.05, 20.0);
        share_ = picked (depth_) == 1 ? 1.0 : 2.7 / 7.4;   // the switch takes the whole sweep, or what 4.7k and 2.7k leave of it
    }
    double steer (double p) const noexcept { return share_ * (0.5 * (kLow + kHigh) + 0.5 * (kHigh - kLow) * leaning (p, kUp)); }
    void start (size_t s, double p) noexcept override { tap_[s].snap (steer (p)); clock_[s] = clocks_ (tap_[s].value()); }
    void move (size_t s, double p) noexcept override { clock_[s] = clocks_ (tap_[s].next (steer (p))); }
    TideControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    Curve clocks_;
    std::array<Lag, 2> tap_;
    std::array<double, 2> clock_ { 6.0e4, 6.0e4 };
    double share_ = 1.0;
};
} // namespace

void addTideChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tide-chorus";
    i.name = "Tide Chorus";
    i.reference = "Electro-Harmonix Small Clone";
    i.method = Method::circuit;
    i.note = "Both op-amp stages, the filters around the delay line, the mixer with a dry path 1 dB below the wet one, the oscillator with its uneven triangle and the timer that clocks the line follow the published values of a build of the large MN3007 version. "
             "The delay runs from 8 to 13 ms and lingers at its long end. Stray capacitance and switching time of the clock are estimates; the low position of Depth is a tap of 4.7k over 2.7k, read from notes on a layout. "
             "Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("rate", "Rate", 3.0f), choice ("depth", "Depth", { "Low", "High" }, 1) };
    addExtras (i.params, -1.0f);
    addBlock<TideChorus> (r, i);
}
} // namespace mr::modulation
