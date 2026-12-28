// Chorus with a tilt control ahead of the delay line, an oscillator that reaches
// the speed of a rotary cabinet, and two output mixers.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void toneEmphasis (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 1.0e3);    n.C ("a", "b", 1.0e-6);     n.R ("b", "0", 470.0e3);
    n.follower ("b", "e");
    n.C ("e", "c", 1.0e-6);
    n.R ("c", "m", 47.0e3);    n.C ("c", "d", 6.8e-9);     n.R ("d", "m", 10.0e3);
    n.R ("m", "p", 47.0e3);    n.C ("m", "p", 100.0e-12);
    n.opamp ("0", "m", "p");
    n.output ("p");
}

TonePot toneStage (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 1.0e3);
    n.C ("a", "t", 2.2e-9);
    n.R ("a", "b", 33.0e3);    n.C ("b", "0", 15.0e-9);
    TonePot pot;
    pot.treble = n.variable ("t", "w", 50.0e3);
    pot.bass   = n.variable ("w", "b", 50.0e3);
    n.C ("w", "p", 10.0e-9);   n.R ("p", "0", 1.0e6);
    n.opamp ("p", "m", "o");
    n.R ("m", "o", 51.0e3);    n.R ("m", "g", 33.0e3);     n.C ("g", "0", 10.0e-9);
    n.output ("o");
    return pot;
}

void toneAntiAlias (Net& n)
{
    n.input ("p");
    n.C ("p", "a", 33.0e-9);   n.R ("a", "0", 100.0e3);
    followerLowpass (n, "a", "e", 10.0e3, 3.3e-9, 8.2e-9, 470.0e-12);
    n.output ("e");
}

void toneRecovery (Net& n)
{
    n.input ("p");
    n.C ("p", "a", 22.0e-9);
    followerLowpass (n, "a", "e", 10.0e3, 4.7e-9, 8.2e-9, 470.0e-12);
    n.R ("fa", "0", 1.0e6);
    n.output ("e");
}

void toneMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 47.0e3);
    n.input ("wet");           n.C ("wet", "w", 22.0e-9);  n.R ("w", "m", 49.0e3); // 39k behind a 10k collector load
    n.R ("m", "p", 47.0e3);    n.C ("m", "d", 6.8e-9);     n.R ("d", "p", 10.0e3);
    n.C ("m", "p", 100.0e-12);
    n.opamp ("0", "m", "p");
    n.C ("p", "q", 0.47e-6);   n.R ("q", "o", 1.0e3);      n.R ("o", "0", 100.0e3);
    n.output ("o");
}
} // namespace networks

namespace
{
constexpr double kFilterExact = 7000.0;
constexpr double kSwing = 3.4;

struct ToneControl { double clock, dry, wet; };

struct ToneVoice
{
    void prepare (double rate, int side)
    {
        *this = ToneVoice();
        networks::toneEmphasis (emphasis);
        pot = networks::toneStage (tilt);
        networks::toneAntiAlias (before);
        networks::toneRecovery (after);
        networks::toneMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && tilt.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (9.0), 0.25e-3 }, rate, 0x5C11u + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); tilt.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); }
    double run (double x, const ToneControl& c) noexcept
    {
        const double p = rail (tilt.process (rail (emphasis.process (x), kSwing)), kSwing);
        // The transistor behind the filter turns the wet signal over: collector and
        // emitter resistor are both 10k.
        const double wet = -0.99 * rail (after.process (line.process (before.process (p), c.clock)), 2.8);
        return rail (mixer.process (c.dry * p, c.wet * wet), kSwing);
    }
    Net emphasis, tilt, before, after, mixer;
    networks::TonePot pot {};
    Bucket line;
};

class ToneChorus : public MonoPedal<ToneVoice, ToneControl>
{
public:
    enum Param { speed, depth, tone, mix, output, level, spread, headroom, notes };
    using MonoPedal::MonoPedal;

private:
    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        for (auto& s : smooth_) s.prepare (fs(), 1.0 / (2.0 * kPi * 390.0e3 * 22.0e-9));
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); for (auto& s : smooth_) s.snap (0.0); }
    void dials() noexcept override
    {
        const double share = potShare (100.0e3 * value (speed) / 10.0 + 5.6e3, 105.6e3, 470.0e3);
        turn_.setHz (sweepHz (notes, integratorHz (1.0e6, 470.0e3, share, 470.0e3, 100.0e-9), 0.05, 20.0));
        const double k = value (tone) / 10.0;
        for (auto& v : voice_) { v.tilt.set (v.pot.treble, 100.0e3 * (1.0 - k) + 1.0); v.tilt.set (v.pot.bass, 100.0e3 * k + 1.0); }
        const Blend b (value (mix));
        const double g = dsp::dbToGain (value (headroom));
        to (in_, g); to (out_, dsp::dbToGain (value (level)) / g);
        to (dry_[0], picked (output) == 2 ? 0.0 : b.dry); to (dry_[1], b.dry); to (wet_, b.wet);
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f && target (output) != 2.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s)
        {
            const double u = smooth_[s].next (triangle (turn_.at ((double) s * offset_)) * value (depth) / 10.0);
            clock_[s] = 512.0 / (3.84e-3 + 1.28e-3 * u); // 100 to 200 kHz: a choice, the original's range is not published
            dryNow_[s] = dry_[s].next();
        }
        wetNow_ = wet_.next();
        turn_.advance();
    }
    ToneControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_[(size_t) s], wetNow_ }; }
    void frame (double& l, double& r) noexcept override
    {
        MonoPedal::frame (l, r);
        if (picked (output) == 0) l = r = 0.5 * (l + r);
    }

    Phase turn_;
    std::array<Lag, 2> smooth_;
    std::array<Ramp, 2> dry_;
    Ramp wet_;
    std::array<double, 2> clock_ {}, dryNow_ {};
    double wetNow_ = 1.0, offset_ = 0.0;
};
} // namespace

void addToneChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tone-chorus";
    i.name = "Lantern Chorus";
    i.reference = "Arion SCH-1 stereo chorus";
    i.method = Method::circuit;
    i.note = "Emphasis, tone stage, filters, output mixers and oscillator follow a clone schematic of this model; a later version by the same maker was not found and is only assumed to be alike. "
             "The delay range, 2.6 to 5.1 ms, is our choice because the clock figures are not published. The wet signal arrives upside down, as in the schematic. "
             "Both outputs carry the same signal until Spread is raised or Direct / Wet takes the direct sound off the left one. Mix, Level, Spread, Headroom and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 3.0f),
        knob ("depth", "Depth", 5.0f),
        knob ("tone", "Tone", 3.0f),
        percent ("mix", "Mix", 50.0f),
        choice ("output", "Output", { "Mono", "Stereo", "Direct / Wet" }, 1),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<ToneChorus> (r, i);
}
} // namespace mr::modulation
