// Fuzzes that make a new wave from the played one: a gated sawtooth, a sawtooth that
// keeps the dynamics, an oscillator that chases the picking, and octaves below.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
// --- gated sawtooth against high-gain fuzz ------------------------------------------------------
class ForkVoice
{
public:
    enum Role { duality, filter, level, gate };
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.1;

    void prepare (double rate, double fs) noexcept
    {
        fs_ = fs; rate_ = rate;
        finder_.prepare (rate);
        peak_.prepare (rate); peak_.set (0.05, 25.0);
        open_ = 1.0 - std::exp (-1.0 / (0.0005 * rate));
        dry_.set (rate, 40.0);
    }
    void reset() noexcept
    {
        finder_.reset(); peak_.reset(); rounder_.reset(); limit_.reset(); low_.reset(); dry_.reset();
        saw_ = 0.0; slope_ = 0.0; door_ = 0.0; passing_ = false;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case duality: a_ = std::cos (0.05 * dsp::kPi * value); b_ = std::sin (0.05 * dsp::kPi * value); break;
            case filter:  low_.lowpass (fs_, between (300.0, 12000.0, value / 10.0), 0.707); break;
            case level:   level_ = dsp::dbToGain (value); break;
            case gate:    threshold_ = dsp::dbToGain (value); break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        // Path A: a ramp that starts again with every period of the string and always has
        // the same height. It needs one period to know how steep it has to be.
        const double loud = peak_.process (std::abs (x));
        const bool open = passing_ ? loud > 0.5 * threshold_ : loud > threshold_;
        if (open != passing_) passing_ = open;
        door_ += open_ * ((passing_ ? 1.0 : 0.0) - door_);
        double jump = 0.0, since = 0.0;
        const double before = saw_;
        saw_ = std::max (saw_ + slope_, -1.0);
        if (finder_.process (x))
        {
            since = finder_.since();
            slope_ = -2.0 / std::clamp (finder_.period(), rate_ / 2500.0, rate_ / 25.0);
            const double at = std::max (before + slope_ * (1.0 - since), -1.0);
            jump = 1.0 - at;
            saw_ = 1.0 + slope_ * since;
        }
        const double saw = rounder_ (saw_, jump, since) * (passing_ || door_ > 1.0e-5 ? door_ : 0.0);
        // Path B: even limiter behind 50 dB.
        const double fuzz = limit_ (316.0 * dry_.high (x));
        return a_ * kSaw * saw + b_ * kFuzz * fuzz;
    }
    double after (double y) noexcept { return level_ * low_.process (y); }

private:
    static constexpr double kSaw = 0.23, kFuzz = 0.132; // the same loudness
    double fs_ = 48000.0, rate_ = 48000.0, a_ = 1.0, b_ = 0.0, level_ = 1.0, threshold_ = 0.0025, open_ = 1.0, door_ = 0.0, saw_ = 0.0, slope_ = 0.0;
    bool passing_ = false;
    PeriodFinder finder_;
    dsp::Envelope peak_;
    JumpRounder rounder_;
    SoftLimit limit_;
    dsp::Biquad low_;
    dsp::OnePole dry_;
};

// --- sawtooth that keeps the dynamics ---------------------------------------------------------------
class KelpVoice
{
public:
    enum Role { gain, bass, mid, high, level, blend, harmonics, lowPath };
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.2;

    void prepare (double rate, double fs) noexcept
    {
        fs_ = fs;
        quarter_.prepare (rate); deep_.set (rate, 160.0); block_.set (rate, 40.0); out_.set (fs, 15.0);
        presence_.peak (rate, 900.0, 0.7, 6.0);
        clean_.lowpass (fs, 200.0, 0.707);
        fade_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); fadeFast_ = 1.0 - std::exp (-1.0 / (0.004 * rate));
    }
    void reset() noexcept
    {
        quarter_.reset(); deep_.reset(); block_.reset(); out_.reset(); presence_.reset(); clean_.reset(); rounder_.reset();
        for (auto* f : { &shelf_, &peak_, &top_ }) f->reset();
        before_ = 0.0; full_ = harmonics_ ? 1.0 : 0.0; lowOnly_ = lowPath_ ? 1.0 : 0.0; dry_ = 0.0;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case gain:      gain_ = 8.0 * dsp::dbToGain (5.0 * value); break;
            case bass:      shelf_.lowShelf (fs_, 90.0, 0.707, 2.4 * (value - 5.0)); break;
            case mid:       peak_.peak (fs_, 600.0, 0.8, 2.4 * (value - 5.0)); break;
            case high:      top_.lowpass (fs_, between (800.0, 12000.0, value / 10.0), 0.707); break;
            case level:     level_ = kLevel * circuit::taperFraction (Taper::audio, fraction (value)) / 0.105; break;
            case blend:     wet_ = std::sin (0.05 * dsp::kPi * value); clear_ = value >= 10.0 ? 0.0 : std::cos (0.05 * dsp::kPi * value); break;
            case harmonics: harmonics_ = value < 0.5; break;
            case lowPath:   lowPath_ = value > 0.5; break;
        }
    }
    double before (double x) noexcept { dry_ = x; return x; }
    double tick (double x) noexcept
    {
        // The angle of the turning pair (signal, signal a quarter later) runs evenly
        // through the cycle: in half turns it is a sawtooth, whatever the level. The length
        // of the pair is the level, without the ripple of a rectifier.
        full_ += fadeFast_ * ((harmonics_ ? 1.0 : 0.0) - full_);
        const double base = deep_.low (x), in = full_ * x + (1.0 - full_) * 2.2 * base;
        double p, q; quarter_.process (in, p, q);
        double size = std::sqrt (p * p + q * q);
        if (size < 1.0e-15) size = p = q = 0.0; // the resampler never goes quite silent
        const double drive = gain_ * size;
        // Gain decides from which level on the sine gives way to the sawtooth.
        const double part = drive * drive / (1.0 + drive * drive);
        const double wave = part * halfTurns (q, p) + (1.0 - part) * 0.64 * q / (size + 1.0e-12);
        // It wraps where the pair crosses the far side of the circle.
        double jump = 0.0, since = 0.0;
        if (p < 0.0 && q * before_ < 0.0) { jump = q < 0.0 ? -2.0 * part : 2.0 * part; since = q / (q - before_); }
        before_ = q;
        const double saw = rounder_ (wave, jump, since) * size;
        // Full: the signal times itself. One note gives its octave, two notes their sum and
        // their difference.
        const double product = block_.high (size > 0.0 ? p * p / size : 0.0);
        const double bright = presence_.process (saw + 1.7 * product);
        return saw + full_ * (0.8 * bright - saw);
    }
    double after (double y) noexcept
    {
        lowOnly_ += fade_ * ((lowPath_ ? 1.0 : 0.0) - lowOnly_);
        const double low = clean_.process (dry_), clear = dry_ + lowOnly_ * (low - dry_);
        return wet_ * level_ * top_.process (peak_.process (shelf_.process (out_.high (y)))) + clear_ * clear;
    }

private:
    static constexpr double kLevel = 0.62;
    double fs_ = 48000.0, gain_ = 1.0, level_ = 1.0, wet_ = 1.0, clear_ = 0.0, fade_ = 1.0, fadeFast_ = 1.0, full_ = 1.0, lowOnly_ = 0.0, dry_ = 0.0, before_ = 0.0;
    bool harmonics_ = true, lowPath_ = false;
    QuarterCycle quarter_;
    JumpRounder rounder_;
    dsp::OnePole deep_, block_, out_;
    dsp::Biquad presence_, clean_, shelf_, peak_, top_;
};

// --- square fuzz and an oscillator that chases the picking --------------------------------------------
class SirenVoice
{
public:
    enum Role { gain, oscLevel, minFreq, maxFreq, sense, level, tone, oscTone, shape, clipping, sustain };
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 3.0;

    void prepare (double rate, double fs) noexcept
    {
        rate_ = rate; fs_ = fs;
        pick_.prepare (rate); pick_.set (3.0, 90.0);
        hold_.prepare (rate);
        in_.set (rate, 40.0); out_.set (fs, 15.0); creep_ = 1.0 - std::exp (-1.0 / (0.004 * rate));
    }
    void reset() noexcept
    {
        pick_.reset(); hold_.reset(); in_.reset(); out_.reset(); limit_.reset(); fuzzLow_.reset(); oscLow_.reset(); rounder_.reset();
        phase_ = 0.0; lean_ = uneven_ ? kLean : 0.0; speed_ = 0.0; osc_ = 0.0;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case gain:     gain_ = dsp::dbToGain (20.0 + 4.0 * value); break;
            case oscLevel: mix_ = 1.6 * circuit::taperFraction (Taper::audio, fraction (value)); break;
            case minFreq:  low_ = std::max (value, 1.0); span_ = std::log (high_ / low_); break;
            case maxFreq:  high_ = std::max (value, 1.0); span_ = std::log (high_ / low_); break;
            case sense:    reach_ = dsp::dbToGain (-6.0 + 3.6 * value); break; // full speed at +6 to -30 dBFS
            case level:    level_ = kLevel * circuit::taperFraction (Taper::audio, fraction (value)) / 0.12; break;
            case tone:     fuzzLow_.lowpass (rate_, between (500.0, 10000.0, value / 10.0), 0.707); break;
            case oscTone:  oscLow_.lowpass (rate_, between (500.0, 10000.0, value / 10.0), 0.707); break;
            case shape:    round_ = 1.0 - fraction (value); break;
            case clipping: uneven_ = value > 0.5; break;
            case sustain:  hold_.set (0.3, between (50.0, 3000.0, value / 10.0) / 3.0); break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        const double a = std::abs (x), pick = pick_.process (a), held = hold_.process (a);
        // One gain cell for both: open while the string is louder than -40 dBFS, then it
        // closes in proportion to what the string and the Sustain control leave.
        const double cell = held * held < kOpen * kOpen ? held / kOpen : 1.0;

        lean_ += creep_ * ((uneven_ ? kLean : 0.0) - lean_);
        const double driven = gain_ * in_.high (x);
        const double fuzz = fuzzLow_.process (limit_ (driven + lean_ * gain_ * pick));

        // Frequency on a musical scale between the two limits.
        const double part = std::min (1.0, pick * reach_);
        speed_ = low_ * std::exp (span_ * part) / rate_;
        phase_ += speed_;
        double jump = 0.0, since = 0.0;
        const double flat = 1.0 - round_;
        if (phase_ >= 1.0) { phase_ -= 1.0; jump = 2.0 * flat; since = phase_ / speed_; osc_ = 1.0; }
        else if (phase_ >= 0.5 && osc_ > 0.0) { jump = -2.0 * flat; since = (phase_ - 0.5) / speed_; osc_ = -1.0; }
        if (osc_ == 0.0) osc_ = 1.0;
        const double triangle = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_;
        const double wave = oscLow_.process (rounder_ (flat * osc_ + round_ * triangle, jump, std::min (since, 1.0)));

        return cell * (fuzz + mix_ * wave);
    }
    double after (double y) noexcept { return level_ * out_.high (y); }

    double speed() const noexcept { return speed_ * rate_; }

private:
    static constexpr double kOpen = 0.01, kLean = 0.35, kLevel = 0.12;
    double rate_ = 48000.0, fs_ = 48000.0, gain_ = 100.0, mix_ = 0.2, low_ = 80.0, high_ = 800.0, span_ = 2.3, reach_ = 1.0, level_ = 1.0, round_ = 0.0, creep_ = 1.0;
    double phase_ = 0.0, lean_ = 0.0, speed_ = 0.0, osc_ = 0.0;
    bool uneven_ = false;
    dsp::Envelope pick_, hold_;
    dsp::OnePole in_, out_;
    SoftLimit limit_;
    dsp::Biquad fuzzLow_, oscLow_;
    JumpRounder rounder_;
};

// --- one and two octaves down -----------------------------------------------------------------------------
class FjordVoice
{
public:
    enum Role { drive, sub, bass, treble, level, split, fundamental };
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.3;

    void prepare (double rate, double fs) noexcept
    {
        fs_ = fs;
        finder_.prepare (rate); follow_.prepare (rate); follow_.set (4.0, 60.0); in_.set (rate, 25.0); out_.set (fs, 12.0);
        smooth_.set (rate, 40.0);
    }
    void reset() noexcept
    {
        finder_.reset(); follow_.reset(); in_.reset(); out_.reset(); smooth_.reset(); limit_.reset(); low_.reset(); high_.reset();
        for (auto& r : rounder_) r.reset();
        half_ = quarter_ = -1.0;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case drive:       gain_ = dsp::dbToGain (5.0 * value); break;
            case sub:         sub_ = value / 5.0; break;
            case bass:        low_.lowShelf (fs_, 120.0, 0.707, value); break;
            case treble:      high_.highShelf (fs_, 2500.0, 0.707, value); break;
            case level:       level_ = kLevel * circuit::taperFraction (Taper::audio, fraction (value)) / 0.15; break;
            case split:       one_ = std::cos (0.05 * dsp::kPi * value); two_ = std::sin (0.05 * dsp::kPi * value); if (value >= 10.0) one_ = 0.0; break;
            case fundamental: own_ = value / 7.0; break;
        }
    }
    double before (double x) const noexcept { return x; }
    double tick (double x) noexcept
    {
        // The new tones get the level of the string from here.
        const double string = in_.high (x), size = smooth_.low (follow_.process (std::abs (string)));
        double jumpHalf = 0.0, jumpQuarter = 0.0, since = 0.0;
        if (finder_.process (string))
        {
            // Two flip-flops: the first changes with every period of the string, the second
            // whenever the first goes up.
            since = finder_.since();
            half_ = -half_; jumpHalf = 2.0 * half_;
            if (half_ > 0.0) { quarter_ = -quarter_; jumpQuarter = 2.0 * quarter_; }
        }
        const double below = one_ * rounder_[0] (half_, jumpHalf, since) + two_ * rounder_[1] (quarter_, jumpQuarter, since);
        const double fuzz = limit_ (gain_ * string / (size + 1.0e-4));
        return size * (own_ * fuzz + sub_ * below);
    }
    double after (double y) noexcept { return level_ * high_.process (low_.process (out_.high (y))); }

private:
    static constexpr double kLevel = 0.62;
    double fs_ = 48000.0, gain_ = 30.0, sub_ = 1.0, level_ = 1.0, one_ = 0.7, two_ = 0.7, own_ = 1.0, half_ = -1.0, quarter_ = -1.0;
    PeriodFinder finder_;
    dsp::Envelope follow_;
    dsp::OnePole in_, out_, smooth_;
    SoftLimit limit_;
    dsp::Biquad low_, high_;
    std::array<JumpRounder, 2> rounder_;
};

Knob hertz (int role, const char* id, const char* name, float lo, float hi, float def) { return knob (role, id, name, Unit::hertz, lo, hi, def, 0.35f); }
} // namespace

void addFork (Registry& r)
{
    using V = ForkVoice;
    addPedal<V> (r, Method::behavioural, "fuzz.fork", "Fork Bass Fuzz", "Darkglass Duality Dual Fuzz Engine",
        "Follows the published controls: gated sawtooth on one side of Duality, high-gain fuzz on the other, low-pass, level "
        "and clean blend. No circuit is public; the gate threshold and the range of the filter are ours, Gate is an addition.",
        { dial (V::duality, "duality", "Duality", 0.0f), dial (V::filter, "filter", "Filter", 5.0f), inDb (V::level, "level", "Level", -12.0f, 12.0f, 0.0f),
          percent (kBlend, "blend", "Blend", 100.0f), inDb (V::gate, "gate", "Gate", -70.0f, -30.0f, -52.0f) });
}
void addKelp (Registry& r)
{
    using V = KelpVoice;
    addPedal<V> (r, Method::behavioural, "fuzz.kelp", "Kelp Bass Fuzz", "3Leaf Audio Doom 2",
        "Follows the published controls and descriptions: a sawtooth that keeps the dynamics of the note, two harmonic "
        "modes, and a clean path that can be low-passed. No circuit is public; the way the wave is made and all "
        "frequencies are ours.",
        { dial (V::gain, "gain", "Gain", 5.0f), dial (V::bass, "bass", "Bass", 5.0f), dial (V::mid, "mid", "Mid", 5.0f), dial (V::high, "high", "High", 5.0f),
          dial (V::level, "level", "Level", 3.5f), dial (V::blend, "blend", "Blend", 10.0f), choice (V::harmonics, "harmonics", "Harmonics", { "Full", "Deep" }),
          choice (V::lowPath, "lowPath", "Clean Path", { "Full range", "Low-pass 200 Hz" }) });
}
void addSiren (Registry& r)
{
    using V = SirenVoice;
    addPedal<V> (r, Method::behavioural, "fuzz.siren", "Siren Fuzz Oscillator", "Subdecay Harmonic Antagonizer",
        "Follows the published controls and descriptions: square fuzz, an oscillator driven by the picking strength, and one "
        "gain cell that fades both. No circuit is public; frequency ranges and times are ours.",
        { dial (V::gain, "gain", "Gain", 6.0f), dial (V::oscLevel, "oscLevel", "Osc Level", 4.0f), hertz (V::minFreq, "minFreq", "Min Freq", 20.0f, 2000.0f, 80.0f),
          hertz (V::maxFreq, "maxFreq", "Max Freq", 20.0f, 5000.0f, 800.0f), dial (V::sense, "sense", "Sensitivity", 5.0f), dial (V::level, "level", "Level", 4.0f),
          dial (V::tone, "tone", "Tone", 6.0f), dial (V::oscTone, "oscTone", "Osc Tone", 6.0f), dial (V::shape, "shape", "Wave Shape", 10.0f),
          choice (V::clipping, "clipping", "Clipping", { "Symmetric", "Uneven" }), dial (V::sustain, "sustain", "Sustain", 6.0f) });
}
void addFjord (Registry& r)
{
    using V = FjordVoice;
    addPedal<V> (r, Method::behavioural, "fuzz.fjord", "Fjord Sub Fuzz", "PAiA 5760 Roctave Divider, by way of the Line 6 Sub Octave Fuzz",
        "Follows the published architecture: comparator, two flip-flops, new tones with the level of the note, one mix. The "
        "component values were not found, so filters, times and the fuzz of the direct part are ours. Octave Mix stands for "
        "the two separate level controls of the hardware.",
        { dial (V::drive, "drive", "Drive", 6.0f), dial (V::sub, "sub", "Sub", 5.0f), inDb (V::bass, "bass", "Bass", -12.0f, 12.0f, 0.0f),
          inDb (V::treble, "treble", "Treble", -12.0f, 12.0f, 0.0f), dial (V::level, "level", "Output", 5.0f), dial (V::split, "split", "Octave Mix", 5.0f),
          dial (V::fundamental, "fundamental", "Fundamental", 7.0f) });
}
} // namespace mr::fuzz
