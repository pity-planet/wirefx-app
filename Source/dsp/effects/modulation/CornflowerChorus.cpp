// Stereo chorus on a 5 V delay line: diodes hold what goes into it, a gate closes behind it
// as soon as nobody plays, and the second jack takes the wet signal away instead of adding it.
#include "Bucket.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kFilterExact = 6000.0;

void cornflowerEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 47.0e-9);  n.R ("a", "b", 1.0e3);      n.R ("b", "0", 510.0e3);
    n.follower ("b", "e");
    n.C ("e", "c", 1.0e-6);
    n.R ("c", "m", 91.0e3);    n.C ("c", "d", 2.2e-9);     n.R ("d", "m", 27.0e3);
    n.R ("m", "o", 91.0e3);    n.C ("m", "o", 47.0e-12);
    n.opamp ("0", "m", "o");
    n.output ("o");
}
void cornflowerAntiAlias (Net& n)
{
    n.input ("in");
    n.R ("in", "x", 4.7e3);    n.diodes ("x", "0", 2.52e-9, 1.752 * circuit::kVt);
    n.R ("x", "a", 10.0e3);    n.C ("a", "e", 18.0e-9);
    n.R ("a", "b", 10.0e3);    n.C ("b", "0", 270.0e-12);
    n.follower ("b", "e");
    n.C ("e", "i", 33.0e-9);   n.R ("i", "0", 100.0e3);
    n.output ("i");
}
void cornflowerRecovery (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 30.0e-9);  n.R ("a", "0", 340.0e3);
    n.R ("a", "b", 10.0e3);    n.C ("b", "0", 2.7e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "e", 10.0e-9);
    n.R ("c", "d", 10.0e3);    n.C ("d", "0", 680.0e-12);
    n.follower ("d", "e");
    n.output ("e");
}
void cornflowerMixer (Net& n)
{
    n.input ("dry");           n.C ("dry", "a", 0.1e-6);   n.R ("a", "m", 91.0e3);
    n.input ("wet");           n.C ("wet", "b", 0.03e-6);  n.R ("b", "m", 82.0e3);   n.R ("b", "0", 45.0e3); // both 0.06 uF in series; 100k and the other jack's 82k
    n.R ("m", "o", 91.0e3);    n.C ("m", "o", 47.0e-12);
    n.R ("m", "d", 27.0e3);    n.C ("d", "o", 2.2e-9);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 10.0e-6);   n.R ("z", "0", 100.0e3);
    n.output ("z");
}

struct CornflowerControl { double clock, dry, wet; };

struct CornflowerVoice
{
    static constexpr double kSwing = 3.6;

    void prepare (double rate, int side)
    {
        *this = CornflowerVoice();
        cornflowerEmphasis (emphasis); cornflowerAntiAlias (before); cornflowerRecovery (after); cornflowerMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        // Data sheet of the 5 V type: 2.5 % distortion at 0.36 V rms, 0.2 mV of noise.
        line.prepare ({ 1024, 0.93, 0.2e-3 }, rate, 0xC509u + (uint32_t) side);
        release = std::exp (-1.0 / (330.0e3 * 0.133e-6 * rate));
        smooth = 1.0 - std::exp (-1.0 / (0.002 * rate));
    }
    void reset() noexcept { emphasis.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); held = open = 0.0; }
    double run (double x, const CornflowerControl& c) noexcept
    {
        const double p = rail (emphasis.process (x), kSwing);
        // Detector: an open amplifier, about a thousandfold in the middle of the band, two
        // diodes and 0.13 uF. While it holds, the transistor across the wet signal is shut.
        held = std::max (held * release, std::min (3.6, 1000.0 * std::abs (p)) - 1.2);
        open += smooth * ((held > 1.2 ? 1.0 : 0.05) - open);
        const double wet = open * after.process (line.process (before.process (p), c.clock));
        return rail (mixer.process (c.dry * p, c.wet * wet), kSwing);
    }
    Net emphasis, before, after, mixer;
    Bucket line;
    double release = 0.0, smooth = 1.0, held = 0.0, open = 0.0;
};

class CornflowerChorus : public SweptPedal<CornflowerVoice, CornflowerControl>
{
public:
    enum Param { speed_, width, output, mix, level, spread, notes };
    explicit CornflowerChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.7; }

private:
    void build() override
    {
        SweptPedal::build();
        for (auto& s : lag_) s.prepare (fs(), 1.0 / (2.0 * kPi * 220.0e3 * 10.0e-9));
        for (auto& s : side_) s.seconds (fs(), 0.012);
    }
    void panel() noexcept override
    {
        const double share = potShare (100.0e3 * value (speed_) / 10.0 + 10.0e3, 110.0e3, 1.0e6);
        speed (integratorHz (47.0e3, 33.0e3, share, 1.0e6, 100.0e-9), 0.05, 20.0);
        depth_ = value (width) / 10.0;
        second_ = picked (output) == 1 ? -1.0 : 1.0;
    }
    bool mayLink() const noexcept override { return SweptPedal::mayLink() && target (output) == 0.0f && side_[1].value() > 0.9999; }
    void clear() noexcept override { side_[0].snap (1.0); side_[1].snap (second_); SweptPedal::clear(); }
    // The clock's capacitor starts from the sweep voltage and is charged to half of 5 V: what
    // is still missing gets shorter faster and faster. The trimmer is set for 5 ms at rest.
    static double seconds (double u) noexcept { return 5.0e-3 * std::log ((3.85 - 1.05 * u) / 2.5) / std::log (3.85 / 2.5); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (depth_ * triangle (p)); move (s, p); }
    void move (size_t s, double p) noexcept override { clock_[s] = 512.0 / seconds (lag_[s].next (depth_ * triangle (p))); side_[s].next (s == 0 ? 1.0 : second_); }
    CornflowerControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ * side_[(size_t) s].value() }; }

    std::array<Lag, 2> lag_, side_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double depth_ = 0.5, second_ = 1.0;
};
} // namespace

void addCornflowerChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.cornflower-chorus";
    i.name = "Cornflower Chorus";
    i.reference = "Ibanez CS-9 Stereo Chorus";
    i.method = Method::circuit;
    i.inputDb = -6.0f;                                        // its diodes take the wet signal from a loud guitar
    i.note = "Emphasis, the diodes in front of the delay line, both filters, both output mixers and the oscillator follow the factory schematic; the gate that mutes the wet signal in the pauses is worked out from its parts. "
             "Distortion and noise of the 5 V line are those of its data sheet. The clock is set by a trimmer on the original: 5 ms at rest and 1.7 to 7.4 ms with Width up are our choice. "
             "Stereo sends dry plus wet to the left and dry minus wet to the right. Summed to mono that is only the dry sound, so Output starts at Mono. Output stands for the two jacks; Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("speed", "Speed", 4.0f), knob ("width", "Width", 6.0f), choice ("output", "Output", { "Mono", "Stereo" }, 0) };
    addExtras (i.params, -0.5f);
    addBlock<CornflowerChorus> (r, i);
}
} // namespace mr::modulation
