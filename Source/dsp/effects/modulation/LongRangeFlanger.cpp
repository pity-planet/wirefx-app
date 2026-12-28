// The flanger with the widest sweep: 0.39 to 14.7 ms. The wet signal can be turned
// over, and a detector shorts it while nothing is played.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void rangeEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 10.0e-9);  n.R ("a", "p", 1.0e3);      n.R ("p", "0", 1.0e6);
    n.opamp ("p", "m", "o");
    n.R ("m", "o", 30.0e3);
    n.R ("m", "b", 30.0e3);    n.C ("b", "0", 4.7e-6);
    n.R ("m", "c", 2.7e3);     n.C ("c", "0", 10.0e-9);
    n.output ("o");
}

void rangeLimiter (Net& n)
{
    n.input ("in");            n.input ("plus");
    n.R ("in", "k", 20.0e3);
    // Four diodes as a ring: two in series each way, behind one capacitor.
    n.diodes ("k", "d", 2.52e-9, 2.0 * 1.752 * circuit::kVt); n.C ("d", "0", 2.2e-6);
    n.R ("k", "x", 27.0e3);    n.C ("x", "m", 0.47e-6);
    n.opamp ("plus", "m", "o");
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 100.0e-12);
    n.R ("o", "i", 1.0e3);     n.C ("i", "0", 10.0e-9);
    n.output ("o");            n.output ("i");
}

int rangeRecovery (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 25.0e3);   n.C ("a", "b", 100.0e-9);   n.R ("b", "m", 22.0e3); // balance trimmer at its middle
    n.opamp ("0", "m", "r");
    n.R ("m", "r", 43.0e3);    n.C ("m", "r", 100.0e-12);
    n.R ("r", "g", 10.0e3);    n.R ("g", "0", 1.0e6);
    n.R ("g", "s", 10.0e3);    n.R ("g", "t", 10.0e3);
    const int harmonics = n.variable ("t", "0", 1.0);
    n.opamp ("t", "s", "q");
    n.R ("s", "q", 30.0e3);
    n.R ("q", "x", 22.0e3);    n.C ("x", "o", 1.5e-9);
    n.R ("x", "y", 68.0e3);    n.C ("y", "0", 510.0e-12);
    n.follower ("y", "o");
    n.output ("o");            n.output ("q");             // the mixer is fed ahead of the low-pass
    return harmonics;
}

Pot rangeEnhance (Net& n, double trimmer)
{
    n.input ("in");
    n.R ("in", "h", trimmer);
    Pot p;
    p.high = n.variable ("h", "w", 5.0e3);
    p.low  = n.variable ("w", "0", 5.0e3);
    n.C ("w", "o", 100.0e-9);  n.R ("o", "0", 68.0e3);
    n.output ("o");
    return p;
}

void rangeMixer (Net& n, double mixOhms)
{
    n.input ("dry");           n.R ("dry", "m", mixOhms);
    n.input ("wet");           n.R ("wet", "m", mixOhms);
    n.opamp ("0", "m", "o");
    n.R ("m", "o", 27.0e3);    n.R ("m", "d", 5.1e3);      n.C ("d", "o", 10.0e-9);
    n.C ("o", "q", 1.0e-6);    n.R ("q", "0", 100.0e3);
    n.output ("q");
}
} // namespace networks

namespace
{
constexpr double kSwing = 6.3;                       // 15 V supply
constexpr double kSlowClock = 34.8e3, kFastClock = 1.3e6;
constexpr double kEnhanceTrimmer = 8.3e3;            // full ENHANCE stays just below howling
constexpr double kPinchOff = 3.0;                    // volts, the upper end of the gate transistor's range

struct RangeControl { double clock, dry, wet, detector; };

struct RangeVoice
{
    void prepare (double rate, int side)
    {
        *this = RangeVoice();
        networks::rangeEmphasis (emphasis);
        networks::rangeLimiter (limiter);
        harmonics = networks::rangeRecovery (after);
        enhance = networks::rangeEnhance (back, kEnhanceTrimmer);
        networks::rangeMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && limiter.prepare (rate) && after.prepare (rate, 4700.0) && back.prepare (rate) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.25e-3 }, rate, 0xADA0u + (uint32_t) side);
        lows.set (rate, 1.0 / (2.0 * kPi * 68.0e3 * 100.0e-9));
        charge = 1.0 - std::exp (-1.0 / (22.0e3 * 2.2e-6 * rate));
        drain = 1.0 - std::exp (-1.0 / (44.0e3 * 2.2e-6 * rate));
    }
    void reset() noexcept { emphasis.reset(); limiter.reset(); after.reset(); back.reset(); mixer.reset(); line.reset(); lows.reset(); hold = 0.0; }
    double run (double x, const RangeControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kSwing);

        // Both half-waves charge 2.2 uF through 22k; between them it drains through 44k.
        const double peak = std::min (std::abs (lows.high (p)) * c.detector, kSwing) - 0.6;
        hold += peak > hold ? charge * (peak - hold) : -drain * hold;
        // The transistor shorts the wet signal behind 10k until its gate is pinched off.
        const double shut = 1.0 - std::min (hold / kPinchOff, 1.0), open = 100.0 / (100.0 + 3.3e3 * shut);

        // Only what goes round again passes the low-pass of 4.7 kHz.
        const double again = after.process (open * line.read (c.clock)), wet = after.out (1);
        const double u[2] { p, back.process (again) };
        limiter.processAll (u);
        const double dry = rail (limiter.out (0), kSwing);
        line.write (limiter.out (1));
        return rail (mixer.process (c.dry * dry, c.wet * wet), kSwing);
    }
    Net emphasis, limiter, after, back, mixer;
    networks::Pot enhance {};
    int harmonics = 0;
    Bucket line;
    dsp::OnePole lows;
    double charge = 1.0, drain = 1.0, hold = 0.0;
};

class LongRangeFlanger : public MonoPedal<RangeVoice, RangeControl>
{
public:
    enum Param { manual, range, speed, enhance, harmonics, threshold, mix, level, spread, headroom, notes };
    using MonoPedal::MonoPedal;
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        for (auto& s : smooth_) s.prepare (fs(), 1.0 / (2.0 * kPi * 51.0e3 * 100.0e-9));
    }
    void clear() noexcept override
    {
        MonoPedal::clear(); turn_.reset();
        for (size_t s = 0; s < 2; ++s) smooth_[s].snap (steer ((double) s * offset_));
    }
    void dials() noexcept override
    {
        // The period grows with the resistance of the pot; its ends are the 25 and 0.1 s
        // of the owner's manual.
        turn_.setHz (sweepHz (notes, 1.0 / (0.1 + 24.9 * speedPot (1.0, value (speed) / 10.0)), 0.04, 20.0));
        const double k = value (enhance) / 10.0, g = dsp::dbToGain (value (headroom));
        for (auto& v : voice_)
        {
            v.back.set (v.enhance.low, 10.0e3 * k + 1.0); v.back.set (v.enhance.high, 10.0e3 * (1.0 - k) + 1.0);
            v.after.set (v.harmonics, picked (harmonics) == 0 ? 1.0 : 1.0e9);
        }
        const Blend b (value (mix));
        to (in_, g); to (out_, dsp::dbToGain (value (level)) / g);
        to (dry_, b.dry); to (wet_, b.wet);
        detector_ = 1.0 + 1.3e6 / (100.0 + 10.0e3 * (1.0 - value (threshold) / 10.0));
        fixed_ = value (manual) / 10.0; share_ = value (range) / 10.0;
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double steer (double offset) const noexcept { return (1.0 - share_) * fixed_ + share_ * 0.5 * (1.0 + triangle (turn_.at (offset))); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s)
            clock_[s] = kSlowClock * std::exp (std::log (kFastClock / kSlowClock) * smooth_[s].next (steer ((double) s * offset_)));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    RangeControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_, detector_ }; }

    Phase turn_;
    std::array<Lag, 2> smooth_;
    Ramp dry_, wet_;
    std::array<double, 2> clock_ {};
    double fixed_ = 0.4, share_ = 0.8, offset_ = 0.0, detector_ = 1000.0, dryNow_ = 1.0, wetNow_ = 1.0;
};
} // namespace

void addLongRangeFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.long-range-flanger";
    i.name = "Long Range Flanger";
    i.reference = "A/DA Flanger";
    i.method = Method::circuit;
    i.note = "Emphasis, diode limiter, regeneration with its low-pass, polarity stage, mixer and gate detector follow a schematic traced from the original; the 68k mixing resistors are those of early units. "
             "The ends of the sweep are the 34.8 kHz and 1.3 MHz of the factory test sheet, the speed limits those of the owner's manual; between them the clock is assumed to be exponential. "
             "The gate transistor is a resistor that depends on the detector. Mix, Level, Spread, Headroom and Note are additions.";
    i.params = {
        knob ("manual", "Manual", 4.0f),
        knob ("range", "Range", 8.0f),
        speedKnob ("speed", "Speed", 3.0f),
        knob ("enhance", "Enhance", 4.0f),
        choice ("harmonics", "Harmonics", { "Even", "Odd" }, 0),
        knob ("threshold", "Threshold", 9.0f),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        degrees ("spread", "Spread", 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<LongRangeFlanger> (r, i);
}
} // namespace mr::modulation
