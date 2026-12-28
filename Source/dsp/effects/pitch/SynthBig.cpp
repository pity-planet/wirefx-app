// The two tracked synthesizers with every control open: two oscillators with an
// arpeggiator, and three oscillators with frequency modulation.
#include "SynthBlock.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace basalt
{
enum Param : int
{
    pCutoff, pResonance, pEnvelope, pBlend, pSensitivity, pLevel, pOsc1Level, pOsc1Wave, pOsc2Level,
    pOsc2Wave, pOsc2Semi, pOsc2Cents, pSub, pAttack, pDecay, pRelease, pInstrument, pArp, pTempo, pArpKey,
    pArpScale, pArpPattern, pArpOctaves, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.basalt";
    i.name = "Basalt Mono";
    i.category = "Synth";
    i.reference = "Darkglass Anagram Axioma";
    i.method = Method::behavioural;
    i.note = "All parameters, ranges and defaults of the published block list are kept. The laws behind the 0 to "
             "10 scales are ours.";
    i.params = {
        knob ("cutoff", "Cutoff", Unit::none, 0.0f, 10.0f, 5.5f),
        knob ("resonance", "Resonance", Unit::none, 0.0f, 10.0f, 4.0f),
        knob ("envelope", "Envelope", Unit::none, 0.0f, 10.0f, 5.5f),
        knob ("blend", "Blend", Unit::none, 0.0f, 10.0f, 10.0f),
        knob ("sensitivity", "Sensitivity", Unit::none, 0.0f, 10.0f, 4.0f),
        knob ("level", "Level", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("osc1Level", "Osc 1", Unit::none, 0.0f, 10.0f, 8.0f),
        pick ("osc1Wave", "Osc 1 Wave", { "Saw", "Square", "Triangle" }, 0),
        knob ("osc2Level", "Osc 2", Unit::none, 0.0f, 10.0f, 5.0f),
        pick ("osc2Wave", "Osc 2 Wave", { "Saw", "Square", "Triangle" }, 0),
        knob ("osc2Semi", "Osc 2 Semitone", Unit::semitones, -12.0f, 12.0f, 12.0f),
        knob ("osc2Cents", "Osc 2 Cents", Unit::cents, -50.0f, 50.0f, -12.0f),
        knob ("sub", "Sub", Unit::none, 0.0f, 10.0f, 0.0f),
        knob ("attack", "Attack", Unit::none, 0.0f, 10.0f, 0.0f),
        knob ("decay", "Decay", Unit::none, 0.0f, 10.0f, 3.0f),
        knob ("release", "Release", Unit::none, 0.0f, 10.0f, 0.0f),
        pick ("instrument", "Instrument", { "4-String Bass", "5-String Bass", "6-String Bass", "Guitar", "Full Range" }, 1),
        toggle ("arp", "Arpeggiator", false),
        knob ("tempo", "Tempo", Unit::bpm, 40.0f, 300.0f, 90.0f, 1.0f, true),
        pick ("arpKey", "Arp Key", { "No Key", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 0),
        pick ("arpScale", "Arp Scale", { "Major", "Minor", "Major 7", "Minor 7", "Minor Maj7" }, 0),
        pick ("arpPattern", "Arp Pattern", { "Up", "Down", "Up/Down", "Random" }, 0),
        knob ("arpOctaves", "Arp Octaves", Unit::none, 1.0f, 3.0f, 1.0f),
    };
    return i;
}

// A knob from 0 to 10 on a logarithmic scale.
double along (double knob, double from, double to) noexcept { return from * std::pow (to / from, knob / 10.0); }

struct Chord { int count; int notes[4]; };
constexpr Chord kChords[5] { { 3, { 0, 4, 7, 0 } }, { 3, { 0, 3, 7, 0 } }, { 4, { 0, 4, 7, 11 } }, { 4, { 0, 3, 7, 10 } }, { 4, { 0, 3, 7, 11 } } };

class BasaltMono : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        note_.reset(); one_ = two_ = sub_ = {}; filter_.reset(); shape_.reset(); random_ = dsp::Noise (0x0BA5A17u);
        for (auto* g : { &cutoff_, &resonance_, &blend_, &level_, &amount_, &a_, &b_, &c_ }) g->snap();
        gate_ = false; clock_ = 0.0; step_ = 0; hertz_ = 55.0; strength_ = 0.0;
    }
    void process (Block& b) noexcept override
    {
        const double beat = 15.0 / value (pTempo) * fs();                // a sixteenth, in samples
        const bool arp = isOn (pArp);
        const int w1 = whole (pOsc1Wave), w2 = whole (pOsc2Wave);
        const double detune = ratioOf (whole (pOsc2Semi) + 0.01 * value (pOsc2Cents));
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            note_.push (x);
            if (note_.started()) { shape_.start(); clock_ = 0.0; step_ = 0; strength_ = std::max (0.6 * note_.strength(), note_.level()); interval_ = arp ? next() : 0; }
            gate_ = note_.gate();
            if (arp && gate_) clock_ += 1.0;
            if (arp && clock_ >= beat) { clock_ -= beat; ++step_; interval_ = next(); shape_.start(); }
            if (! arp) interval_ = 0;

            // The arpeggio jumps, the player's own pitch does not.
            const double root = arp && whole (pArpKey) > 0 ? keyed (note_.hertz()) : note_.hertz();
            hertz_ = root * ratioOf (interval_);
            const double f = hertz_, g = hertz_ * detune, h = 0.5 * hertz_;
            const double y0 = a_.next() * wave (w1, f, one_.next (f, fs())) + b_.next() * wave (w2, g, two_.next (g, fs()))
                            + c_.next() * 0.71 * waves_->pulse (h, sub_.next (h, fs()), 0.5);
            const double e = shape_.next (gate_);
            const double k = resonance_.next();
            filter_.set (std::min (std::exp2 (cutoff_.next() + amount_.next() * e), 16000.0), k, 0.0);
            const double y = filter_.process (y0) * std::sqrt (1.0 + 4.0 * k) * e * strength_ * note_.mute();

            const double m = blend_.next(), l = level_.next();
            b.left[i]  = (float) ((1.0 - m) * b.left[i]  + m * l * y);
            b.right[i] = (float) ((1.0 - m) * b.right[i] + m * l * y);
        }
        showVoiceDelay (2.0 * fs() / note_.hertz());
    }
    double tailSeconds() const noexcept override { return 0.1 + 6.9 * 0.001 * along (value (pRelease), 5.0, 5000.0); }

private:
    double wave (int which, double hz, double phase) const noexcept
    {
        switch (which) { case 0: return 1.22 * waves_->falling (hz, phase); case 1: return 0.71 * waves_->pulse (hz, phase, 0.5); default: return 1.22 * waves_->triangle (hz, phase, 0.5); }
    }
    // The chord may stand on a fixed key instead: the root at or below the played note.
    double keyed (double hertz) const noexcept
    {
        const double midi = 69.0 + 12.0 * std::log2 (hertz / 440.0);
        const int note = (int) std::lround (midi), key = whole (pArpKey) - 1;
        return 440.0 * std::exp2 ((note - ((note - key) % 12 + 12) % 12 - 69) / 12.0);
    }
    int next() noexcept
    {
        const Chord& c = kChords[whole (pArpScale)];
        const int octaves = std::clamp (whole (pArpOctaves), 1, 3), count = c.count * octaves;
        int n = 0;
        switch (whole (pArpPattern))
        {
            case 0:  n = step_ % count; break;
            case 1:  n = count - 1 - step_ % count; break;
            case 2:  { const int turn = std::max (1, 2 * count - 2), at = step_ % turn; n = at < count ? at : turn - at; break; }
            default: n = std::min (count - 1, (int) ((0.5 + 0.5 * random_.next()) * count)); break;
        }
        return c.notes[n % c.count] + 12 * (n / c.count);
    }
    void setUp (int) override
    {
        note_.prepare (fs()); waves_ = WaveTables::get (fs()); filter_.prepare (fs()); shape_.prepare (fs());
        for (auto* g : { &cutoff_, &resonance_, &blend_, &level_, &amount_, &a_, &b_, &c_ }) g->prepare (fs(), 8.0);
    }
    void changed (int) noexcept override
    {
        constexpr double lowest[5] { 41.2, 30.9, 30.9, 82.4, 30.0 }, highest[5] { 400.0, 400.0, 550.0, 1400.0, 1400.0 };
        const int instrument = whole (pInstrument);
        NoteRange range; range.low = 0.94 * lowest[instrument]; range.high = highest[instrument]; range.cutoff = std::min (1200.0, 1.2 * highest[instrument]);
        note_.setRange (range);
        note_.setThreshold (dsp::dbToGain (-20.0 - 5.0 * value (pSensitivity)));    // -20 dBFS at 0, -70 at 10
        cutoff_.set (std::log2 (along (value (pCutoff), 40.0, 10000.0)));
        resonance_.set (0.095 * value (pResonance)); amount_.set (0.5 * value (pEnvelope));
        blend_.set (value (pBlend) / 10.0); level_.set (value (pLevel) / 1.8);
        a_.set (value (pOsc1Level) / 10.0); b_.set (value (pOsc2Level) / 10.0); c_.set (value (pSub) / 10.0);
        shape_.set (along (value (pAttack), 1.0, 3000.0), along (value (pDecay), 10.0, 5000.0), 0.5, along (value (pRelease), 5.0, 5000.0));
    }

    Follower note_;
    std::shared_ptr<const WaveTables> waves_;
    Phase one_, two_, sub_;
    Ladder filter_;
    Contour shape_;
    dsp::Noise random_;
    Glide cutoff_, resonance_, blend_, level_, amount_, a_, b_, c_;
    double clock_ = 0.0, hertz_ = 55.0, strength_ = 0.0;
    int step_ = 0, interval_ = 0;
    bool gate_ = false;
};
} // namespace basalt

// ---------------------------------------------------------------------------------------
namespace trio
{
enum Param : int
{
    pFilter, pFm, pMix, pLevel, pLowCut, pHighCut, pWave1, pDuty1, pOctave1, pFreq1, pPan1, pLevel1, pWave2,
    pDuty2, pOctave2, pFreq2, pPan2, pLevel2, pWave3, pDuty3, pOctave3, pFreq3, pPan3, pLevel3, pInstrument,
    numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.trio";
    i.name = "Trio Synth";
    i.category = "Synth";
    i.reference = "Line 6 HX 3 OSC Synth";
    i.method = Method::behavioural;
    i.note = "Oscillator controls and their ranges follow a user's list of the original parameters. Filter shapes, "
             "laws and defaults are ours.";
    i.params = {
        pick ("filter", "Filter", { "1 Open", "2 Pluck", "3 Swell", "4 Squelch" }, 1),
        knob ("fm", "FM 3 > 1", Unit::none, 0.0f, 10.0f, 0.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -3.5f),
        knob ("lowCut", "Low Cut", Unit::hertz, 20.0f, 1000.0f, 20.0f, 0.3f),
        knob ("highCut", "High Cut", Unit::hertz, 500.0f, 20000.0f, 12000.0f, 0.3f),
        knob ("wave1", "Osc 1 Wave", Unit::none, 0.0f, 10.0f, 7.0f),
        knob ("duty1", "Osc 1 Duty", Unit::percent, 5.0f, 95.0f, 50.0f),
        knob ("octave1", "Osc 1 Octave", Unit::none, -3.0f, 2.0f, 0.0f),
        knob ("freq1", "Osc 1 Tune", Unit::semitones, -12.0f, 12.0f, 0.0f),
        knob ("pan1", "Osc 1 Pan", Unit::percent, -100.0f, 100.0f, -30.0f),
        knob ("level1", "Osc 1 Level", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("wave2", "Osc 2 Wave", Unit::none, 0.0f, 10.0f, 7.0f),
        knob ("duty2", "Osc 2 Duty", Unit::percent, 5.0f, 95.0f, 50.0f),
        knob ("octave2", "Osc 2 Octave", Unit::none, -3.0f, 2.0f, -1.0f),
        knob ("freq2", "Osc 2 Tune", Unit::semitones, -12.0f, 12.0f, 0.08f),
        knob ("pan2", "Osc 2 Pan", Unit::percent, -100.0f, 100.0f, 30.0f),
        knob ("level2", "Osc 2 Level", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("wave3", "Osc 3 Wave", Unit::none, 0.0f, 10.0f, 0.0f),
        knob ("duty3", "Osc 3 Duty", Unit::percent, 5.0f, 95.0f, 50.0f),
        knob ("octave3", "Osc 3 Octave", Unit::none, -3.0f, 2.0f, 0.0f),
        knob ("freq3", "Osc 3 Tune", Unit::semitones, -12.0f, 12.0f, 7.0f),
        knob ("pan3", "Osc 3 Pan", Unit::percent, -100.0f, 100.0f, 0.0f),
        knob ("level3", "Osc 3 Level", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
    };
    return i;
}

class TrioSynth : public SynthBlock
{
public:
    explicit TrioSynth (const EffectInfo& i) : SynthBlock (i, pMix, pLevel, pInstrument) { setTrim (9.0); }
private:
    struct Osc { Phase phase; Glide wave, duty, tune, left, right, level; };

    void prepareVoice() override
    {
        for (auto& o : osc_) for (auto* g : { &o.wave, &o.duty, &o.tune, &o.left, &o.right, &o.level }) g->prepare (fs(), 8.0);
        fm_.prepare (fs(), 8.0); low_.prepare (fs(), 10.0); high_.prepare (fs(), 10.0); kind_.prepare (fs(), 8.0);
        quick_ = 1.0 - std::exp (-1.0 / (0.18 * fs())); slow_ = 1.0 - std::exp (-1.0 / (0.5 * fs()));
        over_.setFactor (4);
    }
    void resetVoice() noexcept override
    {
        for (auto& o : osc_) { o.phase = {}; for (auto* g : { &o.wave, &o.duty, &o.tune, &o.left, &o.right, &o.level }) g->snap(); }
        fm_.snap(); low_.snap(); high_.snap(); over_.reset();
        preset_ = whole (pFilter); kind_.snap (1.0);
        for (auto& f : shape_) f.reset();
        for (auto& f : lowCut_) f.reset();
        for (auto& f : highCut_) f.reset();
        fall_ = 0.0; rise_ = 1.0;
    }
    void tune() noexcept override
    {
        constexpr int wave[3] { pWave1, pWave2, pWave3 }, duty[3] { pDuty1, pDuty2, pDuty3 }, octave[3] { pOctave1, pOctave2, pOctave3 },
                      freq[3] { pFreq1, pFreq2, pFreq3 }, pan[3] { pPan1, pPan2, pPan3 }, loud[3] { pLevel1, pLevel2, pLevel3 };
        for (int k = 0; k < 3; ++k)
        {
            Osc& o = osc_[(size_t) k];
            o.wave.set (value (wave[k]) / 10.0); o.duty.set (share (duty[k]));
            o.tune.set (whole (octave[k]) + value (freq[k]) / 12.0);
            const Pan p = Pan::at (share (pan[k]));
            o.left.set (p.left); o.right.set (p.right); o.level.set (share (loud[k]));
        }
        if (preset_ != whole (pFilter)) { preset_ = whole (pFilter); kind_.snap (0.0); kind_.set (1.0); }
        fm_.set (0.8 * value (pFm)); low_.set (std::log2 (value (pLowCut))); high_.set (std::log2 (value (pHighCut)));
    }
    Sides voice() noexcept override
    {
        double y[3], hz[3];
        for (int k = 0; k < 3; ++k) hz[k] = note_.hertz() * std::exp2 (osc_[(size_t) k].tune.next());
        for (int k = 1; k < 3; ++k)
        {
            Osc& o = osc_[(size_t) k];
            y[k] = waves_->morph (hz[k], o.phase.next (hz[k], fs()), o.wave.next(), o.duty.next());
        }
        // Oscillator 3 bends the frequency of oscillator 1, also below zero. That needs a
        // higher rate, so that the wider spectrum does not fold.
        Osc& first = osc_[0];
        const double index = fm_.next(), shape = first.wave.next(), duty = first.duty.next();
        if (index > 0.0)
        {
            const double fast = 4.0 * fs(), s3 = osc_[2].wave.value(), d3 = osc_[2].duty.value();
            double q = osc_[2].phase.at - hz[2] / fs();
            // One table for the whole swing, the one for its highest frequency: tables that
            // changed on the way would add tones of their own.
            const double highest = hz[0] + index * hz[2];
            y[0] = over_.process (0.0, [&] (double)
            {
                q += hz[2] / fast;
                const double f = hz[0] + index * hz[2] * waves_->morph (hz[2], q, s3, d3);
                return waves_->morph (highest, first.phase.next (f, fast), shape, duty);
            });
        }
        else y[0] = waves_->morph (hz[0], first.phase.next (hz[0], fs()), shape, duty);

        Sides s;
        for (int k = 0; k < 3; ++k)
        {
            Osc& o = osc_[(size_t) k];
            const double v = 0.82 * o.level.next() * y[k];
            s.left += o.left.next() * v; s.right += o.right.next() * v;
        }

        // Four filters with their own envelopes.
        if (note_.started()) { fall_ = 1.0; rise_ = 0.0; }
        fall_ -= quick_ * fall_; rise_ += slow_ * (1.0 - rise_);
        double cut = 12000.0, q = 0.7071;
        switch (whole (pFilter))
        {
            case 0:  break;                                                                                   // open
            case 1:  cut = note_.hertz() * std::exp2 (1.6 + 3.4 * fall_); q = 1.0; break;                     // pluck
            case 2:  cut = note_.hertz() * std::exp2 (0.3 + 4.2 * rise_); q = 1.2; break;                     // swell
            default: cut = note_.hertz() * std::exp2 (0.6 + 4.4 * fall_); q = 7.0; break;                     // squelch
        }
        cut = std::min (cut, 14000.0);
        // A change of the preset glides; the envelopes themselves pass straight through.
        const double shift = kind_.next(), wantedCut = std::log2 (cut);
        if (shift >= 1.0) { heldCut_ = wantedCut; heldQ_ = q; }
        else { cut = std::exp2 (dsp::lerp (heldCut_, wantedCut, shift)); q = dsp::lerp (heldQ_, q, shift); }
        for (int c = 0; c < 2; ++c) shape_[(size_t) c].set (fs(), cut, q);
        const double lo = std::exp2 (low_.next()), hi = std::exp2 (high_.next());
        double out[2] { s.left, s.right };
        for (int c = 0; c < 2; ++c)
        {
            const size_t n = (size_t) c;
            out[c] = shape_[n].process (out[c]).low / std::sqrt (std::max (1.0, 0.6 * q));
            lowCut_[n].set (fs(), lo, 0.7071); highCut_[n].set (fs(), hi, 0.7071);
            out[c] = loudness() * highCut_[n].process (lowCut_[n].process (out[c]).high).low;
        }
        return { out[0], out[1] };
    }

    std::array<Osc, 3> osc_;
    Glide fm_, low_, high_, kind_;
    double heldCut_ = 10.0, heldQ_ = 1.0;
    int preset_ = 1;
    dsp::Oversampler over_;
    std::array<dsp::Svf, 2> shape_, lowCut_, highCut_;
    double fall_ = 0.0, rise_ = 1.0, quick_ = 0.0, slow_ = 0.0;
};
} // namespace trio

void addSynthBig (Registry& r)
{
    addBlock<basalt::BasaltMono> (r, basalt::info());
    addBlock<trio::TrioSynth> (r, trio::info());
}
} // namespace mr::pitch
