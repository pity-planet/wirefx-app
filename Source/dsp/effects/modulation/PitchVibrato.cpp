// Vibrato pedal: only the delayed signal, a sine oscillator, and a transconductor
// that lets the sweep grow over the rise time.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void vibratoEmphasis (Net& n, bool bothResistors)
{
    n.input ("in");
    n.R ("in", "a", 10.0e3);   n.C ("a", "b", 22.0e-9);    n.R ("b", "0", 1.0e6);
    n.follower ("b", "e");
    n.C ("e", "c", 1.0e-6);
    n.R ("c", "m", 47.0e3);    n.C ("c", "d", 6.8e-9);     n.R ("d", "m", 15.0e3);
    if (bothResistors) n.R ("d", "m", 15.0e3);
    n.R ("m", "p", 47.0e3);    n.C ("m", "p", 33.0e-12);
    n.opamp ("0", "m", "p");
    n.output ("p");
}

// Two poles that lift 10 kHz by nearly 2 dB. 66 ohms: the emitter of a transistor at 0.4 mA.
void vibratoAntiAlias (Net& n)
{
    n.input ("p");
    n.R ("p", "a", 10.0e3);    n.C ("a", "e", 10.0e-9);
    n.R ("a", "b", 10.0e3);    n.C ("b", "0", 47.0e-12);
    n.follower ("b", "f");     n.R ("f", "e", 66.0);
    n.R ("e", "0", 10.0e3);
    n.output ("e");
}

void vibratoRecovery (Net& n, bool bothCapacitors)
{
    n.input ("p");
    n.C ("p", "a", 47.0e-9);   n.R ("a", "0", 330.0e3);
    followerLowpass (n, "a", "e", 10.0e3, 2.7e-9, 4.7e-9, 220.0e-12);
    n.R ("e", "g", 10.0e3);    n.C ("g", "o", 3.9e-9);
    n.R ("g", "h", 10.0e3);    n.C ("h", "0", bothCapacitors ? 197.0e-12 : 150.0e-12);
    n.follower ("h", "o");
    n.output ("o");
}

void vibratoOutput (Net& n)
{
    n.input ("wet");
    n.C ("wet", "a", 100.0e-9); n.R ("a", "m", 47.0e3);
    n.R ("m", "p", 47.0e3);    n.C ("m", "d", 6.8e-9);     n.R ("d", "p", 10.0e3);
    n.C ("m", "p", 33.0e-12);
    n.opamp ("0", "m", "p");
    n.R ("p", "q", 1.0e3);     n.C ("q", "o", 1.0e-6);     n.R ("o", "0", 100.0e3);
    n.output ("o");
}
} // namespace networks

namespace
{
constexpr double kFilterExact = 9000.0;
constexpr double kRest = 4.0e-3, kReach = 1.4e-3; // seconds
constexpr double kFull = 0.94;                    // the transconductor is at its end from here on

struct VibratoControl { double clock, dry, wet; };

struct VibratoVoice
{
    void prepare (double rate, int side)
    {
        *this = VibratoVoice();
        networks::vibratoEmphasis (emphasis);
        networks::vibratoAntiAlias (before);
        networks::vibratoRecovery (after);
        networks::vibratoOutput (output);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && before.prepare (rate, 16000.0) && after.prepare (rate, kFilterExact) && output.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (9.0), 0.25e-3 }, rate, 0x3B20u + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); before.reset(); after.reset(); output.reset(); line.reset(); }
    double run (double x, const VibratoControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), 3.4);
        return c.dry * x + c.wet * rail (output.process (after.process (line.process (before.process (p), c.clock))), 3.4);
    }
    Net emphasis, before, after, output;
    Bucket line;
};

class PitchVibrato : public MonoPedal<VibratoVoice, VibratoControl>
{
public:
    enum Param { speed, depth, rise, mix, trigger, level, spread, headroom, notes };
    using MonoPedal::MonoPedal;

private:
    void build() override
    {
        MonoPedal::build();
        turn_.prepare (fs());
        for (auto& s : smooth_) s.prepare (fs(), 1.0 / (2.0 * kPi * 470.0e3 * 47.0e-9));
        fall_ = std::exp (-1.0 / (0.1 * fs()));
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); charge_ = 0.0; for (auto& s : smooth_) s.snap (0.0); }
    void dials() noexcept override
    {
        // The pot is the shunt leg of a bridged-T, whose frequency goes with one over
        // the root of it: 2 to 15 Hz.
        const double shunt = 4.7e3 + speedPot (250.0e3, value (speed) / 10.0);
        turn_.setHz (sweepHz (notes, 2.0 * std::sqrt (254.7e3 / shunt), 0.05, 20.0));
        // Time to full depth follows the resistance between the 0.15 and 5 s of the
        // specification; the shape is that of the capacitor behind it.
        const double seconds = 0.15 + 4.85 * taperFraction (Taper::audio, value (rise) / 10.0);
        grow_ = std::exp (std::log (1.0 - kFull) / (seconds * fs()));
        const Blend b (value (mix));
        const double g = dsp::dbToGain (value (headroom));
        const bool bypass = picked (trigger) == 2;
        to (in_, g); to (out_, (bypass ? 1.0 : dsp::dbToGain (value (level))) / g);
        to (dry_, bypass ? 1.0 : b.dry); to (wet_, bypass ? 0.0 : b.wet);
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        charge_ = picked (trigger) == 0 ? 1.0 - (1.0 - charge_) * grow_ : charge_ * fall_;
        const double size = std::min (1.0, charge_ / kFull) * value (depth) / 10.0;
        for (size_t s = 0; s < 2; ++s)
            clock_[s] = 512.0 / (kRest + kReach * smooth_[s].next (size * sine (turn_.at ((double) s * offset_))));
        turn_.advance();
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    VibratoControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    Phase turn_;
    std::array<Lag, 2> smooth_;
    Ramp dry_, wet_;
    std::array<double, 2> clock_ {};
    double charge_ = 0.0, grow_ = 0.0, fall_ = 0.0, dryNow_ = 0.0, wetNow_ = 1.0, offset_ = 0.0;
};
} // namespace

void addPitchVibrato (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.pitch-vibrato";
    i.name = "Heron Vibrato";
    i.reference = "Boss VB-2";
    i.method = Method::circuit;
    i.note = "Emphasis, all filters, sine oscillator range, control smoothing and rise circuit follow the factory schematic. "
             "One capacitor of the first low-pass is printed over on the scan and taken as 47 pF. "
             "4 ms at rest is published; the reach of 1.4 ms either way at full depth is our choice and keeps the clock within the 200 kHz of the delay line. "
             "Trigger: Latch sweeps, Unlatch lets the sweep die down, Bypass is the direct sound. Mix, Level, Spread, Headroom and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 4.0f),
        knob ("depth", "Depth", 6.0f),
        knob ("rise", "Rise Time", 2.0f),
        percent ("mix", "Mix", 100.0f),
        choice ("trigger", "Trigger", { "Latch", "Unlatch", "Bypass" }, 0),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<PitchVibrato> (r, i);
}
} // namespace mr::modulation
