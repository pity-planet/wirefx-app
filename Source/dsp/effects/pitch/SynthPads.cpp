// Two string pads: pulse waves that breathe, and a string machine with its ensemble.
#include "SynthBlock.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace pulsestrings
{
enum Param : int
{
    pFrequency, pAttack, pSpeed, pPitch, pMix, pChorus, pLevel, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.pulse-strings";
    i.name = "Pulse Strings";
    i.category = "Synth";
    i.reference = "Roland GR-700 (as in the Line 6 M-series Synth String)";
    i.method = Method::behavioural;
    i.note = "Follows the published description of one factory tone of a six-voice guitar synthesizer. Only this "
             "one voice is imitated, for single notes. The default attack is shorter than a true pad so that short "
             "notes are heard.";
    i.params = {
        knob ("frequency", "Tone", Unit::hertz, 200.0f, 10000.0f, 2500.0f, 0.3f),
        knob ("attack", "Attack", Unit::milliseconds, 5.0f, 3000.0f, 120.0f, 0.3f),
        knob ("speed", "Speed", Unit::hertz, 0.1f, 8.0f, 0.69f, 0.3f, true),
        knob ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("chorus", "Chorus", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -8.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class PulseStrings : public SynthBlock
{
public:
    explicit PulseStrings (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (8.0); }
private:
    void prepareVoice() override
    {
        cut_.prepare (fs(), 10.0); chorus_.prepare (fs(), 20.0);
        line_.prepare ((int) (0.02 * fs()));
        setRelease (250.0); ebb_ = std::exp (-1.0 / (0.6 * fs()));   // the climb is not forgotten between two notes
        note_.setLegato (true);
    }
    void resetVoice() noexcept override { a_ = b_ = {}; width_.reset(); turn_.reset(); filter_.reset(); line_.reset(); cut_.snap(); chorus_.snap(); swell_ = 0.0; }
    void tune() noexcept override
    {
        cut_.set (std::log2 (value (pFrequency))); chorus_.set (share (pChorus)); ratio_ = ratioOf (whole (pPitch));
        slope_ = 1.0 - std::exp (-1000.0 / (value (pAttack) * fs()));
    }
    Sides voice() noexcept override
    {
        // The level climbs with one time constant: 63 % after the attack time. A new note
        // on a sounding one goes on from where the level is.
        if (note_.gate()) swell_ += slope_ * (1.0 - swell_); else swell_ *= ebb_;
        width_.advance (value (pSpeed), fs());
        const double s = 0.38 * width_.sine(), hz = note_.hertz() * ratio_;
        const double f = hz * 0.99826868, g = hz * 1.00173433;                   // 6 cents apart, the note in the middle
        const double p = a_.next (f, fs()), q = b_.next (g, fs());
        filter_.set (fs(), std::exp2 (cut_.next()), 0.7071);
        // Both edges move, so the middle of the pulse stays and the two never cancel.
        const double wide = 0.5 + s, slim = 0.5 - s;
        const double y = 0.62 * loudness() * swell_ * filter_.process (waves_->pulse (f, p + 0.5 * wide, wide) + waves_->pulse (g, q + 0.5 * slim, slim)).low;

        // Chorus: one line, two taps that move against each other.
        line_.push (y);
        turn_.advance (0.55, fs());
        const double c = chorus_.next(), m = 0.0018 * fs() * turn_.triangle();
        const double centre = 0.007 * fs(), l = line_.read (centre + m), r = line_.read (centre - m);
        const double dry = 1.0 - 0.3 * c;
        return { dry * y + 0.6 * c * l, dry * y + 0.6 * c * r };
    }
    Phase a_, b_;
    Sway width_, turn_;
    dsp::Svf filter_;
    dsp::DelayLine line_;
    Glide cut_, chorus_;
    double ratio_ = 1.0, swell_ = 0.0, slope_ = 0.001, ebb_ = 0.999;
};
} // namespace pulsestrings

// ---------------------------------------------------------------------------------------
namespace haze
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pTouch, pRelease, pSlowRate, pFastRate, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.ensemble-haze";
    i.name = "Ensemble Haze";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack Synth String / HX String Theory";
    i.method = Method::behavioural;
    i.note = "Style, touch response, low-pass and the attack range are published. The ensemble rates are general "
             "practice for string machines, not measurements of an instrument. The eight settings themselves are "
             "our own.";
    i.params = {
        pick ("wave", "Wave", { "Cello", "Viola", "Violin", "Viola and violin", "Full", "Full, slow", "Full, wide", "Dry section" }, 4),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 2500.0f, 0.3f),
        knob ("decay", "Attack", Unit::milliseconds, 10.0f, 300.0f, 100.0f, 0.3f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -5.5f),
        knob ("touch", "Touch", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("release", "Release", Unit::milliseconds, 20.0f, 4000.0f, 700.0f, 0.3f),
        knob ("slowRate", "Slow Sweep", Unit::hertz, 0.1f, 1.5f, 0.6f, 0.3f, true),
        knob ("fastRate", "Fast Sweep", Unit::hertz, 4.0f, 8.0f, 6.0f, 1.0f, true),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

// Which registers sound (at the note, an octave up), how bright, how the ensemble moves.
struct Section { double low, high, octaves, rate, depth; };
constexpr Section kSections[8] {
    { 1.15, 0.00, -0.8, 1.0, 1.0 },   // cello
    { 1.10, 0.00,  0.0, 1.0, 1.0 },   // viola
    { 0.00, 1.10,  0.3, 1.0, 1.0 },   // violin
    { 0.80, 0.55,  0.2, 1.0, 1.0 },   // viola and violin
    { 0.85, 0.80,  0.0, 1.0, 1.0 },   // full
    { 0.85, 0.80,  0.0, 0.4, 1.0 },   // full, slow
    { 0.85, 0.80,  0.0, 1.0, 2.0 },   // full, wide
    { 0.85, 0.80,  0.0, 0.0, 0.0 },   // no ensemble
};

class EnsembleHaze : public SynthBlock
{
public:
    explicit EnsembleHaze (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (4.0); }
private:
    void prepareVoice() override { cut_.prepare (fs(), 10.0); bright_.prepare (fs(), 12.0); line_.prepare ((int) (0.03 * fs())); mix_.prepare (fs(), 20.0); deep_.prepare (fs(), 60.0); note_.setLegato (true); }
    void resetVoice() noexcept override { a_ = b_ = {}; slow_.reset(); fast_.reset(); filter_.reset(); line_.reset(); cut_.snap(); bright_.snap (0.0); swell_ = 0.0; tune(); mix_.snap(); deep_.snap(); }
    void tune() noexcept override
    {
        const Section& s = kSections[whole (pWave)];
        cut_.set (std::log2 (value (pFilter)) + s.octaves);
        slope_ = 1.0 - std::exp (-1000.0 / (value (pDecay) * fs()));
        setRelease (value (pRelease)); ebb_ = std::exp (-1000.0 / (std::max (30.0, 0.8 * value (pRelease)) * fs()));
        mix_.set (s.depth > 0.0 ? 1.0 : 0.0); deep_.set (s.depth);
    }
    Sides voice() noexcept override
    {
        const Section& s = kSections[whole (pWave)];
        if (note_.started())
        {
            // The pick sets the brightness for the whole note: two octaves either way
            // over 30 dB, medium being -14 dBFS peak.
            bright_.set (share (pTouch) * std::clamp ((dsp::gainToDb (note_.strength()) + 14.0) / 7.5, -2.0, 2.0));
        }
        if (note_.gate()) swell_ += slope_ * (1.0 - swell_); else swell_ *= ebb_;
        const double hz = note_.hertz(), p = a_.next (hz, fs()), q = b_.next (2.0 * hz, fs());
        filter_.set (fs(), std::min (std::exp2 (cut_.next() + bright_.next()), 16000.0), 0.7071);
        const double y = loudness() * swell_ * filter_.process (s.low * waves_->falling (hz, p) + s.high * waves_->falling (2.0 * hz, q)).low;

        // Ensemble: three delays a third of a turn apart, moved by a slow and a fast sweep.
        slow_.advance (value (pSlowRate) * s.rate, fs()); fast_.advance (value (pFastRate) * s.rate, fs());
        line_.push (y);
        const double wet = mix_.next(), depth = deep_.next();
        double tap[3];
        for (int k = 0; k < 3; ++k)
            tap[k] = line_.read (fs() * (0.0075 + depth * (0.0019 * slow_.sine (k / 3.0) + 0.00022 * fast_.sine (k / 3.0))));
        const double l = 0.75 * (tap[0] + 0.6 * tap[1]), r = 0.75 * (tap[2] + 0.6 * tap[1]);
        return { dsp::lerp (y, l, wet), dsp::lerp (y, r, wet) };
    }
    Phase a_, b_;
    Sway slow_, fast_;
    dsp::Svf filter_;
    dsp::DelayLine line_;
    Glide cut_, bright_, mix_, deep_;
    double swell_ = 0.0, slope_ = 0.001, ebb_ = 0.999;
};
} // namespace haze

void addSynthPads (Registry& r)
{
    addBlock<pulsestrings::PulseStrings> (r, pulsestrings::info());
    addBlock<haze::EnsembleHaze> (r, haze::info());
}
} // namespace mr::pitch
