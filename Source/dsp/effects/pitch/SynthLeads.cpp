// Tracked synthesizers with a plain low-pass: they differ in their oscillators.
#include "SynthBlock.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace eightwave
{
enum Param : int
{
    pWave, pFrequency, pQ, pPitch, pMix, pLevel, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.eight-wave";
    i.name = "Eight Wave";
    i.category = "Synth";
    i.reference = "Line 6 M-series Synth O Matic";
    i.method = Method::behavioural;
    i.note = "Eight waves, filter and pitch as in the maker's guide. The waves are computed, not sampled, and do "
             "not claim to be those of the original.";
    i.params = {
        pick ("wave", "Waveform", { "1 Rounded saw", "2 Saw", "3 Square", "4 Pulse 25", "5 Pulse 10", "6 Fifth saws", "7 Wide saws", "8 Saw and sub" }, 1),
        knob ("frequency", "Frequency", Unit::hertz, 80.0f, 10000.0f, 1500.0f, 0.3f),
        knob ("q", "Q", Unit::none, 0.5f, 12.0f, 2.0f, 0.3f),
        knob ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -3.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class EightWave : public SynthBlock
{
public:
    explicit EightWave (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (4.5); }
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); q_.prepare (fs(), 10.0); }
    void resetVoice() noexcept override { a_ = b_ = {}; filter_.reset(); cut_.snap(); q_.snap(); }
    void tune() noexcept override { ratio_ = ratioOf (whole (pPitch)); cut_.set (std::log2 (value (pFrequency))); q_.set (value (pQ)); }
    Sides voice() noexcept override
    {
        const double hz = note_.hertz() * ratio_;
        const int wave = whole (pWave);
        // The second oscillator: a fifth up, a little sharp, or an octave down.
        const double other = wave == 5 ? 1.4983070768766815 : (wave == 6 ? 1.0069556 : 0.5);
        const double p = a_.next (wave == 6 ? hz * 0.9930924 : hz, fs()), q = b_.next (hz * other, fs());
        double y = 0.0;
        switch (wave)
        {
            case 0: y = 1.5 * waves_->rounded (hz, p); break;
            case 1: y = 1.22 * waves_->falling (hz, p); break;
            case 2: y = 0.71 * waves_->pulse (hz, p, 0.5); break;
            case 3: y = 0.82 * waves_->pulse (hz, p, 0.25); break;
            case 4: y = 1.18 * waves_->pulse (hz, p, 0.10); break;
            case 5: case 6: y = 0.87 * (waves_->falling (hz, p) + waves_->falling (hz * other, q)); break;
            default: y = 0.87 * waves_->falling (hz, p) + 0.5 * waves_->pulse (hz * other, q, 0.5); break;
        }
        const double q0 = q_.next();
        filter_.set (fs(), std::exp2 (cut_.next()), q0);
        y = filter_.process (y).low / std::sqrt (std::max (1.0, 0.5 * q0));
        y *= loudness();
        return { y, y };
    }
    Phase a_, b_;
    dsp::Svf filter_;
    Glide cut_, q_;
    double ratio_ = 1.0;
};
} // namespace eightwave

// ---------------------------------------------------------------------------------------
namespace fever
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pDepth, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.fever-saw";
    i.name = "Fever Saw";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Buzz Wave";
    i.method = Method::behavioural;
    i.note = "Saw, square, fast vibrato and eight settings that differ in vibrato speed and pitch are published. "
             "The eight settings themselves are our own.";
    i.params = {
        pick ("wave", "Wave", { "5.5 Hz unison", "7 Hz unison", "9 Hz unison", "12 Hz unison", "5.5 Hz octave down", "7 Hz octave down", "9 Hz octave up", "12 Hz octave split" }, 1),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 5000.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 10.0f, 3000.0f, 150.0f, 0.3f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("depth", "Vibrato", Unit::percent, 0.0f, 100.0f, 50.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

struct Setting { double hertz; int saw, square; };       // vibrato rate, octaves of the two waves
constexpr Setting kSettings[8] { { 5.5, 0, 0 }, { 7, 0, 0 }, { 9, 0, 0 }, { 12, 0, 0 }, { 5.5, -1, -1 }, { 7, -1, -1 }, { 9, 1, 1 }, { 12, 0, -1 } };

class FeverSaw : public SynthBlock
{
public:
    explicit FeverSaw (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (3.0); }
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); over_.setFactor (4); flat_.set (fs(), 15.0); }
    void resetVoice() noexcept override { saw_ = square_ = {}; sway_.reset(); filter_.reset(); over_.reset(); flat_.reset(); cut_.snap(); }
    void tune() noexcept override { cut_.set (std::log2 (value (pFilter))); setRelease (value (pDecay)); }
    Sides voice() noexcept override
    {
        const Setting& s = kSettings[whole (pWave)];
        sway_.advance (s.hertz, fs());
        const double hz = note_.hertz() * std::exp2 (0.05 * share (pDepth) * sway_.sine());  // 60 cents at the end
        const double f = std::ldexp (hz, s.saw), g = std::ldexp (hz, s.square);
        const double p = saw_.next (f, fs()), q = square_.next (g, fs());
        filter_.set (fs(), std::exp2 (cut_.next()), 0.7071);
        // Both waves run into an output stage that is too small for them, more on one side than on
        // the other: that is where the buzz comes from.
        const double both = 0.8 * waves_->falling (f, p) + 0.46 * waves_->pulse (g, q, 0.5);
        const double hot = flat_.high (over_.process (both, [] (double v) noexcept { const double u = 2.4 * v + 0.35; return 0.62 * u / std::sqrt (1.0 + u * u); }));
        const double y = loudness() * filter_.process (hot).low;
        return { y, y };
    }
    Phase saw_, square_;
    Sway sway_;
    dsp::Oversampler over_;
    dsp::OnePole flat_;
    dsp::Svf filter_;
    Glide cut_;
};
} // namespace fever

// ---------------------------------------------------------------------------------------
namespace solo
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pGlide, pVibrato, pVibratoDelay, pVibratoRate, pInstrument,
    numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.solo-synth";
    i.name = "Solo Flight";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Synth Lead";
    i.method = Method::behavioural;
    i.note = "Style (classic monophonic leads), low-pass, decay and eight settings are published. Glide and "
             "vibrato are our additions. The eight settings themselves are our own.";
    i.params = {
        pick ("wave", "Wave", { "Single saw", "Two saws", "Square", "Narrow pulse", "Saw and fifth", "Saw and octave", "Wide pair", "Soft triangle" }, 1),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 4000.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 10.0f, 3000.0f, 300.0f, 0.3f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("glide", "Glide", Unit::milliseconds, 0.0f, 1000.0f, 60.0f, 0.3f),
        knob ("vibrato", "Vibrato", Unit::percent, 0.0f, 100.0f, 35.0f),
        knob ("vibratoDelay", "Vibrato Delay", Unit::milliseconds, 0.0f, 2000.0f, 400.0f, 0.3f),
        knob ("vibratoRate", "Vibrato Rate", Unit::hertz, 2.0f, 9.0f, 5.5f, 1.0f, true),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class SoloFlight : public SynthBlock
{
public:
    explicit SoloFlight (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) {}
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); note_.setLegato (true); filter_.prepare (2.0 * fs()); over_.setFactor (2); flat_.set (fs(), 8.0); }
    void resetVoice() noexcept override { a_ = b_ = {}; sway_.reset(); filter_.reset(); over_.reset(); flat_.reset(); cut_.snap(); even_ = held_ = 0.0; }
    void tune() noexcept override
    {
        cut_.set (std::log2 (value (pFilter)));
        note_.setGlide (value (pGlide));
        setRelease (value (pDecay));
        fall_ = std::exp (-1000.0 / (value (pDecay) * fs()));
    }
    Sides voice() noexcept override
    {
        // The note keeps the level it was picked with until the string has faded.
        if (note_.started()) held_ = std::max (0.6 * note_.strength(), note_.level());
        if (note_.gate()) even_ += 0.005 * (held_ - even_); else even_ *= fall_;
        if (even_ < 1.0e-7) even_ = 0.0;

        // Vibrato: nothing at first, then it grows over a third of a second.
        const double seconds = note_.sinceStart() / fs() - 0.001 * value (pVibratoDelay);
        const double grown = smoothStep (seconds / 0.33);
        if (grown <= 0.0) sway_.reset(); else sway_.advance (value (pVibratoRate), fs());
        const double hz = note_.hertz() * std::exp2 (share (pVibrato) * grown * sway_.sine() / 24.0);

        const int wave = whole (pWave);
        constexpr double low[8]  { 1.0, 0.99798044, 1.0, 1.0, 1.0, 1.0, 0.99424058, 1.0 };       // 7 and 20 cents between
        constexpr double high[8] { 1.0, 1.00202365, 1.0, 1.0, 1.4983070768766815, 2.0, 1.00579278, 1.0 };
        const double f = hz * low[wave], g = hz * high[wave];
        const double p = a_.next (f, fs()), q = b_.next (g, fs());
        double y;
        switch (wave)
        {
            case 0:  y = 1.22 * waves_->falling (f, p); break;
            case 2:  y = 0.71 * waves_->pulse (f, p, 0.5); break;
            case 3:  y = 1.09 * waves_->pulse (f, p, 0.12); break;
            case 7:  y = 1.22 * waves_->triangle (f, p, 0.5); break;
            default: y = 0.87 * (waves_->falling (f, p) + waves_->falling (g, q)); break;
        }
        // Four poles, as the old leads have them: they round the wave and hum a little at the corner.
        filter_.set (std::exp2 (cut_.next()), 0.45, 0.8);
        y = 1.6 * flat_.high (over_.process (y, [this] (double v) { return filter_.process (v); })) * even_ * note_.mute();
        return { y, y };
    }
    Phase a_, b_;
    Sway sway_;
    Ladder filter_;
    dsp::Oversampler over_;
    dsp::OnePole flat_;
    Glide cut_;
    double even_ = 0.0, held_ = 0.0, fall_ = 0.999;
};
} // namespace solo

// ---------------------------------------------------------------------------------------
namespace interval
{
enum Param : int
{
    pInterval1, pInterval2, pWave, pMix, pLevel, pCutoff, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.interval-lead";
    i.name = "Interval Lead";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Synth Harmony";
    i.method = Method::behavioural;
    i.note = "Two waves, two interval controls and the role of Wave are published. Which wave takes which interval "
             "and the low-pass are ours.";
    i.params = {
        pick ("interval1", "Interval 1", { "-1 oct", "-maj 6th", "-min 6th", "-4th", "Unison", "+min 3rd", "+maj 3rd", "+5th", "+1 oct" }, 4),
        pick ("interval2", "Interval 2", { "-1 oct", "-5th", "-4th", "-2nd", "Unison", "+4th", "+5th", "+7th", "+1 oct" }, 6),
        knob ("wave", "Saw Level", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -4.0f),
        knob ("cutoff", "Cutoff", Unit::hertz, 200.0f, 12000.0f, 3500.0f, 0.3f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

constexpr int kFirst[9] { -12, -9, -8, -5, 0, 3, 4, 7, 12 }, kSecond[9] { -12, -7, -5, -2, 0, 5, 7, 10, 12 };

class IntervalLead : public SynthBlock
{
public:
    explicit IntervalLead (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (6.5); }
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); saw_.prepare (fs(), 8.0); slow_ = 1.0 - std::exp (-1.0 / (0.15 * fs())); }
    void resetVoice() noexcept override { a_ = b_ = {}; filter_.reset(); cut_.snap(); saw_.snap(); open_ = 0.0; }
    void tune() noexcept override
    {
        cut_.set (std::log2 (value (pCutoff))); saw_.set (share (pWave));
        first_ = ratioOf (kFirst[whole (pInterval1)]); second_ = ratioOf (kSecond[whole (pInterval2)]);
    }
    Sides voice() noexcept override
    {
        if (note_.started()) open_ = 0.0;
        open_ += slow_ * (1.0 - open_);
        const double f = note_.hertz() * first_, g = note_.hertz() * second_, p = a_.next (f, fs()), q = b_.next (g, fs());
        filter_.set (fs(), std::exp2 (cut_.next() - 1.5 * (1.0 - open_)), 0.9);              // opens by an octave and a half
        const double y = loudness() * filter_.process (0.55 * waves_->pulse (f, p, 0.5) + 0.95 * saw_.next() * waves_->falling (g, q)).low;
        return { y, y };
    }
    Phase a_, b_;
    dsp::Svf filter_;
    Glide cut_, saw_;
    double first_ = 1.0, second_ = 1.0, open_ = 0.0, slow_ = 0.001;
};
} // namespace interval

// ---------------------------------------------------------------------------------------
namespace twinlow
{
enum Param : int
{
    pOct1, pOct2, pMix, pLevel, pCutoff, pDecay, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.twin-low";
    i.name = "Twin Low";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Double Bass";
    i.method = Method::behavioural;
    i.note = "Waves, octaves and separate levels are published; low-pass and decay are ours.";
    i.params = {
        knob ("oct1", "-1 Octave", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("oct2", "-2 Octaves", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -5.0f),
        knob ("cutoff", "Cutoff", Unit::hertz, 60.0f, 6000.0f, 900.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 20.0f, 3000.0f, 600.0f, 0.3f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class TwinLow : public SynthBlock
{
public:
    explicit TwinLow (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (4.5); }
private:
    void prepareVoice() override { for (auto* g : { &cut_, &one_, &two_ }) g->prepare (fs(), 8.0); }
    void resetVoice() noexcept override { a_ = b_ = {}; filter_.reset(); cut_.snap(); one_.snap(); two_.snap(); open_ = 0.0; }
    void tune() noexcept override
    {
        cut_.set (std::log2 (value (pCutoff))); one_.set (share (pOct1)); two_.set (share (pOct2));
        fall_ = std::exp (-1000.0 / (value (pDecay) * fs()));
    }
    Sides voice() noexcept override
    {
        // The low-pass starts at Cutoff and closes by two octaves in the decay time.
        if (note_.started()) open_ = 1.0;
        open_ *= fall_;
        const double f = 0.5 * note_.hertz(), g = 0.25 * note_.hertz(), p = a_.next (f, fs()), q = b_.next (g, fs());
        filter_.set (fs(), std::exp2 (cut_.next() - 2.0 * (1.0 - open_)), 0.7071);
        const double y = loudness() * filter_.process (one_.next() * waves_->pulse (f, p, 0.5) + 1.5 * two_.next() * waves_->falling (g, q)).low;
        return { y, y };
    }
    Phase a_, b_;
    dsp::Svf filter_;
    Glide cut_, one_, two_;
    double open_ = 0.0, fall_ = 0.999;
};
} // namespace twinlow

// ---------------------------------------------------------------------------------------
namespace floorshapes
{
enum Param : int
{
    pWave, pMix, pLevel, pTone, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.floor-shapes";
    i.name = "Floor Shapes";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Seismik Synth";
    i.method = Method::behavioural;
    i.note = "One oscillator, eight shapes, one or two octaves down are published. The shapes are ours.";
    i.params = {
        pick ("wave", "Wave", { "-1 Sine", "-1 Triangle", "-1 Square", "-1 Saw", "-2 Sine", "-2 Triangle", "-2 Square", "-2 Saw" }, 0),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("tone", "Tone", Unit::hertz, 60.0f, 4000.0f, 1200.0f, 0.3f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class FloorShapes : public SynthBlock
{
public:
    explicit FloorShapes (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) {}
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); }
    void resetVoice() noexcept override { a_ = {}; filter_.reset(); cut_.snap(); }
    void tune() noexcept override { cut_.set (std::log2 (value (pTone))); }
    // A floor under the dry sound: the dry sound stays up to the middle of the knob.
    double dryShare (double mix) const noexcept override { return std::min (1.0, 2.0 - 2.0 * mix); }
    Sides voice() noexcept override
    {
        const int wave = whole (pWave);
        const double hz = note_.hertz() * (wave < 4 ? 0.5 : 0.25), p = a_.next (hz, fs());
        double y;
        switch (wave & 3)
        {
            case 0:  y = std::sin (2.0 * kPi * p); break;
            case 1:  y = 1.22 * waves_->triangle (hz, p, 0.5); break;
            case 2:  y = 0.71 * waves_->pulse (hz, p, 0.5); break;
            default: y = 1.5 * waves_->rounded (hz, p); break;
        }
        // The bare sine keeps its purity: nothing to filter.
        filter_.set (fs(), std::exp2 (cut_.next()), 0.7071);
        y = 1.4 * loudness() * filter_.process (y).low;
        return { y, y };
    }
    Phase a_;
    dsp::Svf filter_;
    Glide cut_;
};
} // namespace floorshapes

void addSynthLeads (Registry& r)
{
    addBlock<eightwave::EightWave> (r, eightwave::info());
    addBlock<fever::FeverSaw> (r, fever::info());
    addBlock<solo::SoloFlight> (r, solo::info());
    addBlock<interval::IntervalLead> (r, interval::info());
    addBlock<twinlow::TwinLow> (r, twinlow::info());
    addBlock<floorshapes::FloorShapes> (r, floorshapes::info());
}
} // namespace mr::pitch
