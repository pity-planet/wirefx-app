// Tracked synthesizers whose filter moves with every note.
#include "SynthBlock.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace stopsweep
{
enum Param : int
{
    pFrequency, pSpeed, pWave, pPitch, pMix, pWah, pDecay, pLevel, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.stop-sweep";
    i.name = "Stop Sweep";
    i.category = "Synth";
    i.reference = "Korg X-911 (as in the Line 6 M-series Attack Synth)";
    i.method = Method::behavioural;
    i.note = "Filter and envelope times come from the public service notes; oscillator and pitch converter are "
             "ours because their page is missing from the scan. Controls are those of the later digital model.";
    i.params = {
        knob ("frequency", "Stop Frequency", Unit::hertz, 60.0f, 10000.0f, 2000.0f, 0.3f),
        knob ("speed", "Attack", Unit::milliseconds, 1.0f, 1000.0f, 60.0f, 0.3f),
        pick ("wave", "Wave", { "Square", "PWM", "Ramp" }, 2),
        knob ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        toggle ("wah", "Peak", false),
        knob ("decay", "Decay", Unit::milliseconds, 47.0f, 4750.0f, 1500.0f, 0.3f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -4.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

// Two transconductance stages in a unity-gain Sallen-Key loop, as drawn: 10 nF from the
// first pole to the output, 1 nF from the second to ground, attenuators of 47.5k to 1k in
// front of each amplifier. With g the current per volt behind the attenuators
//     H = 1 / (b + s (C2 - (1 - b) C1) / g + s^2 C1 C2 / g^2)
// where b is what the feedback attenuator of the second stage passes, 1 as long as it
// equals the others. The switch puts 22k across its 1k.
class SweepFilter
{
public:
    void reset() noexcept { svf_.reset(); }
    void set (double fs, double hertz, bool peak) noexcept
    {
        constexpr double c1 = 10.0e-9, c2 = 1.0e-9, top = 47.5e3, leg = 1.0e3, across = 22.0e3;
        const double low = leg * across / (leg + across);
        const double b = peak ? (low / (low + top)) / (leg / (leg + top)) : 1.0, r = c1 / c2;
        gain_ = 1.0 / b;
        svf_.set (fs, hertz * std::sqrt (b), std::sqrt (b * r) / (1.0 - (1.0 - b) * r));
    }
    double process (double x) noexcept { return gain_ * svf_.process (x).low; }
private:
    dsp::Svf svf_;
    double gain_ = 1.0;
};

class StopSweep : public SynthBlock
{
public:
    explicit StopSweep (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (2.0); }
private:
    static constexpr double kReach = 5.0;                // octaves below the stop frequency
    void prepareVoice() override { stop_.prepare (fs(), 10.0); over_.setFactor (2); }
    void resetVoice() noexcept override { a_ = {}; filter_.reset(); over_.reset(); stop_.snap(); sway_.reset(); below_ = 0.0; }
    void tune() noexcept override
    {
        stop_.set (std::log2 (value (pFrequency))); ratio_ = ratioOf (whole (pPitch));
        rise_ = std::exp (-1000.0 / (value (pSpeed) * fs()));
        setRelease (value (pDecay));
    }
    Sides voice() noexcept override
    {
        if (note_.started()) below_ = 1.0;
        below_ *= rise_;
        sway_.advance (0.7, fs());
        const double hz = note_.hertz() * ratio_, p = a_.next (hz, fs());
        double y;
        switch (whole (pWave))
        {
            case 0:  y = 0.6 * waves_->pulse (hz, p, 0.5); break;
            case 1:  y = 0.65 * waves_->pulse (hz, p, 0.5 + 0.38 * sway_.sine()); break;
            default: y = 0.95 * waves_->falling (hz, p); break;
        }
        // At twice the rate, so that the slope above the stop is that of the analog filter.
        filter_.set (2.0 * fs(), std::max (20.0, std::exp2 (stop_.next() - kReach * below_)), isOn (pWah));
        y = loudness() * over_.process (y, [this] (double v) { return filter_.process (v); });
        return { y, y };
    }
    Phase a_;
    Sway sway_;
    SweepFilter filter_;
    dsp::Oversampler over_;
    Glide stop_;
    double ratio_ = 1.0, below_ = 0.0, rise_ = 0.999;
};
} // namespace stopsweep

// ---------------------------------------------------------------------------------------
namespace peaksweep
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pResonance, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.peak-sweep";
    i.name = "Peak Sweep";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack / HX Rez Synth";
    i.method = Method::behavioural;
    i.note = "Sweeping low-pass with high resonance is published. The eight settings themselves are our own.";
    i.params = {
        pick ("wave", "Wave", { "Saw down", "Saw up", "Saw down and up", "Saw free cycle", "Two octaves down", "Two octaves up", "Pulse down", "Pulse free cycle" }, 0),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 1200.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 10.0f, 3000.0f, 1200.0f, 0.3f, true),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("resonance", "Resonance", Unit::percent, 0.0f, 100.0f, 80.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class PeakSweep : public SynthBlock
{
public:
    explicit PeakSweep (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (8.0); }
private:
    void prepareVoice() override { centre_.prepare (fs(), 10.0); resonance_.prepare (fs(), 10.0); filter_.prepare (fs()); }
    void resetVoice() noexcept override { a_ = b_ = {}; filter_.reset(); centre_.snap(); resonance_.snap(); time_ = 1.0; cycle_.reset (0.5); }
    void tune() noexcept override { centre_.set (std::log2 (value (pFilter))); resonance_.set (0.985 - 0.63 * (1.0 - share (pResonance))); }
    Sides voice() noexcept override
    {
        const double step = 1000.0 / (value (pDecay) * fs());
        if (note_.started()) time_ = 0.0;
        const int wave = whole (pWave);
        // Place in the sweep, 2.5 octaves to either side of Filter.
        double place;
        switch (wave)
        {
            case 0: case 4: case 6: place = 2.5 - 5.0 * time_; break;                                  // down
            case 1: case 5:         place = 5.0 * time_ - 2.5; break;                                  // up
            case 2:                 place = 2.5 - 10.0 * std::min (time_, 1.0 - time_); break;         // down and up again
            default:                place = 2.5 * cycle_.triangle(); break;                            // on its own
        }
        time_ = std::min (1.0, time_ + step);
        cycle_.advance (step * fs(), fs());

        const double hz = note_.hertz(), p = a_.next (hz, fs()), q = b_.next (0.5 * hz, fs());
        double y;
        if (wave >= 6) y = 0.82 * waves_->pulse (hz, p, 0.25);
        else if (wave >= 4) y = 0.85 * waves_->falling (hz, p) + 0.5 * waves_->pulse (0.5 * hz, q, 0.5);
        else y = 1.22 * waves_->falling (hz, p);
        const double k = resonance_.next();
        filter_.set (std::exp2 (centre_.next() + place), k, 0.0);
        y = loudness() * filter_.process (y) * std::sqrt (1.0 + 4.0 * k);
        return { y, y };
    }
    Phase a_, b_;
    Sway cycle_;
    Ladder filter_;
    Glide centre_, resonance_;
    double time_ = 1.0;
};
} // namespace peaksweep

// ---------------------------------------------------------------------------------------
namespace funk
{
enum Param : int
{
    pWave, pFilter, pDecay, pMix, pLevel, pTouch, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.funk-ladder";
    i.name = "Funk Ladder";
    i.category = "Synth";
    i.reference = "Line 6 FX Junkie pack Synth Analog / HX Analog Synth";
    i.method = Method::behavioural;
    i.note = "Purpose, low-pass, decay and eight settings are published. The eight settings themselves are our "
             "own.";
    i.params = {
        pick ("wave", "Wave", { "Saw", "Square", "Pulse", "Two saws", "Saw and sub", "Square and sub", "Saw, high resonance", "Two saws, high resonance" }, 4),
        knob ("filter", "Filter", Unit::hertz, 100.0f, 12000.0f, 250.0f, 0.3f),
        knob ("decay", "Decay", Unit::milliseconds, 10.0f, 3000.0f, 180.0f, 0.3f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -4.0f),
        knob ("touch", "Touch", Unit::percent, 0.0f, 100.0f, 50.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class FunkLadder : public SynthBlock
{
public:
    explicit FunkLadder (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (8.0); }
private:
    void prepareVoice() override { rest_.prepare (fs(), 10.0); filter_.prepare (2.0 * fs()); over_.setFactor (2); drift_.set (fs(), 8.0); }
    void resetVoice() noexcept override { a_ = b_ = {}; filter_.reset(); over_.reset(); drift_.reset(); rest_.snap(); lift_ = 0.0; }
    void tune() noexcept override { rest_.set (std::log2 (value (pFilter))); fall_ = std::exp (-1000.0 / (value (pDecay) * fs())); }
    Sides voice() noexcept override
    {
        // Three octaves up at once, up to an octave and a half more or less by the pick.
        if (note_.started()) lift_ = 3.0 + share (pTouch) * std::clamp ((dsp::gainToDb (note_.strength()) + 16.0) / 8.0, -1.5, 1.5);
        lift_ *= fall_;
        const int wave = whole (pWave);
        const double hz = note_.hertz();
        const bool pair = wave == 3 || wave == 7;
        const double f = pair ? hz * 0.99596 : hz, g = pair ? hz * 1.00406 : 0.5 * hz;   // 14 cents apart, or an octave down
        const double p = a_.next (f, fs()), q = b_.next (g, fs());
        double y;
        switch (wave)
        {
            case 0: case 6: y = 1.22 * waves_->falling (f, p); break;
            case 1:         y = 0.75 * waves_->pulse (f, p, 0.5); break;
            case 2:         y = 0.85 * waves_->pulse (f, p, 0.22); break;
            case 3: case 7: y = 0.87 * (waves_->falling (f, p) + waves_->falling (g, q)); break;
            case 4:         y = 0.87 * waves_->falling (f, p) + 0.5 * waves_->pulse (g, q, 0.5); break;
            default:        y = 0.55 * waves_->pulse (f, p, 0.5) + 0.5 * waves_->pulse (g, q, 0.5); break;
        }
        filter_.set (std::exp2 (rest_.next() + lift_), wave >= 6 ? 0.82 : 0.38, 0.7);
        // The bends of the ladder leave a constant part of a lopsided wave.
        y = 2.0 * loudness() * drift_.high (over_.process (y, [this] (double v) { return filter_.process (v); }));
        return { y, y };
    }
    Phase a_, b_;
    Ladder filter_;
    dsp::Oversampler over_;
    dsp::OnePole drift_;
    Glide rest_;
    double lift_ = 0.0, fall_ = 0.999;
};
} // namespace funk

// ---------------------------------------------------------------------------------------
namespace gravel
{
enum Param : int
{
    pFrequency, pQ, pSpeed, pPitch, pMix, pSens, pLevel, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.gravel-pulse";
    i.name = "Gravel Pulse";
    i.category = "Synth";
    i.reference = "Line 6 M-series Growler (Roland GR-700 tone and Mu-Tron III)";
    i.method = Method::behavioural;
    i.note = "Structure and controls follow the maker's guide; the envelope filter is a generic optical type, not "
             "a solved circuit.";
    i.params = {
        knob ("frequency", "Frequency", Unit::hertz, 60.0f, 3000.0f, 300.0f, 0.3f),
        knob ("q", "Q", Unit::none, 0.7f, 12.0f, 5.0f, 0.3f),
        knob ("speed", "Speed", Unit::hertz, 0.1f, 8.0f, 0.84f, 0.3f, true),
        knob ("pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, -12.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("sens", "Sensitivity", Unit::decibel, -20.0f, 20.0f, 0.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class GravelPulse : public SynthBlock
{
public:
    explicit GravelPulse (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (6.0); }
private:
    void prepareVoice() override
    {
        rest_.prepare (fs(), 10.0); q_.prepare (fs(), 10.0);
        // The lamp lights in 6 ms and cools in 120 ms.
        light_ = 1.0 - std::exp (-1.0 / (0.006 * fs())); cool_ = 1.0 - std::exp (-1.0 / (0.120 * fs()));
    }
    void resetVoice() noexcept override { a_ = {}; filter_.reset(); rest_.snap(); q_.snap(); sway_.reset(); lamp_ = 0.0; }
    void tune() noexcept override { rest_.set (std::log2 (value (pFrequency))); q_.set (value (pQ)); ratio_ = ratioOf (whole (pPitch)); }
    Sides voice() noexcept override
    {
        // Level above -50 dBFS, 14 dB to the octave, at most five octaves.
        const double db = dsp::gainToDb (note_.level()) + value (pSens);
        const double goal = std::clamp ((db + 50.0) / 14.0, 0.0, 5.0);
        lamp_ += (goal > lamp_ ? light_ : cool_) * (goal - lamp_);
        sway_.advance (value (pSpeed), fs());
        const double s = sway_.sine();
        const double hz = note_.hertz() * ratio_ * std::exp2 (0.012 * s);                   // 14 cents each way
        const double y0 = waves_->pulse (hz, a_.next (hz, fs()), 0.5 + 0.35 * s);
        const double q = q_.next();
        filter_.set (fs(), std::min (std::exp2 (rest_.next() + lamp_), 12000.0), q);
        const double y = 2.2 * loudness() * filter_.process (y0).band / std::sqrt (q);
        return { y, y };
    }
    Phase a_;
    Sway sway_;
    dsp::Svf filter_;
    Glide rest_, q_;
    double ratio_ = 1.0, lamp_ = 0.0, light_ = 0.01, cool_ = 0.001;
};
} // namespace gravel

// ---------------------------------------------------------------------------------------
namespace shaped
{
enum Param : int
{
    pWave, pCutoff, pResonance, pDepth, pDecay, pSynth, pSens, pDirect, pKeyFollow, pInstrument, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.shaped-lead";
    i.name = "Shaped Lead";
    i.category = "Synth";
    i.reference = "BOSS GT-100 WAVE SYNTH, GT-1B and GX-1B BASS SYNTH";
    i.method = Method::behavioural;
    i.note = "Parameters and the single-note rule follow the maker's guide, which says the sound is made by "
             "processing the guitar signal. The way it is processed is ours: the string's own zero crossings time "
             "a band-limited wave, and its level carries over.";
    i.params = {
        pick ("wave", "Wave", { "Saw", "Square" }, 0),
        knob ("cutoff", "Cutoff", Unit::hertz, 80.0f, 8000.0f, 900.0f, 0.3f),
        knob ("resonance", "Resonance", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("depth", "Filter Depth", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("decay", "Filter Decay", Unit::milliseconds, 20.0f, 2000.0f, 250.0f, 0.3f),
        knob ("synth", "Synth", Unit::percent, 0.0f, 100.0f, 55.0f),
        knob ("sens", "Filter Sens", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("keyFollow", "Key Follow", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

// The wave is timed by the string itself. A narrow low-pass that follows the note leaves
// one upward crossing of zero per period; the crossing, found between two samples, is
// where the new wave starts. The ramp runs with the slope of the last period and is
// steered to be at its start again when the next crossing comes, which keeps its edge
// band-limited.
class ShapedLead : public SynthBlock
{
public:
    explicit ShapedLead (const EffectInfo& i) : SynthBlock (i, -1, -1, pInstrument) {}
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            string_ = mono (b, i);
            note_.push (string_);
            const double level = note_.gate() ? note_.level() : 0.0;
            loud_ = level > loud_ ? level : level + 0.998 * (loud_ - level);
            if (loud_ < 1.0e-7) loud_ = 0.0;
            const double y = synth_.next() * voice().left, d = direct_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (2.0 * fs() / note_.hertz());
    }
private:
    void prepareVoice() override { for (auto* g : { &cut_, &synth_, &direct_, &peak_, &key_ }) g->prepare (fs(), 8.0); }
    void resetVoice() noexcept override
    {
        near_.reset(); filter_.reset(); for (auto* g : { &cut_, &synth_, &direct_, &peak_, &key_ }) g->snap();
        phase_ = 0.0; steer_ = 0.0; before_ = 0.0; armed_ = false; lift_ = loud_ = 0.0;
    }
    void tune() noexcept override
    {
        cut_.set (std::log2 (value (pCutoff))); synth_.set (share (pSynth)); direct_.set (share (pDirect)); peak_.set (share (pResonance)); key_.set (share (pKeyFollow));
        fall_ = std::exp (-1000.0 / (value (pDecay) * fs()));
    }
    Sides voice() noexcept override
    {
        const double hz = note_.hertz(), period = fs() / hz;
        near_.set (fs(), 1.2 * hz, 1.0);
        const double wave = near_.process (string_).low;
        if (wave < -0.2 * loud_) armed_ = true;
        else if (armed_ && wave >= 0.0)
        {
            armed_ = false;
            const double since = wave / std::max (wave - before_, 1.0e-12);     // samples since the crossing
            double off = phase_ - since / period;                                // where the ramp is instead of its start
            off -= std::round (off);
            if (note_.sinceStart() < (int) (1.5 * period)) { phase_ -= off; off = 0.0; }
            steer_ = -off / period;                                              // made up for during this period
        }
        before_ = wave;
        phase_ += 1.0 / period + steer_;
        phase_ -= std::floor (phase_);
        const double y = whole (pWave) == 0 ? 1.22 * waves_->falling (hz, phase_) : 0.71 * waves_->pulse (hz, phase_, 0.5);

        // Every pick opens the filter; how far depends on Depth, and on the pick as far as
        // Filter Sens lets it.
        if (note_.started())
        {
            const double s = share (pSens), pick = std::clamp ((dsp::gainToDb (note_.strength()) + 40.0) / 24.0, 0.0, 1.5);
            lift_ = 4.0 * share (pDepth) * (1.0 - s + s * pick);
        }
        lift_ *= fall_;
        const double follow = key_.next() * std::log2 (hz / 110.0);
        const double r = peak_.next(), q = 0.7071 * std::pow (12.0 / 0.7071, r);
        filter_.set (fs(), std::min (std::exp2 (cut_.next() + lift_ + follow), 16000.0), q);
        const double v = 3.1 * loud_ * note_.mute() * filter_.process (y).low / std::pow (std::max (q, 1.0), 0.35);
        return { v, v };
    }
    dsp::Svf near_, filter_;
    Glide cut_, synth_, direct_, peak_, key_;
    double phase_ = 0.0, steer_ = 0.0, before_ = 0.0, lift_ = 0.0, fall_ = 0.999, loud_ = 0.0;
    bool armed_ = false;
};
} // namespace shaped

void addSynthFilters (Registry& r)
{
    addBlock<stopsweep::StopSweep> (r, stopsweep::info());
    addBlock<peaksweep::PeakSweep> (r, peaksweep::info());
    addBlock<funk::FunkLadder> (r, funk::info());
    addBlock<gravel::GravelPulse> (r, gravel::info());
    addBlock<shaped::ShapedLead> (r, shaped::info());
}
} // namespace mr::pitch
