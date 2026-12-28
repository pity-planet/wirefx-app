// Bass drives that keep a second path beside the distortion: a screamer with a clean blend,
// one that treats the lows and the highs separately, and a preamp with a distortion channel.
#include "Desk.h"
#include "InputGate.h"
#include "Net.h"
#include "Voice.h"

#include <atomic>

namespace mr::drive
{
namespace
{
constexpr double kVolts = 4.3629; // full scale, +12 dBu

// --- drive.lagoon ------------------------------------------------------------------
// The clipping stage is a netlist of its own: an op-amp with diodes in its feedback, whose
// bass knee lies at 240 Hz instead of 720.
struct LagoonSide { Net::State state; dsp::Oversampler wet, dry; dsp::OnePole rest; dsp::Biquad bass, treble; Ramp mix, level; };

class Lagoon : public Desk<LagoonSide>
{
    enum { drive, mix, bass, treble, level };
public:
    Lagoon() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.lagoon", "Lagoon Bass Drive", "Ibanez TS9B Bass Tube Screamer",
                        "No drawing of the original was found. The controls and what they do are published, and that it clips like the guitar model but keeps the low end. "
                        "The clipping stage is solved from component values, those of the guitar model with a knee at 240 instead of 720 Hz; the low-pass at 1.6 kHz behind it, the shelves at 120 Hz and 2.2 kHz and their 12 dB are ours.",
                        { dial ("drive", "Drive", 0, 10, 5), dial ("mix", "Mix", 0, 10, 5), dial ("bass", "Bass", 0, 10, 5), dial ("treble", "Treble", 0, 10, 5), dial ("level", "Level", 0, 10, 5) });
    }
    bool solved() const noexcept { return ok_; }

private:
    void setUp() override
    {
        ok_ = net_.compile (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in p 1u;  R R1 p vb 100k;
U IC1 p m x JRC4558 8 1.5;  R R4 m g 4.7k;  C C3 g 0 141n;  R R5 m f 51k;  P DRIVE f x x 500k A;  C C4 m x 51p;
D D1 m x 1S1588;  D D2 x m 1S1588;  R R7 x q 1k;  C C5 q 0 100n;  C C6 q out 1u;  R R8 out 0 47k;  OUT out;
)", {});
        if (! ok_) return;
        pot_ = net_.pot ("DRIVE");
        net_.setPot (pot_, value (drive) / 10.0);
        turned_ = value (drive);
        both ([this] (LagoonSide& s) { ok_ = net_.prepare (4.0 * rate(), s.state) && ok_; s.wet.setFactor (4); s.dry.setFactor (4); s.rest.set (rate(), 5.0); });
    }
    void tune (bool now) noexcept override
    {
        if (ok_ && std::abs (value (drive) - turned_) > 1.0e-6) { turned_ = value (drive); net_.setPot (pot_, turned_ / 10.0); }
        both ([&] (LagoonSide& s)
        {
            s.bass.lowShelf (rate(), 120.0, 0.7071, 2.4 * (value (bass) - 5.0)); s.treble.highShelf (rate(), 2200.0, 0.7071, 2.4 * (value (treble) - 5.0));
            s.mix.to (value (mix) / 10.0, kInterval, now); s.level.to (levelGain (value (level), 5.0), kInterval, now);
        });
    }
    void clear (LagoonSide& s) noexcept override { if (ok_) net_.settle (s.state); s.wet.reset(); s.dry.reset(); s.rest.reset(); s.bass.reset(); s.treble.reset(); }
    double run (LagoonSide& s, double x) noexcept override
    {
        if (! ok_) return x;
        double y = s.wet.process (kVolts * x, [&] (double v) { return net_.process (s.state, v); }) / kVolts;
        y = s.treble.process (s.bass.process (s.rest.high (y)));
        const double dry = s.dry.process (x, [] (double v) { return v; });
        return s.level.next() * (dry + s.mix.next() * (y - dry));
    }
    Net net_;
    int pot_ = -1;
    double turned_ = -1.0;
    bool ok_ = false;
};

// Delays a low band by what the way through an oversampler takes.
class LowDelay
{
public:
    void prepare (int factor)
    {
        dsp::Oversampler o; o.setFactor (factor);
        double sum = 0.0, moment = 0.0;
        for (int n = 0; n < 4096; ++n) { const double y = o.process (n == 0 ? 1.0 : 0.0, [] (double v) { return v; }); sum += y; moment += n * y; }
        delay_ = moment / sum;
        line_.prepare ((int) delay_ + 4);
    }
    void reset() noexcept { line_.reset(); }
    double process (double x) noexcept { line_.push (x); return line_.readLinear (delay_); }
private:
    dsp::DelayLine line_;
    double delay_ = 0.0;
};

// --- drive.strata ------------------------------------------------------------------
struct StrataSide
{
    dsp::Biquad low, high, post[2], mids;
    Quadrature sense; double loud = 0.0;
    LowDelay wait;
    dsp::Oversampler over;
    Curve::Memory curve;
    Ramp gain, squeeze, lowLevel, highLevel;
};

class Strata : public Desk<StrataSide>
{
    enum { highDrive, highPass, highLevel, lowLevel, lowPass, lowComp, mids };
public:
    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }
    Strata() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.strata", "Strata Bass Distortion", "Darkglass Microtubes X",
                        "Published and followed: the two filters with their ranges, which may overlap or leave a gap, the compressor whose threshold and make-up move together, and Mids with 12 dB at 500 Hz behind the sum. "
                        "Slopes of 12 dB per octave, 15 to 50 dB of drive into a hard curve, the steep loss above 6 kHz and the compressor's 4:1 are ours. 5 is unity for both levels.",
                        { dial ("high-drive", "High Drive", 0, 10, 5), sweep ("high-pass", "High Pass", 100, 1000, 500), dial ("high-level", "High Level", 0, 10, 5),
                          dial ("low-level", "Low Level", 0, 10, 5), sweep ("low-pass", "Low Pass", 50, 500, 250), dial ("low-comp", "Low Comp", 0, 10, 5),
                          dial ("mids", "Mids", -12, 12, 0, mr::Unit::decibel) });
    }

private:
    static constexpr double kCeiling = 0.14;
    void setUp() override
    {
        curve_.set ([] (double x) { return shapes::hard (x, 0.2); }, 1.25);
        rise_ = 1.0 - std::exp (-1.0 / (0.008 * rate())); fall_ = 1.0 - std::exp (-1.0 / (0.120 * rate()));
        both ([this] (StrataSide& s)
        {
            s.over.setFactor (8); s.wait.prepare (8); s.sense.prepare (rate());
            s.post[0].lowpass (rate(), 6000.0, 0.5412); s.post[1].lowpass (rate(), 6000.0, 1.3066);
        });
    }
    void tune (bool now) noexcept override
    {
        const double threshold = -10.0 - 3.0 * value (lowComp), gain = dsp::dbToGain (15.0 + 3.5 * value (highDrive)) / kCeiling;
        const StrataSide* first = nullptr;
        both ([&] (StrataSide& s)
        {
            if (first == nullptr) first = &s;
            if (now) s.loud = 0.0;
            if (&s == first) shown_.store ((float) -compressed (dsp::gainToDb (s.loud) - 3.01, threshold, 4.0, 6.0), std::memory_order_relaxed);
            s.low.lowpass (rate(), value (lowPass), 0.7071); s.high.highpass (rate(), value (highPass), 0.7071); s.mids.peak (rate(), 500.0, 0.7, value (mids));
            s.gain.to (gain, kInterval, now);
            s.squeeze.to (dsp::dbToGain (compressed (dsp::gainToDb (s.loud) - 3.01, threshold, 4.0, 6.0) - compressed (-18.0, threshold, 4.0, 6.0)), kInterval, now);
            s.lowLevel.to (levelGain (value (lowLevel), 5.0), kInterval, now); s.highLevel.to (kCeiling * levelGain (value (highLevel), 5.0), kInterval, now);
        });
    }
    void clear (StrataSide& s) noexcept override
    {
        for (auto* f : { &s.low, &s.high, &s.post[0], &s.post[1], &s.mids }) f->reset();
        s.sense.reset(); s.loud = 0.0; s.wait.reset(); s.over.reset(); s.curve = curve_.rest();
    }
    double run (StrataSide& s, double x) noexcept override
    {
        const double low = s.low.process (x), now = s.sense.process (low), gain = s.gain.next();
        s.loud += (now > s.loud ? rise_ : fall_) * (now - s.loud);
        const double high = s.over.process (s.high.process (x), [&] (double v) { return curve_.process (s.curve, gain * v); });
        const double sum = s.wait.process (s.squeeze.next() * s.lowLevel.next() * low) + s.highLevel.next() * s.post[1].process (s.post[0].process (high));
        return s.mids.process (sum);
    }
    Curve curve_;
    double rise_ = 0.01, fall_ = 0.001;
    std::atomic<float> shown_ { 0.0f };
};

// --- drive.harbor ------------------------------------------------------------------
struct HarborSide
{
    dsp::Oversampler wet, dry;
    dsp::Biquad colorLow, colorMid, colorHigh, high, post, bass, mid, treble;
    Curve::Memory curve;
    InputGate gate;
    Ramp gain, clean, dirt, level;
};

class Harbor : public Desk<HarborSide>
{
    enum { gain, blend, bass, mid, treble, level, distortion, color, gate, trigger };
public:
    Harbor() : Desk (describe()) {}
    static EffectInfo describe()
    {
        const auto db = mr::Unit::decibel;
        return behaves ("drive.harbor", "Harbor Bass Drive", "MXR M80 Bass D.I.+",
                        "Published and followed: Bass 18 dB at 60 Hz, Mid 10 dB at 850 Hz and Treble 12 dB at 4 kHz, a preset EQ for the clean channel (Color), a Blend that always leaves some of it, a gate on the distortion with a range of 28 dB, 40 dB of level. "
                        "No trace of the board was found: the shape of Color, the high-pass at 150 Hz, 20 to 55 dB of gain into a hard clipper and the loss above 5 kHz are ours.",
                        { dial ("gain", "Gain", 0, 10, 5), dial ("blend", "Blend", 0, 10, 5), dial ("bass", "Bass", -18, 18, 0, db), dial ("mid", "Mid", -10, 10, 0, db), dial ("treble", "Treble", -12, 12, 0, db),
                          dial ("level", "Level", 0, 10, 6), toggle ("distortion", "Distortion", true), toggle ("color", "Color", true), toggle ("gate", "Gate", false), dial ("trigger", "Trigger", 0, 10, 2) });
    }

private:
    static constexpr double kCeiling = 0.17;
    void setUp() override
    {
        curve_.set ([] (double x) { return shapes::hard (x, 0.15); }, 1.2);
        both ([this] (HarborSide& s) { s.wet.setFactor (8); s.dry.setFactor (8); s.high.highpass (rate(), 150.0, 0.7071); s.post.lowpass (rate(), 5000.0, 0.7071); s.gate.prepare (rate()); });
    }
    void tune (bool now) noexcept override
    {
        const double on = value (distortion), mixed = on * value (blend) / 10.0, colour = value (color);
        threshold_ = value (gate) > 0.5 ? -54.0 + 2.8 * value (trigger) : InputGate::kOff;
        // An audio pot: most of the gain comes late.
        const double push = dsp::dbToGain (20.0 + 35.0 * std::pow (value (gain) / 10.0, 0.8)) / kCeiling, out = dsp::dbToGain (-24.0 + 4.0 * value (level)) * std::min (1.0, value (level) / 0.2);
        both ([&] (HarborSide& s)
        {
            s.colorLow.peak (rate(), 80.0, 0.7, 4.0 * colour); s.colorMid.peak (rate(), 500.0, 0.6, -6.0 * colour); s.colorHigh.peak (rate(), 3000.0, 0.7, 4.0 * colour);
            s.bass.peak (rate(), 60.0, 0.7, value (bass)); s.mid.peak (rate(), 850.0, 0.8, value (mid)); s.treble.peak (rate(), 4000.0, 0.7, value (treble));
            s.gain.to (push, kInterval, now); s.clean.to (1.0 - 0.85 * mixed, kInterval, now); s.dirt.to (kCeiling * mixed, kInterval, now); s.level.to (out, kInterval, now);
        });
    }
    void clear (HarborSide& s) noexcept override
    {
        s.wet.reset(); s.dry.reset(); s.curve = curve_.rest(); s.gate.reset();
        for (auto* f : { &s.colorLow, &s.colorMid, &s.colorHigh, &s.high, &s.post, &s.bass, &s.mid, &s.treble }) f->reset();
    }
    double run (HarborSide& s, double x) noexcept override
    {
        const double opened = s.gate.process (x, threshold_, false), push = s.gain.next();
        double y = s.clean.next() * s.dry.process (s.colorHigh.process (s.colorMid.process (s.colorLow.process (x))), [] (double v) { return v; });
        const double dirt = s.wet.process (s.high.process (x), [&] (double v) { return curve_.process (s.curve, push * v); });
        y += s.dirt.next() * opened * s.post.process (dirt);
        return s.level.next() * s.treble.process (s.mid.process (s.bass.process (y)));
    }
    Curve curve_;
    double threshold_ = InputGate::kOff;
};
} // namespace

void addLagoonDrive (Registry& r)      { enter<Lagoon> (r); }
void addStrataDistortion (Registry& r) { enter<Strata> (r); }
void addHarborDrive (Registry& r)      { enter<Harbor> (r); }
} // namespace mr::drive
