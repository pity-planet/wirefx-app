// Flanger with a constant sweep in octaves, strong regeneration, and a pair of
// diodes in front of the delay line that keeps it from running away.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void slateEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 33.0e-9);  n.R ("a", "b", 1.0e3);      n.C ("b", "0", 51.0e-12);
    n.R ("b", "0", 470.0e3);
    n.follower ("b", "e");
    n.C ("e", "p", 1.0e-6);    n.R ("p", "0", 10.0e3);
    n.opamp ("p", "m", "o");
    n.R ("m", "o", 10.0e3);    n.R ("m", "g", 1.0e3);      n.C ("g", "0", 33.0e-9);
    n.output ("o");
}

Pot slateLimiter (Net& n)
{
    n.input ("in");            n.R ("in", "m", 150.0e3);
    n.input ("wet");           n.C ("wet", "h", 100.0e-9);
    Pot regen;
    regen.high = n.variable ("h", "w", 25.0e3);
    regen.low  = n.variable ("w", "0", 25.0e3);
    n.C ("w", "x", 15.0e-9);   n.R ("x", "m", 120.0e3);
    n.opamp ("0", "m", "o");
    n.R ("m", "o", 100.0e3);   n.C ("m", "o", 100.0e-12);
    n.R ("m", "d", 27.0e3);    n.diodes ("d", "o", 2.52e-9, 1.752 * circuit::kVt);
    n.R ("o", "s", 1.0e3);     n.C ("s", "0", 10.0e-9);
    n.C ("s", "i", 100.0e-9);  n.R ("i", "0", 100.0e3);
    n.output ("i");            n.output ("o");
    return regen;
}

void slateRecovery (Net& n, double trimmer)
{
    n.input ("in");
    n.R ("in", "w", 20.0e3 * (1.0 - trimmer) + 1.0); n.R ("w", "0", 20.0e3 * trimmer + 1.0);
    n.C ("w", "a", 100.0e-9);
    n.R ("a", "b", 30.0e3);    n.C ("b", "0", 6.8e-9);
    n.R ("b", "m", 5.1e3);     n.R ("b", "o", 30.0e3);     n.C ("m", "o", 150.0e-12);
    n.opamp ("0", "m", "o");
    n.R ("o", "x", 7.5e3);     n.C ("x", "q", 6.8e-9);
    n.R ("x", "y", 2.4e3);     n.C ("y", "0", 3.3e-9);
    n.follower ("y", "q");
    n.output ("q");
}

void slateMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 150.0e3);
    n.input ("wet");           n.R ("wet", "m", 82.0e3);
    n.opamp ("0", "m", "o");
    n.R ("m", "o", 100.0e3);   n.R ("m", "d", 10.0e3);     n.C ("d", "o", 3.3e-9);
    n.C ("o", "q", 1.0e-6);    n.R ("q", "0", 10.0e3);
    n.output ("q");
}
} // namespace networks

namespace
{
constexpr double kSwing = 6.4;                      // 15.28 V supply, reference in the middle
constexpr double kShortest = 0.512e-3, kLongest = 12.8e-3; // clocks of 1 MHz and 40 kHz
constexpr double kTrimmer = 0.92, kLineGain = 1.34; // wet level trimmed until full regeneration stays just below howling

struct SlateControl { double clock, dry, wet; };

struct SlateVoice
{
    void prepare (double rate, int side)
    {
        *this = SlateVoice();
        networks::slateEmphasis (emphasis);
        regen = networks::slateLimiter (limiter);
        networks::slateRecovery (after, kTrimmer);
        networks::slateMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && limiter.prepare (rate) && after.prepare (rate, 12000.0) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.25e-3, kLineGain }, rate, 0x51A7u + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); limiter.reset(); after.reset(); mixer.reset(); line.reset(); }
    double run (double x, const SlateControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kSwing);
        const double wet = after.process (line.read (c.clock));
        line.write (limiter.process (p, wet));
        return rail (mixer.process (c.dry * p, c.wet * wet), kSwing);
    }
    Net emphasis, limiter, after, mixer;
    networks::Pot regen {};
    Bucket line;
};

class SlateFlanger : public MonoPedal<SlateVoice, SlateControl>
{
public:
    enum Param { manual, width, speed, regen, mix, level, spread, headroom, notes };
    using MonoPedal::MonoPedal;
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        // 1M into 10u with 22k beside it: fast sweeps shrink, as they do in the pedal.
        for (auto& s : smooth_) s.seconds (fs(), 22.0e3 * 1.0e6 / 1022.0e3 * 10.0e-6);
    }
    void clear() noexcept override
    {
        MonoPedal::clear(); turn_.reset();
        for (size_t s = 0; s < 2; ++s) smooth_[s].snap (steer ((double) s * offset_));
    }
    void dials() noexcept override
    {
        const double ohms = 4.7e3 + speedPot (500.0e3, value (speed) / 10.0);
        turn_.setHz (sweepHz (notes, integratorHz (100.0e3, 75.0e3, 1.0, ohms, 7.5e-6), 0.05, 20.0));
        const double k = value (regen) / 10.0, g = dsp::dbToGain (value (headroom));
        for (auto& v : voice_) { v.limiter.set (v.regen.low, 50.0e3 * k + 1.0); v.limiter.set (v.regen.high, 50.0e3 * (1.0 - k) + 1.0); }
        const Blend b (value (mix));
        to (in_, g); to (out_, dsp::dbToGain (value (level)) / g);
        to (dry_, b.dry); to (wet_, b.wet);
        fixed_ = value (manual) / 10.0; share_ = value (width) / 10.0;
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double steer (double offset) const noexcept { return (1.0 - share_) * fixed_ + share_ * 0.5 * (1.0 + triangle (turn_.at (offset))); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s)
            clock_[s] = 512.0 / (kLongest * std::exp (std::log (kShortest / kLongest) * smooth_[s].next (steer ((double) s * offset_))));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    SlateControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    Phase turn_;
    std::array<Lag, 2> smooth_;
    Ramp dry_, wet_;
    std::array<double, 2> clock_ {};
    double fixed_ = 0.4, share_ = 0.6, offset_ = 0.0, dryNow_ = 1.0, wetNow_ = 1.0;
};
} // namespace

void addSlateFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.slate-flanger";
    i.name = "Slate Flanger";
    i.reference = "MXR M117R Flanger";
    i.method = Method::circuit;
    i.note = "Emphasis, diode limiter, regeneration, both filters, mixer, oscillator and the slow smoothing of the sweep follow the published schematic of a clone. "
             "The clock is an exponential law between reported end points, 40 kHz and 1 MHz, which may be out by a factor of two. "
             "The delay line stands for the original's two halves in series. Mix, Level, Spread, Headroom and Note are additions.";
    i.params = {
        knob ("manual", "Manual", 4.0f),
        knob ("width", "Width", 6.0f),
        speedKnob ("speed", "Speed", 3.0f),
        knob ("regen", "Regen", 4.0f),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        degrees ("spread", "Spread", 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<SlateFlanger> (r, i);
}
} // namespace mr::modulation
