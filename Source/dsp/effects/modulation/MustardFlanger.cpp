// Flanger with four knobs: a clock from 40 to 550 kilohertz, diodes across the summing stage
// and a quiet wet signal, which keeps it nearer to a chorus than to a jet.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 9000.0;

void mustardEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 47.0e-9);  n.R ("a", "0", 510.0e3);
    n.opamp ("a", "m", "o");
    n.R ("m", "o", 91.0e3);    n.C ("m", "o", 100.0e-12);
    n.R ("m", "g", 18.0e3);    n.C ("g", "0", 4.0e-9);
    n.output ("o");
}
struct MustardPot { int low, high; };
MustardPot mustardLimiter (Net& n, double trimmer)
{
    n.input ("in");            n.R ("in", "a", 180.0e3);   n.C ("a", "m", 20.0e-9);
    n.input ("wet");
    MustardPot p;
    p.high = n.variable ("wet", "k", 25.0e3);
    p.low  = n.variable ("k", "0", 25.0e3);
    n.C ("k", "t", 22.0e-9);   n.R ("t", "m", 47.0e3 + trimmer);
    n.R ("m", "o", 100.0e3);
    n.R ("m", "d", 10.0e3);    n.diodes ("d", "o", 2.52e-9, 1.752 * circuit::kVt);
    n.opamp ("0", "m", "o");
    n.output ("o");
    return p;
}
void mustardAntiAlias (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 12.0e3);   n.C ("a", "e", 10.0e-9);
    n.R ("a", "b", 12.0e3);    n.C ("b", "0", 120.0e-12);
    n.follower ("b", "e");
    n.C ("e", "i", 33.0e-9);   n.R ("i", "0", 100.0e3);
    n.output ("i");
}
void mustardRecovery (Net& n)
{
    n.input ("in");
    n.C ("in", "h", 1.0e-6);   n.R ("h", "a", 18.0e3);     n.C ("a", "0", 1.5e-9);
    n.R ("a", "m", 18.0e3);    n.R ("m", "o", 18.0e3);     n.C ("m", "o", 1.0e-9);
    n.opamp ("0", "m", "o");
    n.R ("o", "b", 13.0e3);    n.C ("b", "e", 3.0e-9);
    n.R ("b", "c", 13.0e3);    n.C ("c", "0", 560.0e-12);
    n.follower ("c", "e");
    n.C ("e", "z", 1.0e-6);    n.R ("z", "0", 50.0e3);
    n.output ("z");
}
void mustardMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 47.0e3);
    n.input ("wet");           n.C ("wet", "w", 1.0e-6);   n.R ("w", "m", 51.0e3);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 100.0e-12);
    n.R ("m", "d", 18.0e3);    n.C ("d", "o", 4.0e-9);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 10.0e-6);   n.R ("z", "0", 100.0e3);
    n.output ("z");
}

struct MustardControl { double clock, dry, wet; };

struct MustardVoice
{
    static constexpr double kSwing = 3.3;
    static constexpr double kTrimmer = 60.0e3;               // ohms: ten degrees short of howling, as the service guide has it

    void prepare (double rate, int side)
    {
        *this = MustardVoice();
        mustardEmphasis (emphasis); regen = mustardLimiter (limiter, kTrimmer); mustardAntiAlias (before); mustardRecovery (after); mustardMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && limiter.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, 0.93, 0.2e-3 }, rate, 0xF109u + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); limiter.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); }
    double run (double x, const MustardControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kSwing);
        const double wet = after.process (line.read (c.clock));
        line.write (before.process (limiter.process (p, wet)));
        return rail (mixer.process (c.dry * p, c.wet * wet), kSwing);
    }
    Net emphasis, limiter, before, after, mixer;
    MustardPot regen {};
    Bucket line;
};

class MustardFlanger : public SweptPedal<MustardVoice, MustardControl>
{
public:
    enum Param { speed_, regen, width, delay, mix, level, spread, notes };
    explicit MustardFlanger (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override { SweptPedal::build(); for (auto& l : lag_) l.seconds (fs(), 220.0e3 * 150.0e3 / 370.0e3 * 0.22e-6); }
    void panel() noexcept override
    {
        // 51k against 82k size the triangle; two 47 uF back to back time it.
        const double ohms = 1.2e3 + speedPot (500.0e3, value (speed_) / 10.0);
        speed (integratorHz (82.0e3, 51.0e3, 1.0, ohms, 23.5e-6), 0.03, 20.0);
        const double k = value (regen) / 10.0;
        for (auto& v : voice_) { v.limiter.set (v.regen.low, 50.0e3 * k + 1.0); v.limiter.set (v.regen.high, 50.0e3 * (1.0 - k) + 1.0); }
        fixed_ = value (delay) / 10.0; share_ = value (width) / 10.0;
    }
    // WIDTH fades from the voltage of DELAY TIME over to the oscillator.
    double steer (double p) const noexcept { return (1.0 - share_) * fixed_ + share_ * (0.5 + 0.5 * triangle (p)); }
    static double clockAt (double v) noexcept { return 40.0e3 * std::exp (2.6210 * v); }       // up to 550 kHz
    void start (size_t s, double p) noexcept override { lag_[s].snap (steer (p)); clock_[s] = clockAt (lag_[s].value()); }
    void move (size_t s, double p) noexcept override { clock_[s] = clockAt (lag_[s].next (steer (p))); }
    MustardControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<Lag, 2> lag_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double fixed_ = 0.5, share_ = 0.5;
};
} // namespace

void addMustardFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.mustard-flanger";
    i.name = "Mustard Flanger";
    i.reference = "Ibanez FL-9 Flanger";
    i.method = Method::circuit;
    i.inputDb = -6.0f;                                        // its diodes take the wet signal from a loud guitar
    i.note = "Emphasis, the summing stage with its diodes, both filters, mixer and oscillator follow a redrawn schematic of the later model that shares this circuit; the clock's 40 to 550 kHz and the point where the regeneration is trimmed come from the service guide. "
             "Between its ends the clock is taken as exponential, as its transistor makes it. Distortion and noise of the 5 V delay line are those of its data sheet. The size of one capacitor in the sweep and the taper of the pots are guesses. "
             "Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("speed", "Speed", 3.5f), knob ("regen", "Regen", 6.0f), knob ("width", "Width", 7.0f), knob ("delay", "Delay Time", 5.0f) };
    addExtras (i.params, -1.0f);
    addBlock<MustardFlanger> (r, i);
}
} // namespace mr::modulation
