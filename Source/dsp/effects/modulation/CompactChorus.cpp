// One 1024-stage delay line behind a lifted treble, mixed with the direct sound.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void followerLowpass (Net& n, const char* in, const char* out, double r, double c1, double c2, double c3)
{
    n.R (in, "fa", r);   n.C ("fa", "0", c1);
    n.R ("fa", "fb", r); n.C ("fb", out, c2);
    n.R ("fb", "fc", r); n.C ("fc", "0", c3);
    n.follower ("fc", out);
}

void compactEmphasis (Net& n)
{
    n.input ("in");
    n.C ("in", "a", 47.0e-9);  n.R ("a", "b", 1.0e3);      n.R ("b", "0", 470.0e3);
    n.follower ("b", "e");
    n.C ("e", "c", 1.0e-6);
    n.R ("c", "m", 47.0e3);    n.C ("c", "d", 6.8e-9);     n.R ("d", "m", 10.0e3);
    n.R ("m", "p", 47.0e3);    n.C ("m", "p", 100.0e-12);
    n.opamp ("0", "m", "p");
    n.output ("p");
}

void compactAntiAlias (Net& n)
{
    n.input ("p");
    n.C ("p", "a", 33.0e-9);   n.R ("a", "0", 100.0e3);
    followerLowpass (n, "a", "e", 10.0e3, 3.3e-9, 8.2e-9, 470.0e-12);
    n.output ("e");
}

void compactRecovery (Net& n)
{
    n.input ("p");
    n.C ("p", "a", 33.0e-9);   n.R ("a", "0", 330.0e3);
    followerLowpass (n, "a", "e", 10.0e3, 3.3e-9, 8.2e-9, 470.0e-12);
    n.output ("e");
}

void compactMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 47.0e3);
    n.input ("wet");           n.C ("wet", "w", 33.0e-9);  n.R ("w", "m", 47.0e3);
    n.R ("m", "p", 47.0e3);    n.C ("m", "d", 6.8e-9);     n.R ("d", "p", 10.0e3);
    n.C ("m", "p", 100.0e-12);
    n.opamp ("0", "m", "p");
    n.R ("p", "q", 470.0);     n.C ("q", "o", 1.0e-6);     n.R ("o", "0", 100.0e3);
    n.output ("o");
}
} // namespace networks

namespace
{
constexpr double kFilterExact = 7000.0; // hertz: where the filters turn

struct CompactControl { double clock, dry, wet; };

struct CompactVoice
{
    void prepare (double rate, int side)
    {
        *this = CompactVoice();
        networks::compactEmphasis (emphasis);
        networks::compactAntiAlias (before);
        networks::compactRecovery (after);
        networks::compactMixer (mixer);
        [[maybe_unused]] const bool ok = emphasis.prepare (rate) && before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && mixer.prepare (rate);
        assert (ok);
        line.prepare ({ 1024, Bucket::ceilingAt (9.23), 0.25e-3 }, rate, 0x11C2u + (uint32_t) side);
        cut.prepare (rate);
    }
    void reset() noexcept { emphasis.reset(); before.reset(); after.reset(); mixer.reset(); line.reset(); cut.reset(); }
    double run (double x, const CompactControl& c) noexcept
    {
        // The op-amps idle at 5.6 V on a 9.23 V rail, so they clip upwards first.
        const double p = rail (emphasis.process (x), 2.6, 4.3);
        const double wet = after.process (line.process (before.process (p), c.clock));
        return rail (mixer.process (c.dry * p, c.wet * cut.process (wet)), 2.6, 4.3);
    }
    Net emphasis, before, after, mixer;
    Bucket line;
    LowCut cut;
};

class CompactChorus : public MonoPedal<CompactVoice, CompactControl>
{
public:
    enum Param { speed, depth, blend, lowcut, level, notes };
    using MonoPedal::MonoPedal;
    double tailSeconds() const noexcept override { return 0.7; } // 1 uF into 100k at the jack

private:
    void build() override { MonoPedal::build(); turn_.prepare (fs()); smooth_.prepare (fs(), 1.0 / (2.0 * kPi * 220.0e3 * 10.0e-9)); }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); smooth_.snap (0.0); }
    void dials() noexcept override
    {
        // 47k / 33k set the size of the triangle; the pot and its 10k end stop give
        // the integrator a part of the square.
        const double share = potShare (100.0e3 * value (speed) / 10.0 + 10.0e3, 110.0e3, 1.0e6);
        turn_.setHz (sweepHz (notes, integratorHz (47.0e3, 33.0e3, share, 1.0e6, 100.0e-9), 0.05, 20.0));
        const Blend b (value (blend));
        to (dry_, b.dry); to (wet_, b.wet);
        to (in_, 1.0); to (out_, dsp::dbToGain (value (level)));
        for (auto& v : voice_) v.cut.set (value (lowcut));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        const double u = smooth_.next (triangle (turn_.at()) * value (depth) / 5.0);
        turn_.advance();
        // Clock period through the three measured points: 110 kHz at rest, 128 and
        // 100 kHz at the ends of the sweep with DEPTH in the middle.
        clock_ = 1.0e6 / (9.09091 + (1.09375 - 0.18466 * u) * u);
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    CompactControl control (int) noexcept override { return { clock_, dryNow_, wetNow_ }; }

    Phase turn_;
    Lag smooth_;
    Ramp dry_, wet_;
    double clock_ = 110.0e3, dryNow_ = 1.0, wetNow_ = 1.0;
};
} // namespace

void addCompactChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.compact-chorus";
    i.name = "Harbour Chorus";
    i.reference = "Boss CE-2";
    i.method = Method::circuit;
    i.note = "Input stage, both filters, mixer and oscillator are solved from component values; the delay line is sampled by its own clock. "
             "Transistor followers are ideal. The clock runs through three measured points and is extrapolated beyond half depth. "
             "Distortion and noise of the line follow the data sheet of its type. Blend, Low Cut, Level and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 4.0f),
        knob ("depth", "Depth", 5.0f),
        percent ("blend", "Blend", 50.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<CompactChorus> (r, i);
}
} // namespace mr::modulation
