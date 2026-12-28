// The purple flanger of 1980: diodes across the stage where the wet sound comes round again, a clock that a pair of
// transistors turns from volts into octaves, and a large capacitor on it that lets fast sweeps shrink.
#include "Bucket.h"
#include "Networks.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 9000.0;

struct LilacPot { int low, high; };
// Lifted signal and the wet one -> stage output, and what is left of the wet signal behind 220n, which the mixer hears as
// well: its 27k hang on it. RES feeds back through 47n on both sides of the pot; the trimmer behind it is set once.
LilacPot lilacLimiter (Net& n, double trimmer)
{
    n.input ("in");
    n.R ("in", "a", 82.0e3);   n.R ("in", "y", 220.0e3);   n.C ("y", "a", 220.0e-12);
    n.C ("a", "m", 47.0e-9);
    n.input ("wet");
    n.C ("wet", "w", 220.0e-9); n.R ("w", "0", 27.0e3);    n.C ("w", "h", 47.0e-9);
    LilacPot p;
    p.high = n.variable ("h", "r", 25.0e3);
    p.low  = n.variable ("r", "0", 25.0e3);
    n.C ("r", "s", 47.0e-9);   n.R ("s", "m", 39.0e3 + trimmer);
    n.R ("m", "o", 47.0e3);
    n.R ("m", "d", 4.7e3);     n.diodes ("d", "o", 2.52e-9, 1.752 * circuit::kVt);
    n.opamp ("0", "m", "o");
    n.output ("o");            n.output ("w");
    return p;
}
void lilacBefore (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 10.0e3);   n.C ("a", "e", 12.0e-9);
    n.R ("a", "b", 10.0e3);    n.C ("b", "0", 150.0e-12);
    n.follower ("b", "e");
    n.C ("e", "i", 33.0e-9);   n.R ("i", "0", 100.0e3);
    n.output ("i");
}
// Three poles around a follower, then two around an op-amp that turns the wave over.
void lilacAfter (Net& n)
{
    n.input ("in");
    n.C ("in", "h", 33.0e-9);  n.R ("h", "0", 330.0e3);
    n.R ("h", "a", 10.0e3);    n.C ("a", "0", 3.9e-9);
    n.R ("a", "b", 10.0e3);    n.C ("b", "e", 8.2e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "0", 330.0e-12);
    n.follower ("c", "e");
    n.C ("e", "f", 220.0e-9);  n.R ("f", "g", 47.0e3);     n.C ("g", "0", 1.0e-9);
    n.R ("g", "m", 22.0e3);    n.C ("m", "o", 150.0e-12);  n.R ("g", "o", 47.0e3);
    n.opamp ("0", "m", "o");
    n.output ("o");
}
void lilacMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 47.0e3);
    n.input ("wet");           n.R ("wet", "m", 27.0e3);
    n.R ("m", "o", 47.0e3);    n.C ("m", "o", 100.0e-12);  n.C ("m", "y", 6.8e-9);   n.R ("y", "o", 10.0e3);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 1.0e-6);    n.R ("z", "0", 100.0e3);
    n.output ("z");
}

// Volts of the panel -> clock. 220k lead them to 22 uF at the base of a transistor; 4.7k further on sits its twin, tied as a
// diode, that carries the current of the clock trimmer. Every 21 mV over the 4.7k more than double what the first one draws
// from the capacitor of the oscillator, and what comes through them adds to the current of the twin.
class LilacClock
{
public:
    static constexpr double kTrimmed = 8.6e-6;                // amperes through 330k and the trimmer
    static constexpr double kPath = 220.0e3, kBetween = 4.7e3, kFarads = 22.0e-6, kSaturation = 3.7e-14;
    static constexpr double kFixed = 0.70e-6;                 // seconds the oscillator needs to turn round: with it the shortest delay is 1 ms
    static constexpr double kCharge = 1.54e-10;               // 2.8 V on 55 pF: gives the 50 kHz of the adjustment with every knob down

    void prepare (double fs) noexcept { k_ = 1.0 / (kFarads * fs); }
    void snap (double volts) noexcept
    {
        base_ = 0.5;
        for (int i = 0; i < 40; ++i) { const double through = (volts - at (i_)) / kPath; i_ += 0.5 * (std::max (through, -0.8 * kTrimmed) - i_); }
        base_ = at (i_);
    }
    // Hertz of one phase. One step of the voltage on the capacitor, solved together with the diode.
    double next (double volts) noexcept
    {
        const double held = base_ + k_ * volts / kPath, load = 1.0 + k_ / kPath;
        for (int i = 0; i < 2; ++i)
        {
            const double sum = kTrimmed + i_, f = kVt * std::log (sum / kSaturation) + kBetween * i_ - (held - k_ * i_) / load;
            i_ = std::max (i_ - f / (kVt / sum + kBetween + k_ / load), -0.9 * kTrimmed);
        }
        base_ = (held - k_ * i_) / load;
        return hertz();
    }
    double hertz() const noexcept { return 0.5 / (kFixed + kCharge / ((kTrimmed + i_) * std::exp (kBetween * i_ / kVt))); }
private:
    static constexpr double kVt = 0.02585;
    static double at (double i) noexcept { return kVt * std::log ((kTrimmed + i) / kSaturation) + kBetween * i; }
    double base_ = 0.5, i_ = 0.0, k_ = 0.0;
};

struct LilacControl { double clock, dry, wet; };

struct LilacVoice
{
    static constexpr double kUp = 4.2, kDown = 3.6;           // op-amps on 9 V that rest at 4.5
    static constexpr double kTrimmer = 17.0e3;                 // ohms: RES full up stays just below howling

    void prepare (double rate, int side)
    {
        *this = LilacVoice();
        networks::compactEmphasis (emphasis);                 // the same input stage as in the chorus of the same year, part for part
        res = lilacLimiter (limiter, kTrimmer); lilacBefore (before); lilacAfter (after); lilacMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && limiter.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        // The 5 V type on 5.6 V: 2.5 % distortion at 0.4 V rms, 0.2 mV of noise.
        line.prepare ({ 1024, 1.04, 0.2e-3, 0.85 }, rate, 0xBF2u + (uint32_t) side);
    }
    void reset() noexcept { emphasis.reset(); limiter.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); }
    double run (double x, const LilacControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kUp, kDown);
        const double wet = rail (after.process (line.read (c.clock)), kUp, kDown);
        line.write (before.process (rail (limiter.process (p, wet), kUp, kDown)));
        return rail (mixer.process (c.dry * p, c.wet * limiter.out (1)), kUp, kDown);
    }
    Net emphasis, limiter, before, after, mixer;
    LilacPot res {};
    Bucket line;
};

class LilacFlanger : public SweptPedal<LilacVoice, LilacControl>
{
public:
    enum Param { manual, depth, rate_, res, mix, level, spread, notes };
    explicit LilacFlanger (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.0; }

private:
    void build() override { SweptPedal::build(); for (auto& c : turn_into_) c.prepare (fs()); }
    void panel() noexcept override
    {
        // Comparator 220k over 180k, 1.5k and a reverse-audio pot of 250k, two 33 uF back to back: 13.6 s down to 81 ms.
        speed (integratorHz (220.0e3, 180.0e3, 1.0, 1.5e3 + speedPot (250.0e3, value (rate_) / 10.0), 16.5e-6), 0.03, 20.0);
        const double k = taperFraction (Taper::reverseAudio, value (res) / 10.0);
        for (auto& v : voice_) { v.limiter.set (v.res.low, 50.0e3 * k + 1.0); v.limiter.set (v.res.high, 50.0e3 * (1.0 - k) + 1.0); }
        // MANUAL behind 68k, 150k to the supply and 470k to ground, less one base: 1.03 V to 4.45 V.
        fixed_ = (kSupply / 150.0e3 + kSupply * value (manual) / 10.0 / 68.0e3) / (1.0 / 68.0e3 + 1.0 / 150.0e3 + 1.0 / 470.0e3) - 0.60;
        share_ = value (depth) / 10.0;
    }
    // DEPTH fades from the voltage of MANUAL over to the triangle: 1.64 V to both sides of half the supply.
    static constexpr double kSupply = 5.65;
    double steer (double p) const noexcept { return (1.0 - share_) * fixed_ + share_ * (0.5 * kSupply + 1.64 * triangle (p)); }
    void start (size_t s, double p) noexcept override { turn_into_[s].snap (steer (p)); clock_[s] = turn_into_[s].hertz(); }
    void move (size_t s, double p) noexcept override { clock_[s] = turn_into_[s].next (steer (p)); }
    LilacControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<LilacClock, 2> turn_into_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double fixed_ = 1.03, share_ = 0.5;
};
} // namespace

void addLilacFlanger (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.lilac-flanger";
    i.name = "Lilac Flanger";
    i.reference = "BOSS BF-2 Flanger";
    i.method = Method::circuit;
    i.note = "Input stage, the summing stage with its diodes and the way back through RES, both filters, mixer, oscillator and the transistors that steer the clock are solved from a published trace with values and measured voltages. "
             "The clock starts from the 50 kHz of the adjustment, a delay of 10 ms; its shortest delay of 1 ms is taken as twice the 0.5 ms that the maker gives for the bass model with half the stages. "
             "The trimmer of the feedback stands just below howling, as the adjustment asks. Noise and distortion of the line follow the data sheet of its type. "
             "Mix, Level, Spread and Note are additions.";
    i.params = {
        knob ("manual", "Manual", 4.0f),
        knob ("depth", "Depth", 6.0f),
        speedKnob ("rate", "Rate", 3.5f),
        knob ("res", "Res", 3.0f),
    };
    addExtras (i.params, -1.0f);
    addBlock<LilacFlanger> (r, i);
}
} // namespace mr::modulation
