// Two companded delay lines swept against each other. The output stages are
// cross-coupled, so what both sides share gets quieter and the difference louder.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void pairedEmphasis (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 10.0e3);   n.C ("a", "b", 47.0e-9);    n.R ("b", "0", 1.0e6);
    n.follower ("b", "e");
    n.R ("e", "m", 47.0e3);    n.C ("e", "d", 4.7e-9);     n.R ("d", "m", 10.0e3);
    n.R ("m", "p", 33.0e3);    n.C ("m", "p", 100.0e-12);
    n.opamp ("0", "m", "p");
    n.output ("p");
}

void pairedFilter (Net& n, bool recovery)
{
    n.input ("p");
    if (recovery) { n.C ("p", "a", 22.0e-9); n.R ("a", "0", 340.0e3); }
    else          { n.C ("p", "a", 1.0e-6);  n.R ("a", "0", 100.0e3); }
    followerLowpass (n, "a", "e", 10.0e3, 470.0e-12, 1.8e-9, 220.0e-12);
    n.output ("e");
}

void pairedLowBand (Net& n)
{
    n.input ("in");
    n.R ("in", "a", 68.0e3);   n.C ("a", "0", 22.0e-9);
    n.follower ("a", "e");
    n.C ("e", "o", 1.0e-6);    n.R ("o", "0", 1.0e6);
    n.output ("o");
}

int pairedOutput (Net& n, bool crossed, bool lowBand)
{
    for (const char* name : { "dryA", "dryB", "low", "wetA", "wetB" }) n.input (name);
    const auto stage = [&n] (const char* m, const char* d, const char* o)
    {
        n.R (m, o, 47.0e3);    n.C (m, d, 4.7e-9);         n.R (d, o, 10.0e3);
        n.C (m, o, 47.0e-12);
        n.opamp ("0", m, o);
    };
    n.R ("dryA", "mA", 33.0e3); n.R ("dryB", "mB", 33.0e3);
    n.R ("low", "mA", lowBand ? 220.0e3 : 1.0e12); n.R ("low", "mB", lowBand ? 220.0e3 : 1.0e12);
    n.C ("wetA", "a", 18.0e-9); n.R ("a", "mA", 47.0e3);
    n.C ("wetB", "b", 18.0e-9); n.R ("b", "mB", 47.0e3);
    const int mono = n.variable ("wetB", "s", 1.0e9);
    n.C ("s", "t", 18.0e-9);    n.R ("t", "mA", 39.0e3);   n.R ("s", "0", 1.0e6);
    stage ("mA", "dA", "A");
    stage ("mB", "dB", "B");
    // Each output reaches the other stage through 3.3 nF and a thin network.
    const double k = crossed ? 1.0 : 1.0e6;
    n.C ("B", "x", 3.3e-9);     n.R ("x", "mA", 180.0e3 * k); n.C ("x", "y", 1.2e-9); n.R ("y", "mA", 33.0e3 * k);
    n.C ("A", "u", 3.3e-9);     n.R ("u", "mB", 180.0e3 * k); n.C ("u", "v", 1.2e-9); n.R ("v", "mB", 33.0e3 * k);
    n.output ("A");             n.output ("B");
    return mono;
}
} // namespace networks

namespace
{
constexpr double kSwing = 3.8;      // 9 V supply
constexpr double kClamp = 3.7;      // zener pair across the compressor
constexpr double kRest = 7.5e-3;    // seconds, from the rack unit's table

// What the buttons connect. Speed: 82k beside R36, or a short across it. Sweep: a
// short, 470k or 220k beside R38. Button 1 connects nothing.
struct Buttons { double speedOhms, sweepOhms; };
Buttons buttons (int mode) noexcept
{
    static constexpr bool down[10][4] { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 }, { 1, 1, 0, 0 },
                                        { 1, 0, 1, 0 }, { 1, 0, 0, 1 }, { 0, 1, 1, 0 }, { 0, 1, 0, 1 }, { 0, 0, 1, 1 } };
    const auto& b = down[std::clamp (mode, 0, 9)];
    const double r36 = b[3] ? 0.0 : (b[2] ? 1.0 / (1.0 / 330.0e3 + 1.0 / 82.0e3) : 330.0e3);
    const double r38 = b[1] ? 0.0 : 1.0 / (1.0 / 22.0e3 + (b[2] ? 1.0 / 470.0e3 : 0.0) + (b[3] ? 1.0 / 220.0e3 : 0.0));
    return { r36 + 180.0e3, r38 + 33.0e3 };
}

class PairedChorus : public ModEffect
{
public:
    enum Param { mode, mix, output, level, noise, notes };
    using ModEffect::ModEffect;

private:
    void build() override
    {
        over_.enable (factor() > 1);
        [[maybe_unused]] bool ok = true;
        for (size_t s = 0; s < 2; ++s)
        {
            emphasis_[s] = Net(); networks::pairedEmphasis (emphasis_[s]); ok = emphasis_[s].prepare (rate()) && ok;
            after_[s] = Net(); networks::pairedFilter (after_[s], true); ok = after_[s].prepare (rate(), 9000.0) && ok;
            line_[s].prepare ({ 1024, Bucket::ceilingAt (6.8), 0.25e-3 }, rate(), 0xDC20u + (uint32_t) s);
            expander_[s].prepare (rate(), 0.47e-6);
            sweep_[s].prepare (fs(), 30.0);
        }
        before_ = Net(); networks::pairedFilter (before_, false); ok = before_.prepare (rate(), 9000.0) && ok;
        low_ = Net(); networks::pairedLowBand (low_); ok = low_.prepare (rate()) && ok;
        out_ = Net(); mono_ = networks::pairedOutput (out_); ok = out_.prepare (rate()) && ok;
        assert (ok);
        compressor_.prepare (rate(), 0.47e-6);
        turn_.prepare (fs());
    }
    void clear() noexcept override
    {
        over_.reset(); before_.reset(); low_.reset(); out_.reset(); compressor_.reset(); turn_.reset();
        for (size_t s = 0; s < 2; ++s) { emphasis_[s].reset(); after_[s].reset(); line_[s].reset(); expander_[s].reset(); sweep_[s].snap (0.0); }
    }
    void unlink() noexcept override { emphasis_[1] = emphasis_[0]; }
    void dials() noexcept override
    {
        const Buttons b = buttons (picked (mode));
        turn_.setHz (sweepHz (notes, integratorHz (100.0e3, 33.0e3, 1.0, b.speedOhms, 4.7e-6), 0.05, 20.0));
        // 47k over the leg is the gain of the stage that drives the clock. The scale
        // gives button 2 the 2.5 ms to either side of the rack unit's table; the others
        // then come out at its 1.5 ms by themselves.
        swing_ = 2.5e-3 * 33.0e3 / b.sweepOhms;
        const Blend m (value (mix));
        to (dry_, m.dry); to (wet_, m.wet); to (level_, dsp::dbToGain (value (level)));
        single_ = picked (output) == 0;
        out_.set (mono_, single_ ? 1.0 : 1.0e9);
        const double n = value (noise) / 100.0;
        hiss_ = 300.0 * n * n;
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double u = triangle (turn_.at()) * swing_;
        turn_.advance();
        const double clock[2] { 512.0 / (kRest + sweep_[0].next (u)), 512.0 / (kRest + sweep_[1].next (-u)) };
        const double dry = dry_.next(), wet = wet_.next(), level = level_.next();
        over_.process (l, r, [&] (double& a, double& b) noexcept
        {
            const double pa = rail (emphasis_[0].process (a), kSwing), pb = linked() ? pa : rail (emphasis_[1].process (b), kSwing);
            const double both = 0.5 * (pa + pb); // the pedal has one input
            const double into = before_.process (compressor_.process (both, kClamp));
            double w[2];
            for (size_t s = 0; s < 2; ++s) w[s] = expander_[s].process (after_[s].process (line_[s].process (into, clock[s], hiss_)));
            const double u5[5] { dry * pa, dry * pb, dry * low_.process (both), wet * w[0], wet * w[1] };
            out_.processAll (u5);
            a = rail (out_.out (0), kSwing);
            b = rail (out_.out (1), kSwing);
        });
        l *= level; r *= level;
        if (single_) r = l;
    }

    StereoOversampler over_;
    std::array<Net, 2> emphasis_, after_;
    Net before_, low_, out_;
    int mono_ = 0;
    std::array<Bucket, 2> line_;
    Compressor compressor_;
    std::array<Expander, 2> expander_;
    Phase turn_;
    std::array<Lag, 2> sweep_;
    Ramp dry_, wet_, level_;
    double swing_ = 0.0, hiss_ = 0.0;
    bool single_ = false;
};
} // namespace

void addPairedChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.paired-chorus";
    i.name = "Paired Current Chorus";
    i.reference = "Boss DC-2 / DC-2W Dimension C";
    i.method = Method::circuit;
    i.note = "Emphasis, compander, filters, cross-coupled output stages, oscillator speeds and the relative sweep of the buttons follow a clone schematic of the 1985 pedal. "
             "The delay of 7.5 ms and the absolute sweep are taken from the published table of the rack unit. "
             "Button 1 connects nothing, so a pair with 1 equals the other button alone. Both lines are fed with the sum of left and right; the direct sound stays stereo. "
             "Mix, Level, Noise and Note are additions, and Noise goes far beyond the data sheet on purpose.";
    i.params = {
        choice ("mode", "Mode", { "1", "2", "3", "4", "1+2", "1+3", "1+4", "2+3", "2+4", "3+4" }, 1),
        percent ("mix", "Mix", 50.0f),
        choice ("output", "Output", { "Mono", "Stereo" }, 1),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        percent ("noise", "Noise", 0.0f),
        note(),
    };
    addBlock<PairedChorus> (r, i);
}
} // namespace mr::modulation
