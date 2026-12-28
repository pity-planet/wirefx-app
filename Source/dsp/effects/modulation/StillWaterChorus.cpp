// Two companded delay lines swept against each other, four buttons instead of knobs.
// Each output also takes a little of the other side upside down.
#include "Bucket.h"
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
constexpr double kEmphasisPole = 3386.0, kEmphasisGain = 5.7;  // 47k beside 10k and 4.7 nF
constexpr double kPad = 0.25;                                  // rack level into the compander, a choice

// The follower filter of the pedal version on both sides of a line: 10k three times, 470 pF
// to ground, 1.8 nF to the output, 220 pF to ground. With T = R C its three poles are the
// roots of 1 + (T1 + 3 T3) s + 2 T3 (T1 + T2) s s + T1 T2 T3 s s s.
struct ThreePole
{
    void prepare (double rate) noexcept
    {
        constexpr double t1 = 10.0e3 * 470.0e-12, t2 = 10.0e3 * 1.8e-9, t3 = 10.0e3 * 220.0e-12;
        constexpr double a = t1 + 3.0 * t3, b = 2.0 * t3 * (t1 + t2), c = t1 * t2 * t3;
        // The real root w, and what it leaves: 1 + middle s + second s s. 67 kHz, and 18 kHz with a Q of 1.
        double p = -1.0 / a;
        for (int i = 0; i < 50; ++i) p -= (1.0 + p * (a + p * (b + p * c))) / (a + p * (2.0 * b + 3.0 * p * c));
        const double w = -p, second = c * w, middle = (b - second) * w, v = 1.0 / std::sqrt (second);
        one.set (rate, w / (2.0 * kPi));
        two.lowpass (rate, v / (2.0 * kPi), 1.0 / (middle * v));
        reset();
    }
    void reset() noexcept { one.reset(); two.reset(); }
    double process (double x) noexcept { return two.process (one.low (x)); }
    dsp::OnePole one;
    dsp::Biquad two;
};

// High-pass, emphasis and compressor ahead of a delay line.
struct Entry
{
    void prepare (double rate)
    {
        filter.prepare (rate);
        cut.set (rate, 80.0); lift.set (rate, kEmphasisPole); squeeze.prepare (rate, 0.47e-6);
    }
    void reset() noexcept { filter.reset(); cut.reset(); lift.reset(); squeeze.reset(); }
    double run (double x) noexcept
    {
        x = kPad * cut.high (x);
        return filter.process (squeeze.process (x + (kEmphasisGain - 1.0) * lift.high (x), 12.0));
    }
    ThreePole filter;
    dsp::OnePole cut, lift;
    Compressor squeeze;
};

// Delay line, expander and de-emphasis.
struct WaterLine
{
    void prepare (double rate, uint32_t seed)
    {
        filter.prepare (rate);
        coupling.set (rate, 1.0 / (2.0 * kPi * 340.0e3 * 22.0e-9));
        drop.set (rate, kEmphasisPole / kEmphasisGain); stretch.prepare (rate, 0.47e-6);
        line.prepare ({ 1024, Bucket::ceilingAt (14.0), 0.25e-3 }, rate, seed);
    }
    void reset() noexcept { filter.reset(); coupling.reset(); drop.reset(); stretch.reset(); line.reset(); }
    double run (double x, double clock, double hiss) noexcept
    {
        x = stretch.process (filter.process (coupling.high (line.process (x, clock, hiss))));
        x -= (1.0 - 1.0 / kEmphasisGain) * drop.high (x);
        return x / kPad;
    }
    ThreePole filter;
    dsp::OnePole coupling, drop;
    Expander stretch;
    Bucket line;
};

class StillWaterChorus : public ModEffect
{
public:
    enum Param { sw1, sw2, sw3, sw4, mix, level, input, noise, notes };
    explicit StillWaterChorus (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    struct Setting { double rest, sweep, hz; };                // seconds, seconds to either side, hertz
    static constexpr std::array<Setting, 4> kSettings { Setting { 10.0e-3, 2.0e-3, 0.25 }, Setting { 7.5e-3, 2.5e-3, 0.25 }, Setting { 7.5e-3, 1.5e-3, 0.5 }, Setting { 7.5e-3, 1.5e-3, 0.5 } };
    static constexpr double kOwnPad = 0.316227766;             // 10 dB less of the own side with button 4
    static constexpr double kCross = 0.35, kCrossHz = 600.0;   // share of the other side: shape and sign after the pedal version
    static constexpr double kSwing = 12.0;                     // volts, on 14 V supplies

    void build() override
    {
        over_.enable (factor() > 1);
        for (size_t s = 0; s < 2; ++s) { entry_[s].prepare (rate()); line_[s].prepare (rate(), 0x5DD3u + (uint32_t) s); other_[s].set (rate(), kCrossHz); }
        turn_.prepare (fs());
        for (Lag* g : { &rest_, &sweep_ }) g->seconds (fs(), 0.05);
        for (Lag* g : { &own_, &wetOn_, &single_ }) g->seconds (fs(), 0.004);
    }
    void clear() noexcept override
    {
        over_.reset(); turn_.reset();
        alike_ = kLongAlike;
        for (size_t s = 0; s < 2; ++s) { entry_[s].reset(); line_[s].reset(); other_[s].reset(); }
        rest_.snap (now_.rest); sweep_.snap (now_.sweep);
        own_.snap (pad_); wetOn_.snap (any_ ? 1.0 : 0.0); single_.snap (picked (input) == 0 ? 1.0 : 0.0);
    }
    void dials() noexcept override
    {
        // Several buttons: the widest sweep, the fastest rate, and the shorter rest that three of them have.
        now_ = { 0.0, 0.0, 0.0 }; any_ = false; pad_ = 1.0;
        for (int i = 0; i < 4; ++i)
        {
            if (picked (sw1 + i) == 0) continue;
            const Setting& s = kSettings[(size_t) i];
            now_ = { any_ ? std::min (now_.rest, s.rest) : s.rest, std::max (now_.sweep, s.sweep), std::max (now_.hz, s.hz) };
            any_ = true;
            if (i == 3) pad_ = kOwnPad;
        }
        if (! any_) now_ = kSettings[0];
        turn_.setHz (sweepHz (notes, now_.hz, 0.05, 20.0));
        const Blend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
        const double n = value (noise) / 100.0;
        hiss_ = 100.0 * n * n;
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double rest = rest_.next (now_.rest), u = sweep_.next (now_.sweep) * triangle (turn_.at());
        turn_.advance();
        const double clock[2] { 512.0 / (rest + u), 512.0 / (rest - u) };
        const double on = wetOn_.next (any_ ? 1.0 : 0.0), own = own_.next (pad_), one = single_.next (picked (input) == 0 ? 1.0 : 0.0);
        const double dry = dry_.next(), wet = on * wet_.next(), cross = on * kCross;
        const double both = 0.5 * (l + r);                       // the mono input feeds both sides
        if (one > 0.99999) l = r = both;
        else { l += one * (both - l); r += one * (both - r); }
        // Two equal sides share the way into the lines, a second after they have become equal.
        if (l == r) alike_ = std::min (alike_ + 1, kLongAlike);
        else { if (alike_ >= kLongAlike) entry_[1] = entry_[0]; alike_ = 0; }
        const bool shared = alike_ >= kLongAlike;
        over_.process (l, r, [&] (double& a, double& b) noexcept
        {
            const double inA = entry_[0].run (a), inB = shared ? inA : entry_[1].run (b);
            const double wa = wet * line_[0].run (inA, clock[0], hiss_), wb = wet * line_[1].run (inB, clock[1], hiss_);
            const double fromA = other_[0].high (dry * a + wa), fromB = other_[1].high (dry * b + wb);
            const double outA = own * dry * a + wa - cross * fromB, outB = own * dry * b + wb - cross * fromA;
            a = rail (outA, kSwing); b = rail (outB, kSwing);
        });
        const double level = level_.next() * (1.0 - 0.15 * on);  // about as loud with the lines as without
        l *= level; r *= level;
    }

    StereoOversampler over_;
    static constexpr int kLongAlike = 48000;                   // samples
    std::array<Entry, 2> entry_;
    std::array<WaterLine, 2> line_;
    std::array<dsp::OnePole, 2> other_;
    Phase turn_;
    Lag rest_, sweep_, own_, wetOn_, single_;
    Ramp dry_, wet_, level_;
    Setting now_ = kSettings[0];
    int alike_ = kLongAlike;
    double pad_ = 1.0, hiss_ = 0.0;
    bool any_ = true;
};
} // namespace

void addStillWaterChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.still-water-chorus";
    i.name = "Still Water Chorus";
    i.reference = "Roland SDD-320 Dimension D";
    i.method = Method::behavioural;
    i.note = "Delay, sweep, rate and the 10 dB pad of button 4 follow a published table for the rack unit, as does the high-pass at 80 Hz. The sweeps of that table count to either side. "
             "Emphasis, filters, companding and the crossed, inverted share of the other side lean on the pedal version of the same maker, so this is not a circuit model; the size of that share and the level at the compander are choices. "
             "Combined buttons take the widest sweep and the fastest rate, no button is the direct sound alone. Mix, Level, Noise and Note are additions, and Noise goes far beyond the data sheet on purpose.";
    i.params = {
        onOff ("sw1", "Switch 1", true),
        onOff ("sw2", "Switch 2", false),
        onOff ("sw3", "Switch 3", false),
        onOff ("sw4", "Switch 4", false),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        choice ("input", "Input", { "Mono", "Stereo" }, 0),
        percent ("noise", "Noise", 0.0f),
        note(),
    };
    addBlock<StillWaterChorus> (r, i);
}
} // namespace mr::modulation
