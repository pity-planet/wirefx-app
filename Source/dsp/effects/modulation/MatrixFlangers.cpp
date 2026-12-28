// Two related flangers with a linear sweep and a switch that stops it. The
// mains-powered one of 1979 mixes in an op-amp, has full bass and feeds the whole
// output back; the battery-powered one of 1981 mixes with resistors, has 512 stages,
// a thin direct sound and no output stage.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
namespace
{
// 470R and 4.7k with 47n beside it against 5.6k with 1n. Feedback
// arrives at the + input.
void liftingStage (Net& n)
{
    n.R ("e", "f", 470.0);     n.R ("f", "m", 4.7e3);      n.C ("f", "m", 47.0e-9);
    n.R ("m", "o", 5.6e3);     n.C ("m", "o", 1.0e-9);
    n.opamp ("plus", "m", "o");
    n.C ("o", "i", 100.0e-9);  n.R ("i", "0", 100.0e3);
    n.output ("o");            n.output ("i");
}
Pot feedbackPath (Net& n, double limitOhms, double coupling)
{
    n.R ("w", "t", limitOhms);
    n.R ("t", "u", 470.0);     n.C ("u", "0", 47.0e-9);
    Pot p;
    p.high = n.variable ("t", "k", 5.0e3);
    p.low  = n.variable ("k", "0", 5.0e3);
    n.C ("k", "plus", coupling); n.R ("plus", "0", 100.0e3);
    return p;
}
}

GlassParts glassPath (Net& n, double trimmer)
{
    GlassParts g;
    n.input ("in");            n.input ("line");
    // Jack: turned over once, with COLOR at the + input.
    n.C ("in", "a", 27.0e-9);  n.R ("a", "m1", 390.0e3);   n.R ("m1", "o1", 390.0e3);
    n.opamp ("k", "m1", "o1");
    // Turned over again. 500p and 240k to the + input lift the treble by 7.7 dB.
    n.C ("o1", "b", 33.0e-9);  n.R ("b", "m2", 100.0e3);   n.R ("m2", "in2", 100.0e3);
    n.C ("m2", "in2", 56.0e-12);
    n.R ("p2", "0", 100.0e3);  n.R ("p2", "c", 240.0e3);   n.C ("c", "in2", 500.0e-12);
    n.opamp ("p2", "m2", "in2");
    // The delay chip loses treble. No drawing says so: a comb measured on a unit has tops and
    // hollows that take the delayed sound down by 3 dB at 3.9 kHz and by 9 dB at 10 kHz.
    n.R ("line", "l", 10.0e3); n.C ("l", "0", 1.0 / (2.0 * kPi * 3.9e3 * 10.0e3)); n.follower ("l", "w");
    // Mixer, which takes the lift back.
    g.wet = n.variable ("w", "m3", 160.0e3);
    n.C ("in2", "d", 100.0e-9); g.dry = n.variable ("d", "m3", 160.0e3);
    n.R ("m3", "out", 100.0e3); n.R ("m3", "e", 68.0e3);   n.C ("e", "out", 1.0e-9);
    n.C ("m3", "out", 180.0e-12);
    n.opamp ("0", "m3", "out");
    // Back to COLOR through 33n beside 68k and the trimmer.
    n.C ("out", "t", 33.0e-9); n.R ("out", "t", 68.0e3);   n.R ("t", "s", trimmer);
    g.colour.high = n.variable ("s", "k", 5.0e3);
    g.colour.low  = n.variable ("k", "0", 5.0e3);
    n.output ("in2");          n.output ("out");
    return g;
}

void batteryEmphasis (Net& n)
{
    n.input ("in");            n.input ("plus");
    n.C ("in", "c", 39.0e-9);  n.R ("c", "0", 270.0e3);
    n.follower ("c", "e");
    liftingStage (n);
}

BatteryMix batteryMix (Net& n, double limitOhms)
{
    n.input ("in");            n.input ("dry");
    BatteryMix b;
    n.C ("in", "w", 82.0e-9);
    b.wet = n.variable ("w", "x", 8.2e3);
    n.C ("dry", "d", 22.0e-9);
    n.R ("d", "x", 13.0e3);
    b.idle = n.variable ("x", "0", 1.0e12);
    n.R ("x", "y", 510.0);     n.C ("y", "0", 47.0e-9);    n.R ("x", "0", 1.0e6); // the next input
    b.feedback = feedbackPath (n, limitOhms, 2.2e-9);
    n.output ("x");            n.output ("plus");
    return b;
}
} // namespace networks

namespace
{
constexpr double kSwing = 6.3;                    // 15 V supply
constexpr double kTrimmer = 5.1e3;                 // ohms, battery: full feedback stays just below howling
constexpr double kGlassTrimmer = 20.0e3;           // ohms: 0.2 V at 400 Hz become 0.7 V, as the maker's instructions ask
constexpr double kChargeLimit = 2.0;               // volts: 0.8 V have to pass the delay chip unclipped, says the same page
constexpr double kReference = 15.0 * 32.2 / 71.2; // volts the oscillator works around
constexpr double kMatrix = 15.0 * 8.2 / 71.2;     // steady voltage of the FILTER MATRIX position

// Oscillator, range amplifier and ramp clock, common to both. The triangle turns at
// a third of the comparator's swing and is divided by 47k and 27k; the amplifier
// spreads it upwards from the matrix voltage, so RANGE moves the longest delay only.
class RampSweep
{
public:
    // rangeLeg: resistor of the amplifier's gain leg, smoothing: its capacitor,
    // corner: low-pass in front of the clock.
    // divider: 1 uF across the divider, which only the battery one has.
    void prepare (double fs, double rangeLeg, double smoothing, double corner, bool divider) noexcept
    {
        leg_ = rangeLeg; farads_ = smoothing; fs_ = fs;
        first_.prepare (fs, divider ? 1.0 / (2.0 * kPi * 47.0e3 * 27.0e3 / 74.0e3 * 1.0e-6) : 1.0e6);
        last_.prepare (fs, corner);
    }
    void setRange (double position) noexcept
    {
        gain_ = 100.0e3 * position / leg_;
        amplifier_.seconds (fs_, std::max (1.0e-5, 100.0e3 * position * farads_));
    }
    static double oscillator (double p) noexcept { return (kReference + 2.25 * triangle (p)) * 27.0 / 74.0; }
    void snap (double p, bool matrix) noexcept
    {
        const double v = matrix ? kMatrix : oscillator (p);
        first_.snap (v); amplifier_.snap (0.0);
        const double over = matrix ? kMatrix : v - kMatrix;
        amplifier_.snap (gain_ * over); last_.snap (v + gain_ * over);
    }
    // Volts at the clock's comparator.
    double next (double p, bool matrix) noexcept
    {
        const double v = first_.next (matrix ? kMatrix : oscillator (p));
        return last_.next (v + amplifier_.next (gain_ * (matrix ? v : v - kMatrix)));
    }
    double lowest() const noexcept { const double v = oscillator (0.75); return v + full() * (v - kMatrix); }
    double highest() const noexcept { const double v = oscillator (0.25); return v + full() * (v - kMatrix); }
private:
    double full() const noexcept { return 100.0e3 / leg_; }
    double leg_ = 22.0e3, farads_ = 0.0, fs_ = 48000.0, gain_ = 1.0;
    Lag first_, amplifier_, last_;
};

struct MatrixControl { double clock, dry; };       // the glass one mixes with resistors of its own

struct BatteryVoice
{
    void prepare (double rate, int side)
    {
        *this = BatteryVoice();
        networks::batteryEmphasis (emphasis);
        parts = networks::batteryMix (mix, kTrimmer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && mix.prepare (rate);
        assert (ok);
        line.prepare ({ 512, Bucket::ceilingAt (15.0), 0.3e-3, 10.0 / 10.235 }, rate, 0xBA77u + (uint32_t) side);
        cut.prepare (rate);
    }
    void reset() noexcept { emphasis.reset(); mix.reset(); line.reset(); cut.reset(); plus = 0.0; }
    double run (double x, const MatrixControl& c) noexcept
    {
        const double u[2] { x, plus };
        emphasis.processAll (u);
        const double lifted = rail (emphasis.out (0), kSwing), into = emphasis.out (1) + lifted - emphasis.out (0);
        const double w[2] { cut.process (line.read (c.clock)), c.dry * lifted };
        mix.processAll (w);
        plus = mix.out (1);
        line.write (into);
        return rail (mix.out (0), kSwing);
    }
    Net emphasis, mix;
    Bucket line;
    LowCut cut;
    double plus = 0.0;
    networks::BatteryMix parts {};
};

struct GlassVoice
{
    void prepare (double rate, int side)
    {
        *this = GlassVoice();
        parts = networks::glassPath (path, kGlassTrimmer);
        [[maybe_unused]] const bool ok = path.prepare (rate);
        assert (ok);
        // Both halves of the chip take turns: as many samples as one line of 1024 stages.
        line.prepare ({ 1024, kChargeLimit, 0.25e-3 }, rate, 0x61A5u + (uint32_t) side);
    }
    void reset() noexcept { path.reset(); line.reset(); }
    double run (double x, const MatrixControl& c) noexcept
    {
        const double u[2] { x, line.read (c.clock) };
        path.processAll (u);
        line.write (rail (path.out (0), kSwing));
        return rail (path.out (1), kSwing);
    }
    Net path;
    Bucket line;
    networks::GlassParts parts {};
};

// Turns the wet signal down at the mix node without changing what the node sees: the
// part of the 8.2k that no longer comes from the delay line goes to ground.
template <typename Parts>
void mixWet (Net& n, const Parts& p, double share) noexcept
{
    n.set (p.wet, 8.2e3 / std::max (share, 1.0e-7));
    n.set (p.idle, 8.2e3 / std::max (1.0 - share, 1.0e-7));
}

class GlassFlanger : public MonoPedal<GlassVoice, MatrixControl>
{
public:
    enum Param { speed, range, colour, matrix, volume, blend, spread, headroom, notes };
    using MonoPedal::MonoPedal;
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        for (auto& s : sweep_) s.prepare (fs(), 22.0e3, 220.0e-9, 1.0 / (2.0 * kPi * 33.0e3 * 1.0e-6), false);
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); for (size_t s = 0; s < 2; ++s) sweep_[s].snap (turn_.at ((double) s * offset_), stopped_); }
    void dials() noexcept override
    {
        const double ohms = 3.9e3 + speedPot (1.0e6, value (speed) / 10.0);
        turn_.setHz (sweepHz (notes, integratorHz (30.0e3, 10.0e3, 1.0, ohms, 16.5e-6), 0.04, 20.0));
        for (auto& s : sweep_) s.setRange (value (range) / 10.0);
        stopped_ = picked (matrix) == 1;
        const double k = value (colour) / 10.0, g = dsp::dbToGain (value (headroom));
        const Blend b (value (blend));
        for (auto& v : voice_)
        {
            v.path.set (v.parts.colour.low, 10.0e3 * k + 1.0); v.path.set (v.parts.colour.high, 10.0e3 * (1.0 - k) + 1.0);
            v.path.set (v.parts.wet, 160.0e3 / std::max (b.wet, 1.0e-6)); v.path.set (v.parts.dry, 160.0e3 / std::max (b.dry, 1.0e-6));
        }
        // The original has no volume: at 7 the dial leaves it as it is.
        to (in_, g); to (out_, taperFraction (Taper::audio, value (volume) / 10.0) / taperFraction (Taper::audio, 0.7) / g);
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); sweep_[1] = sweep_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        // Straight line through the delays measured on a unit with the sweep stopped: 0.55 ms
        // with RANGE down, and 35 kHz at the chip, which is 7.31 ms, with RANGE up. The sweep
        // goes further at both ends, as there; the clock runs out of speed at 0.3 ms.
        constexpr double kShortest = 0.55e-3, kPerVolt = (7.31e-3 - 0.55e-3) / (kMatrix * 100.0 / 22.0);
        for (size_t s = 0; s < 2; ++s)
            clock_[s] = 512.0 / std::max (0.3e-3, kShortest + kPerVolt * (sweep_[s].next (turn_.at ((double) s * offset_), stopped_) - kMatrix));
        turn_.advance();
    }
    MatrixControl control (int s) noexcept override { return { clock_[(size_t) s], 1.0 }; }

    Phase turn_;
    std::array<RampSweep, 2> sweep_;
    std::array<double, 2> clock_ {};
    double offset_ = 0.0;
    bool stopped_ = false;
};

class BatteryFlanger : public MonoPedal<BatteryVoice, MatrixControl>
{
public:
    enum Param { speed, range, feedback, matrix, blend, lowcut, level, notes };
    using MonoPedal::MonoPedal;
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override { MonoPedal::build(); turn_.prepare (fs()); sweep_.prepare (fs(), 39.0e3, 0.0, 1.0 / (2.0 * kPi * 33.0e3 * 100.0e-9), true); }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); sweep_.snap (turn_.at(), stopped_); }
    void dials() noexcept override
    {
        const double ohms = 3.9e3 + speedPot (1.0e6, value (speed) / 10.0);
        turn_.setHz (sweepHz (notes, integratorHz (30.0e3, 10.0e3, 1.0, ohms, 16.5e-6), 0.04, 20.0));
        sweep_.setRange (value (range) / 10.0);
        stopped_ = picked (matrix) == 1;
        const double k = value (feedback) / 10.0;
        const Blend b (value (blend));
        for (auto& v : voice_)
        {
            v.mix.set (v.parts.feedback.low, 10.0e3 * k + 1.0); v.mix.set (v.parts.feedback.high, 10.0e3 * (1.0 - k) + 1.0);
            mixWet (v.mix, v.parts, b.wet);
            v.cut.set (value (lowcut));
        }
        to (in_, 1.0); to (out_, dsp::dbToGain (value (level))); to (dry_, b.dry);
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        dryNow_ = dry_.next();
        const double v = sweep_.next (turn_.at(), stopped_);
        turn_.advance();
        // 0.4 to 6 ms with RANGE up: a choice, no clock figures are published.
        clock_ = 256.0 / std::max (0.3e-3, 0.4e-3 + 5.6e-3 * (v - sweep_.lowest()) / (sweep_.highest() - sweep_.lowest()));
    }
    MatrixControl control (int) noexcept override { return { clock_, dryNow_ }; }

    Phase turn_;
    RampSweep sweep_;
    Ramp dry_;
    double clock_ = 1.0e5, dryNow_ = 1.0;
    bool stopped_ = false;
};
} // namespace

void addGlassFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.glass-flanger";
    i.name = "Glass Flanger";
    i.reference = "Electro-Harmonix Deluxe Electric Mistress";
    i.method = Method::circuit;
    i.note = "Treble lift, mixer, feedback, oscillator, range amplifier and its smoothing are solved from the circuit of the 1979 unit. "
             "The delay of 0.3 to 8 ms and the treble the delay chip loses are those measured on a unit, and the feedback trimmer is set as the maker's test page asks. "
             "Volume, Blend, Spread, Headroom and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 3.0f),
        knob ("range", "Range", 6.0f),
        knob ("color", "Color", 4.0f),
        choice ("matrix", "Filter Matrix", { "Off", "On" }, 0),
        knob ("volume", "Volume", 7.0f),
        percent ("blend", "Blend", 50.0f),
        degrees ("spread", "Spread", 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<GlassFlanger> (r, i);
}

void addBatteryFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.battery-flanger";
    i.name = "Flint Flanger";
    i.reference = "Electro-Harmonix Electric Mistress, battery model 2 (1980)";
    i.method = Method::circuit;
    i.note = "Audio path, output network, feedback, oscillator and range amplifier follow a redrawn schematic that was not checked against a unit. "
             "The delay range of 0.4 to 6 ms is our choice because no clock figures were found for this version. Blend, Low Cut, Level and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 3.0f),
        knob ("range", "Range", 7.0f),
        knob ("feedback", "Feedback", 4.0f),
        choice ("matrix", "Filter Matrix", { "Off", "On" }, 0),
        percent ("blend", "Blend", 50.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 18.0f, 8.0f),
        note(),
    };
    addBlock<BatteryFlanger> (r, i);
}
} // namespace mr::modulation
