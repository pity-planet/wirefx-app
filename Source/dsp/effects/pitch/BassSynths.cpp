// Synthesizers, octaves and the harmonised top for a bass. All of them follow single notes down
// to the open B of a five-string (30.9 Hz) and leave the direct string alone: it goes from the
// input to the output without touching what the effect does.
//
//   Deep Pulse    string -> pitch, strength, two thresholds -> four oscillators -> moving filter
//   Upper Band    string -> octave above, and a fifth above or a fourth below that octave -> one clipper
//   Low Floor     string -> divider -> octave;  the same divider, levelled and narrow -> sub
//   Twin Sub      Growl: the string multiplied by its divider;  Girth: the string read at half speed
//   Four Lines    sub, string, octave and square -> slow attack -> filter from a start to a stop
//   Held Bass     one oscillator or the bent string -> filter with four movements; the foot holds the note
//   Four Paths    four voices, each with a source, a filter and a place in a pattern of steps
#include "BlockTools.h"
#include "GrainVoice.h"
#include "Voice.h"

namespace mr::pitch
{
namespace
{
// Glides of a list of controls, one for each parameter.
template <int N>
class Glides
{
public:
    void prepare (double fs, double ms = 12.0) noexcept { for (auto& g : g_) g.prepare (fs, ms); }
    void snap() noexcept { for (auto& g : g_) g.snap(); }
    void next() noexcept { for (auto& g : g_) g.next(); }
    Glide& operator[] (int i) noexcept             { return g_[(size_t) i]; }
    double at (int i) const noexcept               { return g_[(size_t) i].value(); }
private:
    std::array<Glide, (size_t) N> g_;
};

// Turns over once per period of the lowest partial, so that what is multiplied by it sinks by
// an octave. The filter in front of it follows the note, which keeps a second harmonic that is
// louder than the fundamental, as on every bass near the bridge, from turning it twice.
class Halver
{
public:
    void prepare (double fs) noexcept
    {
        fs_ = fs; fall_ = std::exp (-1.0 / (0.045 * fs)); slew_ = 1.0 - std::exp (-1.0 / (0.00025 * fs)); glide_ = 1.0 - std::exp (-kEvery / (0.004 * fs));
        reset();
    }
    void reset() noexcept { for (auto& f : low_) f.reset(); wave_ = top_ = 0.0; flip_ = side_ = 1.0; armed_ = false; goal_ = note_ = std::log2 (70.0); wait_ = 0; }
    void push (const Tracker& t, double x) noexcept
    {
        if (t.fresh() && t.sure()) goal_ = std::log2 (std::clamp (t.hertz(), 28.0, 520.0));
        if (--wait_ <= 0) { wait_ = kEvery; note_ += glide_ * (goal_ - note_); for (auto& f : low_) f.set (fs_, 1.3 * std::exp2 (note_), 0.7071); }
        wave_ = low_[1].process (low_[0].process (x).low).low;
        top_ = std::max (std::abs (wave_), top_ * fall_);
        if (armed_ && wave_ > 0.0) { armed_ = false; flip_ = -flip_; }
        if (wave_ < -0.3 * top_ && top_ > 2.0e-4) armed_ = true;
        side_ += slew_ * (flip_ - side_);
    }
    double fundamental() const noexcept { return wave_; }
    double side() const noexcept        { return side_; }     // -1 or 1, edges of a quarter of a millisecond
    double level() const noexcept       { return top_; }      // of the fundamental, peak
    double hertz() const noexcept       { return std::exp2 (note_); }
private:
    static constexpr int kEvery = 16;
    std::array<dsp::Svf, 2> low_;
    double fs_ = 48000.0, fall_ = 0.99, slew_ = 0.1, glide_ = 0.1, wave_ = 0.0, top_ = 0.0, flip_ = 1.0, side_ = 1.0, goal_ = 6.0, note_ = 6.0;
    int wait_ = 0;
    bool armed_ = false;
};

// A note that a foot can hold: pitch and loudness stay where they are until the foot is lifted.
// Pressed in silence, it waits for the next note and for its pitch to settle.
class FootHold
{
public:
    void prepare (double fs) noexcept { settle_ = (int) (0.07 * fs); reset(); }
    void reset() noexcept { held_ = false; hertz_ = 55.0; level_ = 0.0; }
    void next (bool pressed, bool gate, const Follower& f, double level) noexcept
    {
        if (! pressed) { held_ = false; return; }
        if (! held_ && gate && f.sinceStart() > settle_ && f.tracker().sure()) { held_ = true; hertz_ = f.hertz(); level_ = level; }
    }
    bool held() const noexcept    { return held_; }
    double hertz() const noexcept { return hertz_; }
    double level() const noexcept { return level_; }
private:
    int settle_ = 3000;
    double hertz_ = 55.0, level_ = 0.0;
    bool held_ = false;
};

constexpr double kHeldTail = 30.0;         // seconds, told to the host while a foot is down

// Two thresholds on the level of the string: a note opens above one and closes below the other.
class TwoDoors
{
public:
    void set (double openDb, double closeDb) noexcept { open_ = dsp::dbToGain (openDb); close_ = dsp::dbToGain (std::min (openDb - 3.0, closeDb)); }
    void reset() noexcept { on_ = false; }
    // True on the sample on which a note begins.
    bool next (const Follower& f) noexcept
    {
        const bool loud = f.level() > open_ || (f.strength() > 2.0 * open_ && f.level() > 0.5 * open_);
        bool begins = false;
        if (f.started() && loud) { on_ = begins = true; }
        else if (! on_ && f.gate() && loud) on_ = begins = true;
        if (on_ && (f.level() < close_ || ! f.gate())) on_ = false;
        return begins;
    }
    bool open() const noexcept    { return on_; }
    double closing() const noexcept { return close_; }
private:
    double open_ = 0.01, close_ = 0.003;
    bool on_ = false;
};

// A knob with the numbers of a pedal.
ParamSpec ten (std::string id, std::string name, float def)   { return knob (std::move (id), std::move (name), Unit::none, 0.0f, 10.0f, def); }
ParamSpec percent (std::string id, std::string name, float def) { return knob (std::move (id), std::move (name), Unit::percent, 0.0f, 100.0f, def); }
ParamSpec dial (std::string id, std::string name, Unit unit, float min, float max, float def, bool sync = false)
{
    const double middle = (std::sqrt ((double) min * max) - min) / ((double) max - min);
    return knob (std::move (id), std::move (name), unit, min, max, def, (float) (std::log (0.5) / std::log (middle)), sync);
}
ParamSpec level (float def) { return knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, def); }

// ------------------------------------------------------------------------------------------
// Deep Pulse
enum Shape : int { kSaw, kPulse, kTriangle, kSine };
struct Osc { Shape shape = kSaw; double semitones = 0.0, cents = 0.0, gain = 0.0, width = 0.5; };
struct Program { Osc osc[4]; bool band; double peak, stretch, pwm, trim; };   // peak: added resonance; stretch: of the envelope
constexpr Program kPrograms[9] {
    // Round Floor: an even tone with little above it.
    { { { kTriangle, 0, 0, 0.9 }, { kSine, 0, 0, 0.6 }, { kSine, -12, 0, 0.35 }, { kPulse, 0, 5, 0.18, 0.5 } }, false, 0.0, 1.0, 0.0, 1.5 },
    // Twin Saw: two saws that beat, one an octave below.
    { { { kSaw, 0, -8, 0.6 }, { kSaw, 0, 8, 0.6 }, { kSaw, -12, 0, 0.45 }, { kPulse, 0, 0, 0.2, 0.3 } }, false, 0.05, 1.0, 0.0, 0.0 },
    // Stacked Fifth.
    { { { kSaw, 0, 0, 0.7 }, { kSaw, 7, 4, 0.5 }, { kPulse, -12, 0, 0.4, 0.5 }, { kSaw, 12, -5, 0.3 } }, false, 0.05, 1.2, 0.0, 0.0 },
    // Hollow Pulse: pulses whose width sways.
    { { { kPulse, 0, 0, 0.6, 0.5 }, { kPulse, 0, 7, 0.5, 0.32 }, { kPulse, -12, 0, 0.35, 0.5 }, { kSine, 0, 0, 0.3 } }, false, 0.1, 1.0, 0.3, -1.5 },
    // Rubber: a narrow pulse, a short envelope and a filter that speaks.
    { { { kPulse, 0, 0, 0.8, 0.22 }, { kSine, 0, 0, 0.5 }, { kSaw, 0, 3, 0.25 }, { kSine, -12, 0, 0.2 } }, false, 0.25, 0.45, 0.0, 2.0 },
    // Wide Brass.
    { { { kSaw, 0, -12, 0.5 }, { kSaw, 0, 12, 0.5 }, { kSaw, 12, 5, 0.4 }, { kSaw, 12, -6, 0.4 } }, false, -0.1, 1.8, 0.0, 0.5 },
    // Four Pipes: sines only, the filter has little to take.
    { { { kSine, 0, 0, 0.8 }, { kSine, 12, 0, 0.5 }, { kSine, 19, 0, 0.35 }, { kSine, 24, 0, 0.25 } }, false, -0.2, 1.0, 0.0, 1.0 },
    // Vocal Reed: band-pass.
    { { { kSaw, 0, 0, 0.7 }, { kPulse, 0, -5, 0.5, 0.4 }, { kSine, 0, 0, 0.6 }, { kPulse, 12, 6, 0.25, 0.4 } }, true, 0.1, 1.3, 0.15, 2.0 },
    // Bite Line: one saw, all resonance.
    { { { kSaw, 0, 0, 0.9 }, { kPulse, -12, 0, 0.3, 0.5 }, { kSine, 0, 0, 0.25 }, { kSaw, 0, 0, 0.0 } }, false, 0.4, 0.7, 0.0, 1.0 } };

class DeepPulse : public PitchBlock
{
public:
    enum { pVoice, pCutoff, pSweep, pDecay, pSynth, pDirect, pResonance, pAttack, pTouch, pStart, pEnd, pRelease, pFollow, pPitch, pGlide, pHold, pLevel, pString, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        note_.reset(); doors_.reset(); foot_.reset(); filter_.reset(); band_.reset(); loud_.reset(); move_.reset(); sway_ = 0.0;
        for (auto& p : phase_) p = 0.0;
        glide_.snap(); vel_ = touch_ = 0.0; tick_ = 0; program_ = whole (pVoice); fade_ = 1.0; swing_ = 0.0; attack_ = value (pAttack); times(); moved_ = ratio_;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            note_.push (x); glide_.next();
            const bool begins = doors_.next (note_);
            if (begins && ! foot_.held()) { vel_ = 0.0; attack_ = value (pAttack); times(); loud_.start(); move_.start(); }    // another attack waits for the next note
            // The strength of a note is the loudest it gets in its first 60 ms.
            if (doors_.open() && ! foot_.held() && note_.sinceStart() < settle_) vel_ = std::max (vel_, note_.level());
            foot_.next (isOn (pHold), doors_.open(), note_, vel_);
            const bool gate = doors_.open() || foot_.held();
            const double hz = (foot_.held() ? foot_.hertz() : note_.hertz()) * (moved_ += calm_ * (ratio_ - moved_));
            // The programme changes in silence.
            const bool same = program_ == whole (pVoice);
            fade_ = std::clamp (fade_ + (same ? step_ : -step_), 0.0, 1.0);
            if (! same && fade_ <= 0.0) { program_ = whole (pVoice); times(); filter_.reset(); band_.reset(); }     // the one that rested still held old sound
            const Program& p = kPrograms[(size_t) program_];

            const double amp = loud_.next (gate), env = move_.next (gate);
            if (--tick_ <= 0)
            {
                tick_ = 8;
                touch_ = 1.0 + share (pTouch) * (std::clamp (std::log2 (std::max (vel_, 1.0e-4) / 0.16) * 0.45, -1.0, 0.8));
                sway_ += 8.0 * 0.7 / fs(); sway_ -= std::floor (sway_);
                const double octaves = 0.045 * glide_.at (pSweep) * env * touch_, key = 0.35 * std::log2 (hz / 55.0);
                const double cut = std::clamp (glide_.at (pCutoff) * std::exp2 (octaves + key), 25.0, 0.42 * fs());
                const double peak = std::clamp (0.0088 * glide_.at (pResonance) + p.peak, 0.0, 0.94);
                filter_.set (cut, peak, 1.2);
                band_.set (fs(), cut, 1.0 + 6.0 * peak); bandGain_ = 4.4 / (1.0 + 6.0 * peak);
                gain_ = dsp::dbToGain (p.trim) * (1.0 + 1.1 * peak);
            }
            double y = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                const Osc& o = p.osc[(size_t) k];
                double& at = phase_[(size_t) k];
                const double f = hz * tune_[(size_t) program_][(size_t) k];
                if (o.gain > 0.0)
                    switch (o.shape)
                    {
                        case kSaw:      y += o.gain * waves_->falling (f, at); break;
                        case kPulse:    y += o.gain * waves_->pulse (f, at, o.width + 0.35 * p.pwm * std::sin (2.0 * kPi * (sway_ + 0.31 * k))); break;
                        case kTriangle: y += o.gain * waves_->triangle (f, at, 0.5); break;
                        case kSine:     y += o.gain * std::sin (2.0 * kPi * at); break;
                    }
                at += f / fs(); at -= std::floor (at);
            }
            // Between a steady tone and one that dies with the string.
            const double held = std::max (vel_, 1.0e-5), now = foot_.held() ? foot_.level() : std::min (note_.level(), held);
            const double follow = glide_.at (pFollow) * 0.01, size = std::pow (held, 0.72) * 0.57 * (1.0 - follow + follow * now / held);
            swing_ += calm_ * (amp * size - swing_);
            y *= 1.3 * swing_ * (foot_.held() ? 1.0 : note_.mute());
            y = smoothStep (fade_) * gain_ * (p.band ? bandGain_ * band_.process (y).band : filter_.process (y));
            const double g = glide_.at (pLevel), w = glide_.at (pSynth), d = glide_.at (pDirect);
            b.left[i]  = (float) (g * (d * b.left[i]  + w * y));
            b.right[i] = (float) (g * (d * b.right[i] + w * y));
        }
        showVoiceDelay (2.0 * fs() / note_.hertz());
    }
    double tailSeconds() const noexcept override { return isOn (pHold) ? kHeldTail : 0.2 + 0.0075 * value (pRelease); }

private:
    void setUp (int) override
    {
        note_.prepare (fs()); note_.setLegato (true); waves_ = WaveTables::get (fs());
        filter_.prepare (fs()); loud_.prepare (fs()); move_.prepare (fs()); foot_.prepare (fs());
        glide_.prepare (fs()); step_ = 1.0 / (0.006 * fs()); settle_ = (int) (0.06 * fs()); calm_ = 1.0 - std::exp (-1.0 / (0.003 * fs()));
        for (size_t p = 0; p < 9; ++p) for (size_t k = 0; k < 4; ++k) tune_[p][k] = ratioOf (kPrograms[p].osc[k].semitones + 0.01 * kPrograms[p].osc[k].cents);
    }
    void changed (int i) noexcept override
    {
        if (i == pString) note_.setRange (rangeFor (whole (pString) == 0 ? 1 : 0));
        if (i == pStart || i == pEnd) { doors_.set (value (pStart), value (pEnd)); note_.setThreshold (2.0 * doors_.closing()); }
        if (i == pGlide) note_.setGlide (value (pGlide));
        if (i == pPitch) ratio_ = ratioOf (whole (pPitch));
        if (i == pDecay || i == pRelease) times();
        glide_[pLevel].set (gain (pLevel)); glide_[pSynth].set (share (pSynth)); glide_[pDirect].set (share (pDirect));
        glide_[pCutoff].set (value (pCutoff)); glide_[pSweep].set (value (pSweep)); glide_[pResonance].set (value (pResonance)); glide_[pFollow].set (value (pFollow));
    }
    void times() noexcept
    {
        const double s = kPrograms[(size_t) program_].stretch;
        loud_.set (attack_, 400.0, 1.0, value (pRelease));
        move_.set (0.6 * attack_ + 1.0, s * value (pDecay), 0.06, value (pRelease));
    }
    Follower note_;
    TwoDoors doors_;
    FootHold foot_;
    std::shared_ptr<const WaveTables> waves_;
    Ladder filter_;
    dsp::Svf band_;
    Contour loud_, move_;
    Glides<count> glide_;
    double phase_[4] {}, tune_[9][4] {};
    double vel_ = 0.0, touch_ = 1.0, sway_ = 0.0, ratio_ = 1.0, gain_ = 1.0, fade_ = 1.0, step_ = 0.01, bandGain_ = 1.0, attack_ = 3.0, moved_ = 1.0, swing_ = 0.0, calm_ = 0.01;
    int tick_ = 0, program_ = 0, settle_ = 2880;
};

EffectInfo deepPulse()
{
    EffectInfo i;
    i.id = "pitch.deep-pulse"; i.name = "Deep Pulse"; i.category = "Synth"; i.reference = "Akai SB1 Deep Impact";
    i.note = "Follows one note at a time and plays four oscillators through a filter that opens with the strength of the pick. Nine sounds, separate levels for synthesizer "
             "and string, thresholds for the start and the end of a note. Our own design after the published idea; the sounds, ranges and curves are ours. Hold is an addition.";
    i.params = { pick ("voice", "Voice", { "Round Floor", "Twin Saw", "Stacked Fifth", "Hollow Pulse", "Rubber", "Wide Brass", "Four Pipes", "Vocal Reed", "Bite Line" }, 1),
                 dial ("cutoff", "Cutoff", Unit::hertz, 40.0f, 6000.0f, 190.0f), knob ("sweep", "Sweep", Unit::percent, -100.0f, 100.0f, 70.0f),
                 dial ("decay", "Decay", Unit::milliseconds, 20.0f, 4000.0f, 380.0f, true), percent ("synth", "Synth", 100.0f), percent ("direct", "Direct", 40.0f),
                 percent ("resonance", "Resonance", 45.0f), dial ("attack", "Attack", Unit::milliseconds, 1.0f, 1000.0f, 3.0f, true), percent ("touch", "Touch", 60.0f),
                 knob ("start", "Note Start", Unit::decibel, -60.0f, -20.0f, -44.0f), knob ("end", "Note End", Unit::decibel, -72.0f, -24.0f, -56.0f),
                 dial ("release", "Release", Unit::milliseconds, 5.0f, 3000.0f, 60.0f, true), percent ("follow", "Follow String", 55.0f),
                 knob ("pitch", "Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f), knob ("glide", "Glide", Unit::milliseconds, 0.0f, 1000.0f, 0.0f, 0.4f, true),
                 toggle ("hold", "Hold", false), level (0.0f), pick ("string", "Instrument", { "Bass", "Guitar" }, 0) };
    return i;
}

// ------------------------------------------------------------------------------------------
// Upper Band
class UpperBand : public PitchBlock
{
public:
    enum { pUpper, pDrive, pTone, pAdd, pHarmony, pDirect, pOn, pGate, pLowCut, pOutput, pLevel, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); octave_.reset(); second_.reset(); over_.reset(); cut_.reset(); tone_[0].reset(); tone_[1].reset(); block_.reset(); body_.reset(); glide_.snap();
        gate_ = env_ = 0.0; harmony_ = whole (pHarmony); second_.setSpeed (ratioOf (harmony_ == 0 ? 7 : 19)); fade_ = isOn (pAdd) ? 1.0 : 0.0; corner_ = 0;
        shape();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next();
            tracker_.push (x);
            const double a = std::abs (x);
            env_ = a > env_ ? a : env_ * fall_;
            const bool open = env_ > (gate_ > 0.5 ? 0.6 : 1.0) * floor_;
            gate_ += (open ? up_ : down_) * ((open ? 1.0 : 0.0) - gate_);
            // The other interval takes over in silence.
            const bool wait = harmony_ != whole (pHarmony), there = isOn (pAdd) && ! wait;
            fade_ = std::clamp (fade_ + (there ? step_ : -step_), 0.0, 1.0);
            if (wait && fade_ <= 0.0) { harmony_ = whole (pHarmony); second_.setSpeed (ratioOf (harmony_ == 0 ? 7 : 19)); second_.reset(); }
            if (--corner_ <= 0) { corner_ = 16; shape(); }

            // Both voices meet in one clipper: that is where the growl of the chord comes from.
            double v = 1.1 * octave_.next (tracker_);
            const double other = second_.next (tracker_);
            v += 0.95 * smoothStep (fade_) * other;
            v = cut_.process (v).high;
            const double drive = glide_.at (pDrive);
            v = over_.process (body_.process (v), [drive] (double u) noexcept
            {
                const double p = drive * u + 0.12, q = p / std::sqrt (1.0 + p * p);         // first stage, lopsided
                const double r = (0.6 + 0.3 * drive / (1.0 + 0.05 * drive)) * (q - 0.119), s = r * r;
                return r / std::sqrt (std::sqrt (1.0 + s * s));                              // second, hard
            });
            v = block_.high (v);
            v = tone_[1].process (tone_[0].process (v).low).low;
            const double w = glide_.at (pUpper) * glide_.at (pOn) * gate_ * v, d = glide_.at (pDirect), g = glide_.at (pLevel), split = glide_.at (pOutput);
            // Split: the string on the left, the band above it on the right.
            const double l = b.left[i], r = b.right[i];
            b.left[i]  = (float) (g * (d * dsp::lerp (l, x, split) + (1.0 - split) * w));
            b.right[i] = (float) (g * (d * (1.0 - split) * r + w));
        }
        showVoiceDelay (octave_.baseDelay());
    }
    double tailSeconds() const noexcept override { return 0.15; }

private:
    void shape() noexcept
    {
        cut_.set (fs(), glide_.at (pLowCut), 0.75);
        const double hz = glide_.at (pTone);
        tone_[0].set (fs(), hz, 0.9); tone_[1].set (fs(), 1.35 * hz, 0.6);
    }
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::bass()); octave_.prepare (fs()); octave_.setSpeed (2.0); second_.prepare (fs());
        over_.setFactor (fs() > 100000.0 ? 2 : (fs() > 60000.0 ? 4 : 8)); block_.set (fs(), 30.0); body_.peak (fs(), 750.0, 0.7, 5.0);
        glide_.prepare (fs()); step_ = 1.0 / (0.012 * fs()); fall_ = std::exp (-1.0 / (0.05 * fs())); up_ = 1.0 - std::exp (-1.0 / (0.002 * fs())); down_ = 1.0 - std::exp (-1.0 / (0.06 * fs()));
    }
    void changed (int) noexcept override
    {
        glide_[pUpper].set (0.21 * share (pUpper)); glide_[pDrive].set (dsp::dbToGain (8.0 + 0.44 * value (pDrive))); glide_[pTone].set (value (pTone));
        glide_[pDirect].set (share (pDirect)); glide_[pOn].set (isOn (pOn) ? 1.0 : 0.0); glide_[pLowCut].set (value (pLowCut)); glide_[pOutput].set (whole (pOutput));
        glide_[pLevel].set (gain (pLevel)); floor_ = dsp::dbToGain (value (pGate));
    }
    Tracker tracker_;
    GrainVoice octave_, second_;
    dsp::Oversampler over_;
    dsp::Svf cut_, tone_[2];
    dsp::OnePole block_;
    dsp::Biquad body_;
    Glides<count> glide_;
    double floor_ = 0.001, gate_ = 0.0, env_ = 0.0, fade_ = 1.0, step_ = 0.01, fall_ = 0.99, up_ = 0.1, down_ = 0.1;
    int harmony_ = 1, corner_ = 0;
};

EffectInfo upperBand()
{
    EffectInfo i;
    i.id = "pitch.upper-band"; i.name = "Upper Band"; i.category = "Pitch"; i.reference = "Akai UB1 UniBass";
    i.note = "Keeps the bass as it is and puts a distorted guitar on top: the octave above, and with Add Harmony the fifth above or the fourth below that octave through the same clipper. "
             "Upper On and Add Harmony are for the feet; Split sends string and band to the two outputs. Our own design after the published functions; drive, filters and ranges are ours.";
    i.params = { percent ("upper", "Upper", 60.0f), percent ("drive", "Distortion", 55.0f), dial ("tone", "Tone", Unit::hertz, 600.0f, 9000.0f, 3000.0f), toggle ("add", "Add Harmony", true),
                 pick ("harmony", "Harmony", { "4th Below", "5th Above" }, 1), percent ("direct", "Direct", 100.0f), toggle ("on", "Upper On", true),
                 knob ("gate", "Gate", Unit::decibel, -80.0f, -20.0f, -52.0f), dial ("lowcut", "Upper Low Cut", Unit::hertz, 50.0f, 600.0f, 150.0f), pick ("output", "Output", { "Mix", "Split" }, 0), level (-1.0f) };
    return i;
}

// ------------------------------------------------------------------------------------------
// Low Floor
class LowFloor : public PitchBlock
{
public:
    enum { pOctave, pSub, pLow, pLevel, pDirect, pProtect, pFloor, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); halver_.reset(); shelf_.reset(); glide_.snap();
        for (auto* f : { &under_[0], &under_[1], &narrow_[0], &narrow_[1], &deep_[0], &deep_[1], &guard_ }) f->reset();
        level_ = guardLevel_ = 0.0; hold_ = 1.0; wait_ = 0; subNow_ = 0.0;
        corners();
    }
    void process (Block& b) noexcept override
    {
        double loudest = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next(); shelf_.next();
            tracker_.push (x); halver_.push (tracker_, x);
            if (--wait_ <= 0) { wait_ = 32; corners(); }
            const double tone = halver_.fundamental(), half = tone * halver_.side(), size = halver_.level();
            // The octave keeps the shape of the string; its third partial is what a small speaker shows of it.
            double octave = 1.7 * under_[1].process (under_[0].process (half).low).low;
            // The sub is one partial at nearly one level, however the string dies. Below twice the floor
            // there is nothing to hear an octave down, so there it is the note itself that gets the weight.
            const double levelled = size > 1.0e-5 ? 0.23 * std::pow (size / 0.23, 0.55) / size : 0.0;
            level_ += slow_ * (levelled * open_ - level_);
            double sub = level_ * narrow_[1].process (narrow_[0].process (dsp::lerp (1.15 * tone, 1.45 * half, deepShare_)).low).low;
            sub = deep_[0].process (sub).high; octave = deep_[1].process (octave).high;
            const double o = glide_.at (pOctave) * octave, s = glide_.at (pSub) * sub;
            loudest = std::max (loudest, std::abs (s));
            double l = shelf_.process (0, b.left[i]), r = shelf_.process (1, b.right[i]);
            const double d = glide_.at (pDirect), g = glide_.at (pLevel);
            l = g * (d * l + o + s); r = g * (d * r + o + s);
            // The hand on the volume of a speaker that has had enough: it looks at the lows only.
            const double low = std::abs (guard_.process (0.5 * (l + r)).low);
            guardLevel_ = low > guardLevel_ ? guardLevel_ + catch_ * (low - guardLevel_) : guardLevel_ * let_;
            const double want = isOn (pProtect) && guardLevel_ > kCeiling ? kCeiling / guardLevel_ : 1.0;
            hold_ += (want < hold_ ? catch_ : 1.0 - let_) * (want - hold_);
            b.left[i] = (float) (hold_ * l); b.right[i] = (float) (hold_ * r);
        }
        subNow_ = std::max (loudest, subNow_ * std::exp (-(double) b.numSamples / (0.2 * fs())));
        shown_.store ((float) dsp::gainToDb (std::max (subNow_, 1.0e-5)), std::memory_order_relaxed);
        held_.store ((float) -dsp::gainToDb (hold_), std::memory_order_relaxed);
        showVoiceDelay (0.0);
    }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Sub level" : "Protection"; }
    float readout (int i) const noexcept override { return (i == 0 ? shown_ : held_).load (std::memory_order_relaxed); }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    static constexpr double kCeiling = 0.5;
    void corners() noexcept
    {
        const double hz = halver_.hertz(), floor = glide_.at (pFloor);
        for (auto& f : under_) f.set (fs(), std::clamp (2.2 * hz, 90.0, 320.0), 0.7071);
        deepShare_ = smoothStep ((0.5 * hz - floor) / 5.0);
        const double wanted = dsp::lerp (hz, 0.5 * hz, deepShare_);
        for (auto& f : narrow_) f.set (fs(), 1.35 * wanted, 0.75);
        // From the octave of the 12th fret upwards it is no sub any more.
        open_ = 1.0 - 0.75 * smoothStep ((wanted - 62.0) / 60.0);
        for (auto& f : deep_) f.set (fs(), 0.8 * floor, 0.7071);
    }
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::bass()); halver_.prepare (fs()); glide_.prepare (fs());
        shelf_.prepare (fs(), Shelf::Side::low, 95.0, 0.7071); guard_.set (fs(), 110.0, 0.7071);
        slow_ = 1.0 - std::exp (-1.0 / (0.012 * fs())); catch_ = 1.0 - std::exp (-1.0 / (0.004 * fs())); let_ = std::exp (-1.0 / (0.25 * fs()));
    }
    void changed (int) noexcept override
    {
        glide_[pOctave].set (0.19 * value (pOctave)); glide_[pSub].set (0.17 * value (pSub)); shelf_.set (1.2 * value (pLow));
        glide_[pLevel].set (gain (pLevel)); glide_[pDirect].set (share (pDirect)); glide_[pFloor].set (value (pFloor));
    }
    Tracker tracker_;
    Halver halver_;
    Shelf shelf_;
    dsp::Svf under_[2], narrow_[2], deep_[2], guard_;
    Glides<count> glide_;
    double level_ = 0.0, guardLevel_ = 0.0, hold_ = 1.0, slow_ = 0.1, catch_ = 0.1, let_ = 0.99, deepShare_ = 1.0, open_ = 1.0, subNow_ = 0.0;
    int wait_ = 0;
    std::atomic<float> shown_ { -100.0f }, held_ { 0.0f };
};

EffectInfo lowFloor()
{
    EffectInfo i;
    i.id = "pitch.low-floor"; i.name = "Low Floor"; i.category = "Pitch"; i.reference = "DOD Meatbox";
    i.note = "An octave below that keeps the shape of the string, a separate sub of a single partial at a nearly even level, and more of the lows that are there, each with a knob. "
             "Where an octave down would be too low to hear, the sub carries the note itself. Protect holds the lows near -6 dBFS. Our own design after the published controls; the way it is made is ours.";
    i.params = { ten ("octave", "Octave", 5.0f), ten ("sub", "Sub", 6.0f), ten ("low", "Low", 3.0f), level (-2.0f), percent ("direct", "Direct", 100.0f), toggle ("protect", "Protect", true),
                 knob ("floor", "Lowest Tone", Unit::hertz, 18.0f, 45.0f, 26.0f) };
    return i;
}

// ------------------------------------------------------------------------------------------
// Twin Sub
class TwinSub : public PitchBlock
{
public:
    enum { pDry, pGrowl, pGirth, pMid, pMidGain, pMidHertz, pLevel, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); halver_.reset(); half_.reset(); glide_.snap(); wait_ = 0;
        for (auto* f : { &thin_, &rough_[0], &rough_[1], &round_[0], &round_[1], &clear_[0], &clear_[1] }) f->reset();
        for (auto& f : mid_) f.reset();
        nose_.reset();
        midAt_ = goalMid(); corners();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next(); tracker_.push (x); halver_.push (tracker_, x);
            if (--wait_ <= 0) { wait_ = 16; midAt_ += 0.05 * (goalMid() - midAt_); corners(); }
            // Growl: everything the string has, turned over once per period. All its partials move to
            // the odd halves between the old ones, so it speaks in the middle.
            double growl = rough_[1].process (rough_[0].process (thin_.process (x).high * halver_.side()).low).low;
            growl = 1.25 * nose_.process (growl);
            // Girth: the same string read at half speed, with only its two lowest partials left.
            const double girth = 1.55 * round_[1].process (round_[0].process (half_.next (tracker_)).low).low;
            const double wet = glide_.at (pGrowl) * clear_[0].process (growl).high + glide_.at (pGirth) * clear_[1].process (girth).high;
            const double g = glide_.at (pLevel), d = glide_.at (pDry), m = glide_.at (pMidGain);
            double l = b.left[i], r = b.right[i];
            l += m / kMidQ * mid_[0].process (l).band; r += m / kMidQ * mid_[1].process (r).band;
            b.left[i] = (float) (g * (d * l + wet)); b.right[i] = (float) (g * (d * r + wet));
        }
        showVoiceDelay (half_.baseDelay());
    }
    double tailSeconds() const noexcept override { return 0.3; }

private:
    static constexpr double kMidQ = 1.1;                // also the gain of the band at its centre
    double goalMid() const noexcept { return std::log2 (whole (pMidHertz) == 0 ? 400.0 : 850.0); }
    void corners() noexcept
    {
        const double hz = halver_.hertz();
        for (auto& f : round_) f.set (fs(), std::clamp (0.95 * hz, 34.0, 260.0), 0.6);
        for (auto& f : mid_) f.set (fs(), std::exp2 (midAt_), kMidQ);
    }
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::bass()); halver_.prepare (fs()); half_.prepare (fs()); half_.setSpeed (0.5); glide_.prepare (fs());
        thin_.set (fs(), 34.0, 0.7071); for (auto& f : rough_) f.set (fs(), 1150.0, 0.7071);
        for (auto& f : clear_) f.set (fs(), 19.0, 0.7071);
        nose_.peak (fs(), 330.0, 0.6, 6.0);
    }
    void changed (int) noexcept override
    {
        glide_[pDry].set (0.11 * value (pDry)); glide_[pGrowl].set (0.14 * value (pGrowl)); glide_[pGirth].set (0.15 * value (pGirth));
        glide_[pMidGain].set (isOn (pMid) ? gain (pMidGain) - 1.0 : 0.0); glide_[pLevel].set (gain (pLevel));
    }
    Tracker tracker_;
    Halver halver_;
    MonoVoice half_;
    dsp::Svf thin_, rough_[2], round_[2], clear_[2], mid_[2];
    dsp::Biquad nose_;
    Glides<count> glide_;
    double midAt_ = 8.6;
    int wait_ = 0;
};

EffectInfo twinSub()
{
    EffectInfo i;
    i.id = "pitch.twin-sub"; i.name = "Twin Sub"; i.category = "Pitch"; i.reference = "MXR Bass Octave Deluxe";
    i.note = "Two different octaves below at once: Growl is the whole string turned over by a divider and speaks in the middle, Girth is a round tone of its lowest partials. "
             "Mid + lifts 400 or 850 Hz of the direct sound. Our own design after the published controls; how the two voices are made is ours.";
    i.params = { ten ("dry", "Dry", 7.0f), ten ("growl", "Growl", 5.0f), ten ("girth", "Girth", 5.0f), toggle ("mid", "Mid +", true), knob ("midgain", "Mid Gain", Unit::decibel, 0.0f, 14.0f, 5.0f),
                 pick ("midhertz", "Mid Frequency", { "400 Hz", "850 Hz" }, 0), level (-1.5f) };
    return i;
}

// ------------------------------------------------------------------------------------------
// Four Lines
class FourLines : public PitchBlock
{
public:
    enum { pSub, pString, pOctave, pSquare, pStart, pStop, pRate, pResonance, pAttack, pTrigger, pLevel, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); halver_.reset(); over_[0].reset(); over_[1].reset(); filter_.reset(); glide_.snap();
        for (auto* f : { &soft_[0], &soft_[1], &under_[0], &under_[1], &thin_ }) f->reset();
        block_.reset(); at_ = 1.0; swell_ = 1.0; wait_ = 0; size_ = 0.0; restart_ = false;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next(); tracker_.push (x); halver_.push (tracker_, x);
            if (tracker_.picked() && tracker_.picks().strength() > trigger_) { restart_ = true; }
            // Back to the start within three milliseconds, then on its way to the stop.
            if (restart_) { at_ -= back_; if (at_ <= 0.0) { at_ = 0.0; restart_ = false; swell_ = value (pAttack) > 1.0 ? 0.0 : 1.0; } }
            else at_ = std::min (1.0, at_ + step_);
            swell_ += (1.0 - swell_) * rise_;
            if (--wait_ <= 0)
            {
                wait_ = 8;
                const double f = std::exp2 (dsp::lerp (glide_.at (pStart), glide_.at (pStop), at_));
                filter_.set (std::min (f, 0.42 * fs()), 0.0092 * glide_.at (pResonance), 0.8);
                makeup_ = 1.0 + 0.010 * glide_.at (pResonance);
            }
            const double a = std::abs (x);
            size_ = a > size_ ? size_ + quick_ * (a - size_) : size_ * fall_;
            const double band = soft_[1].process (soft_[0].process (x).low).low, height = size_ + 1.0e-6;
            // Square: the string against its own middle line, at the height the string has.
            const double square = over_[0].process (band, [height] (double v) noexcept { const double u = 14.0 * v / height; return height * u / std::sqrt (1.0 + u * u); });
            // Octave: the string folded at its middle line.
            const double folded = block_.high (over_[1].process (1.5 * halver_.fundamental() + 0.15 * thin_.process (band).high, [] (double v) noexcept { return std::sqrt (v * v + 1.0e-10) - 1.0e-5; }));
            const double sub = 1.6 * under_[1].process (under_[0].process (halver_.fundamental() * halver_.side()).low).low;
            double y = glide_.at (pSub) * sub + glide_.at (pString) * x + glide_.at (pOctave) * 1.9 * folded + glide_.at (pSquare) * 0.5 * square;
            y = makeup_ * filter_.process (y * swell_);
            b.left[i] = b.right[i] = (float) (1.6 * glide_.at (pLevel) * y);
        }
        showVoiceDelay (0.0);
    }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::bass()); halver_.prepare (fs()); filter_.prepare (fs()); glide_.prepare (fs());
        for (auto& o : over_) o.setFactor (fs() > 100000.0 ? 2 : 4);
        for (auto& f : soft_) f.set (fs(), 900.0, 0.7071);
        for (auto& f : under_) f.set (fs(), 260.0, 0.7071);
        thin_.set (fs(), 30.0, 0.7071); block_.set (fs(), 35.0);
        back_ = 1.0 / (0.003 * fs()); quick_ = 1.0 - std::exp (-1.0 / (0.001 * fs())); fall_ = std::exp (-1.0 / (0.06 * fs()));
    }
    void changed (int) noexcept override
    {
        for (int p : { pSub, pString, pOctave, pSquare }) glide_[p].set (0.1 * value (p));
        glide_[pStart].set (std::log2 (value (pStart))); glide_[pStop].set (std::log2 (value (pStop))); glide_[pResonance].set (value (pResonance)); glide_[pLevel].set (gain (pLevel));
        step_ = 1000.0 / (value (pRate) * fs()); rise_ = 1.0 - std::exp (-1000.0 / (std::max (0.35 * value (pAttack), 0.05) * fs())); trigger_ = dsp::dbToGain (value (pTrigger));
    }
    Tracker tracker_;
    Halver halver_;
    dsp::Oversampler over_[2];
    dsp::Svf soft_[2], under_[2], thin_;
    dsp::OnePole block_;
    Ladder filter_;
    Glides<count> glide_;
    double at_ = 1.0, swell_ = 1.0, step_ = 0.001, back_ = 0.01, rise_ = 1.0, trigger_ = 0.01, size_ = 0.0, quick_ = 0.1, fall_ = 0.99, makeup_ = 1.0;
    int wait_ = 0;
    bool restart_ = false;
};

EffectInfo fourLines()
{
    EffectInfo i;
    i.id = "pitch.four-lines"; i.name = "Four Lines"; i.category = "Synth"; i.reference = "Electro-Harmonix Bass Micro Synthesizer";
    i.note = "Sub octave, string, octave above and square wave with a level each, made from the string itself, then a slow attack and a low-pass that travels from Start to Stop with every pick. "
             "Our own design after the published controls; the voices, the filter and all ranges are ours.";
    i.params = { ten ("sub", "Sub Octave", 5.0f), ten ("string", "String", 5.0f), ten ("octave", "Octave", 3.0f), ten ("square", "Square Wave", 6.0f),
                 dial ("start", "Start Frequency", Unit::hertz, 60.0f, 5000.0f, 1500.0f), dial ("stop", "Stop Frequency", Unit::hertz, 60.0f, 5000.0f, 170.0f),
                 dial ("rate", "Sweep Time", Unit::milliseconds, 30.0f, 5000.0f, 420.0f, true), percent ("resonance", "Resonance", 60.0f),
                 dial ("attack", "Attack Delay", Unit::milliseconds, 1.0f, 2000.0f, 1.0f, true), knob ("trigger", "Trigger", Unit::decibel, -60.0f, -12.0f, -42.0f), level (0.0f) };
    return i;
}

// ------------------------------------------------------------------------------------------
// Held Bass
class HeldBass : public PitchBlock
{
public:
    enum { pWave, pCutoff, pResonance, pSpeed, pEffect, pDirect, pMotion, pDepth, pHold, pType, pSens, pLevel, count };
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        note_.reset(); doors_.reset(); foot_.reset(); glide_.snap(); over_.reset(); for (auto& f : filter_) f.reset();
        phase_ = turn_ = 0.0; size_ = 0.0; env_ = 0.0; wait_ = 0; swayAt_ = 0.0; move_ = 0.0; typeMix_ = 1.0; type_ = whole (pType);
        for (int k = 0; k < 4; ++k) wave_[k] = whole (pWave) == k ? 1.0 : 0.0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next(); note_.push (x);
            const bool begins = doors_.next (note_);
            foot_.next (isOn (pHold), doors_.open(), note_, note_.level());
            const bool held = foot_.held(), gate = held || doors_.open();
            if (begins && ! held) env_ = 1.0;
            // Held: the oscillator only. The string is free, and what it does moves nothing.
            const double hz = held ? foot_.hertz() : note_.hertz(), goal = gate ? (held ? foot_.level() : note_.level() * note_.mute()) : 0.0;
            size_ += (goal > size_ ? up_ : down_) * (goal - size_);
            phase_ += hz / fs(); phase_ -= std::floor (phase_);
            for (int k = 0; k < 4; ++k) { const bool on = whole (pWave) == k; wave_[k] = std::clamp (wave_[k] + (on ? step_ : -step_), 0.0, 1.0); }
            double y = 0.0;
            if (wave_[0] > 0.0) y += wave_[0] * 1.05 * waves_->falling (hz, phase_);
            if (wave_[1] > 0.0) y += wave_[1] * 0.72 * waves_->pulse (hz, phase_, 0.5);
            if (wave_[2] > 0.0) y += wave_[2] * 0.85 * waves_->pulse (hz, phase_, 0.28 + 0.17 * std::sin (2.0 * kPi * turn_));
            if (wave_[3] > 0.0)
            {
                // The string bent to a square by itself; a held note cannot have it and gets the oscillator.
                const double top = std::max (note_.level(), 1.0e-5);
                const double bent = over_.process (x, [top] (double v) noexcept { const double u = 9.0 * v / top; return u / std::sqrt (1.0 + u * u); });
                y += wave_[3] * (held ? 0.72 * waves_->pulse (hz, phase_, 0.5) : 0.72 * bent);
            }
            turn_ += 0.9 / fs(); turn_ -= std::floor (turn_);
            y *= size_;
            env_ *= fade_;
            if (--wait_ <= 0)
            {
                wait_ = 8; swayAt_ += 8000.0 / (value (pSpeed) * fs()); swayAt_ -= std::floor (swayAt_);
                double move = 0.0;
                switch (whole (pMotion))
                {
                    case 0: move = env_; break;                                                       // Fall
                    case 1: move = 1.0 - env_; break;                                                 // Rise
                    case 2: move = 0.5 - 0.5 * std::cos (2.0 * kPi * swayAt_); break;                 // Sway
                    default: move = swayAt_ < 0.5 ? 1.0 : 0.0; break;                                 // Steps
                }
                move_ += 0.12 * (move - move_);
                const double f = std::clamp (glide_.at (pCutoff) * std::exp2 (0.04 * glide_.at (pDepth) * move_ + 0.3 * std::log2 (hz / 55.0)), 30.0, 0.4 * fs()), q = 0.7 + 0.12 * glide_.at (pResonance);
                filter_[0].set (fs(), f, q); filter_[1].set (fs(), 1.02 * f, 0.7071); trim_ = 1.0 / std::pow (q, 0.25); bandTrim_ = 2.4 / std::sqrt (q);
                }
            typeMix_ = std::clamp (typeMix_ + (type_ == whole (pType) ? step_ : -step_), 0.0, 1.0);
            if (typeMix_ <= 0.0) type_ = whole (pType);
            const auto o = filter_[0].process (y);
            y = smoothStep (typeMix_) * (type_ == 0 ? trim_ * filter_[1].process (o.low).low : bandTrim_ * o.band);
            const double g = glide_.at (pLevel), w = 1.15 * glide_.at (pEffect), d = glide_.at (pDirect);
            b.left[i] = (float) (g * (d * b.left[i] + w * y)); b.right[i] = (float) (g * (d * b.right[i] + w * y));
        }
        showVoiceDelay (whole (pWave) == 3 ? 0.0 : 2.0 * fs() / note_.hertz());
    }
    double tailSeconds() const noexcept override { return isOn (pHold) ? kHeldTail : 0.5; }

private:
    void setUp (int) override
    {
        note_.prepare (fs()); note_.setRange (NoteRange::bass()); note_.setLegato (true); waves_ = WaveTables::get (fs()); foot_.prepare (fs()); glide_.prepare (fs());
        over_.setFactor (fs() > 100000.0 ? 2 : 4); step_ = 1.0 / (0.01 * fs()); up_ = 1.0 - std::exp (-1.0 / (0.003 * fs())); down_ = 1.0 - std::exp (-1.0 / (0.02 * fs()));
    }
    void changed (int) noexcept override
    {
        for (int p : { pCutoff, pResonance, pDepth }) glide_[p].set (value (p));
        glide_[pEffect].set (share (pEffect)); glide_[pDirect].set (share (pDirect)); glide_[pLevel].set (gain (pLevel));
        fade_ = std::exp (-1000.0 / (0.6 * value (pSpeed) * fs()));
        const double open = -24.0 - 0.36 * value (pSens); doors_.set (open, open - 14.0); note_.setThreshold (2.0 * doors_.closing());
    }
    Follower note_;
    TwoDoors doors_;
    FootHold foot_;
    std::shared_ptr<const WaveTables> waves_;
    dsp::Oversampler over_;
    dsp::Svf filter_[2];
    Glides<count> glide_;
    double wave_[4] {}, phase_ = 0.0, turn_ = 0.0, size_ = 0.0, env_ = 0.0, move_ = 0.0, fade_ = 0.999, swayAt_ = 0.0, step_ = 0.01, up_ = 0.1, down_ = 0.1, trim_ = 1.0, bandTrim_ = 1.0, typeMix_ = 1.0;
    int wait_ = 0, type_ = 0;
};

EffectInfo heldBass()
{
    EffectInfo i;
    i.id = "pitch.held-bass"; i.name = "Held Bass"; i.category = "Synth"; i.reference = "BOSS SYB-5 Bass Synthesizer";
    i.note = "One wave under a filter that falls, rises, sways or steps. While Hold is pressed the note stays, and the bass plays over it; let go, the synthesizer follows the string again. Cutoff is meant for a "
             "pedal. Our own design after the published functions; ranges and curves are ours. The bent-string wave plays chords as well, but cannot be held: a held note is always the oscillator.";
    i.params = { pick ("wave", "Wave", { "Saw", "Square", "Pulse", "Bent String" }, 0), dial ("cutoff", "Cutoff", Unit::hertz, 50.0f, 5000.0f, 260.0f), percent ("resonance", "Resonance", 50.0f),
                 dial ("speed", "Decay / Rate", Unit::milliseconds, 40.0f, 4000.0f, 450.0f, true), percent ("effect", "Effect", 90.0f), percent ("direct", "Direct", 50.0f),
                 pick ("motion", "Motion", { "Fall", "Rise", "Sway", "Steps" }, 0), percent ("depth", "Depth", 65.0f), toggle ("hold", "Hold", false), pick ("type", "Filter", { "Low-pass", "Band-pass" }, 0),
                 percent ("sens", "Sensitivity", 60.0f), level (0.0f) };
    return i;
}
// ------------------------------------------------------------------------------------------
// Four Paths
class FourPaths : public PitchBlock
{
public:
    enum { pMorph, pCutoff, pSweep, pDecay, pSteps, pRate, pResonance, pDirect, pSynth, pTouch, pLevel, pFirst };
    enum { oWave, oPitch, oLevel, oFilter, perVoice };
    static constexpr int kVoices = 4, count = pFirst + kVoices * perVoice;
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        note_.reset(); doors_.reset(); glide_.snap(); move_.reset(); size_ = vel_ = 0.0; clock_ = 0.0; step_ = 0; bend_ = 0.0; wait_ = 0; dice_ = dsp::Noise (0x4C4u); random_ = 0.0;
        for (int k = 0; k < kVoices; ++k) { Voice& v = voice_[k]; v.phase = 0.0; v.there = 1.0; v.filter.reset(); v.wave = whole (at (k, oWave)); v.kind = whole (at (k, oFilter)); }
        tune();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            glide_.next(); note_.push (x);
            if (doors_.next (note_)) { vel_ = 0.0; move_.start(); clock_ = 0.0; step_ = 0; }
            if (doors_.open() && note_.sinceStart() < settle_) vel_ = std::max (vel_, note_.level());
            const double goal = doors_.open() ? note_.level() * note_.mute() : 0.0;
            size_ += (goal > size_ ? up_ : down_) * (goal - size_);
            env_ = move_.next (doors_.open());
            // The pattern moves the third and the fourth voice, in time with the pick that began it.
            clock_ += 1000.0 / (value (pRate) * fs());
            if (clock_ >= 1.0) { clock_ -= std::floor (clock_); step_ = (step_ + 1) & 7; random_ = std::floor (0.5 * (1.0 + dice_.next()) * 7.99); }
            const double leap = pattern(); bend_ += fast_ * (leap - bend_);
            if (--wait_ <= 0) { wait_ = 8; tune(); }
            const double hz = note_.hertz(), morph = glide_.at (pMorph);
            const double pair[2] { std::cos (0.5 * kPi * morph), std::sin (0.5 * kPi * morph) };
            double left = 0.0, right = 0.0;
            for (int k = 0; k < kVoices; ++k)
            {
                Voice& v = voice_[k];
                const bool same = v.wave == whole (at (k, oWave)) && v.kind == whole (at (k, oFilter));
                v.there = std::clamp (v.there + (same ? fade_ : -fade_), 0.0, 1.0);
                if (! same && v.there <= 0.0) { v.wave = whole (at (k, oWave)); v.kind = whole (at (k, oFilter)); v.filter.reset(); }
                const double f = std::min (hz * v.ratio * (k >= 2 ? std::exp2 (bend_ / 12.0) : 1.0), 0.4 * fs());
                double y = 0.0;
                switch (v.wave)
                {
                    case 0: y = x / std::max (size_, 0.02); break;                              // the string itself
                    case 1: y = 1.05 * waves_->falling (f, v.phase); break;
                    case 2: y = 0.75 * waves_->pulse (f, v.phase, 0.5); break;
                    case 3: y = 1.1 * waves_->triangle (f, v.phase, 0.5); break;
                    default: y = std::sin (2.0 * kPi * v.phase); break;
                }
                v.phase += f / fs(); v.phase -= std::floor (v.phase);
                if (v.kind > 0) { const auto o = v.filter.process (y); y = v.kind == 1 ? o.low : (v.kind == 2 ? 2.4 * o.band / q_ : o.high); y *= trim_; }
                y *= smoothStep (v.there) * glide_.at (at (k, oLevel)) * pair[k >> 1];
                // The first pair stands in the middle, the second one to the sides.
                left += y * (k == 2 ? 1.15 : (k == 3 ? 0.55 : 0.85)); right += y * (k == 3 ? 1.15 : (k == 2 ? 0.55 : 0.85));
            }
            const double g = glide_.at (pLevel), w = 0.95 * glide_.at (pSynth) * size_, d = glide_.at (pDirect);
            b.left[i] = (float) (g * (d * b.left[i] + w * left)); b.right[i] = (float) (g * (d * b.right[i] + w * right));
        }
        showVoiceDelay (2.0 * fs() / note_.hertz());
    }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    struct Voice { double phase = 0.0, there = 1.0, ratio = 1.0; dsp::Svf filter; int wave = 0, kind = 0; };
    static constexpr int at (int voice, int which) noexcept { return pFirst + voice * perVoice + which; }
    double pattern() const noexcept
    {
        constexpr double lists[5][8] { { 0, 12, 0, 12, 0, 12, 0, 12 }, { 0, 7, 12, 7, 0, 7, 12, 19 }, { 0, 3, 7, 12, 7, 3, 0, -5 }, { 0, 4, 7, 12, 7, 4, 0, -5 }, { 0, 0, 12, 0, -12, 0, 7, 0 } };
        constexpr double five[8] { 0, 3, 5, 7, 10, 12, -2, -5 };
        const int p = whole (pSteps);
        return p == 0 ? 0.0 : (p <= 5 ? lists[p - 1][step_] : (step_ == 0 ? 0.0 : five[(size_t) random_ & 7u]));
    }
    void tune() noexcept
    {
        const double strength = 1.0 + share (pTouch) * std::clamp (0.45 * std::log2 (std::max (vel_, 1.0e-4) / 0.16), -1.0, 0.8), key = 0.4 * std::log2 (note_.hertz() / 55.0);
        q_ = 0.75 + 0.085 * glide_.at (pResonance); trim_ = 1.0 / std::pow (q_, 0.22);
        for (int k = 0; k < kVoices; ++k)
        {
            // The filters of a pair move against each other's timing: the later voices open a little less.
            const double hz = glide_.at (pCutoff) * std::exp2 (0.045 * glide_.at (pSweep) * env_ * strength * (1.0 - 0.12 * k) + key + (voice_[k].kind == 2 ? 0.6 : 0.0));
            voice_[k].filter.set (fs(), std::clamp (hz, 30.0, 0.4 * fs()), q_);
        }
    }
    void setUp (int) override
    {
        note_.prepare (fs()); note_.setRange (NoteRange::bass()); note_.setLegato (true); waves_ = WaveTables::get (fs()); glide_.prepare (fs()); move_.prepare (fs()); doors_.set (-46.0, -58.0); note_.setThreshold (2.0 * doors_.closing());
        up_ = 1.0 - std::exp (-1.0 / (0.004 * fs())); down_ = 1.0 - std::exp (-1.0 / (0.03 * fs())); fade_ = 1.0 / (0.008 * fs()); fast_ = 1.0 - std::exp (-1.0 / (0.002 * fs())); settle_ = (int) (0.06 * fs());
    }
    void changed (int i) noexcept override
    {
        glide_[pMorph].set (share (pMorph)); glide_[pCutoff].set (value (pCutoff)); glide_[pSweep].set (value (pSweep)); glide_[pResonance].set (value (pResonance)); glide_[pDirect].set (share (pDirect)); glide_[pSynth].set (share (pSynth)); glide_[pLevel].set (gain (pLevel));
        if (i == pDecay) move_.set (2.0, value (pDecay), 0.05, 60.0);
        for (int k = 0; k < kVoices; ++k) { glide_[at (k, oLevel)].set (share (at (k, oLevel))); voice_[k].ratio = ratioOf (whole (at (k, oPitch)) + (k == 1 ? 0.07 : (k == 3 ? -0.06 : 0.0))); }
    }
    Follower note_;
    TwoDoors doors_;
    std::shared_ptr<const WaveTables> waves_;
    Contour move_;
    Voice voice_[kVoices];
    Glides<count> glide_;
    dsp::Noise dice_;
    double size_ = 0.0, vel_ = 0.0, env_ = 0.0, clock_ = 0.0, bend_ = 0.0, random_ = 0.0, q_ = 1.0, trim_ = 1.0, up_ = 0.1, down_ = 0.1, fade_ = 0.01, fast_ = 0.1;
    int step_ = 0, wait_ = 0, settle_ = 2880;
};

EffectInfo fourPaths()
{
    EffectInfo i;
    i.id = "pitch.four-paths"; i.name = "Four Paths"; i.category = "Synth"; i.reference = "Source Audio C4 Synth";
    i.note = "Four voices, each with a source, a pitch, a level and a filter of its own. Morph goes from the first pair to the second at one loudness and is meant for a pedal; a pattern of eight steps moves the second pair and starts with the pick. "
             "Our own design after the published structure; patterns, filters and ranges are ours.";
    i.params = { percent ("morph", "Morph", 40.0f), dial ("cutoff", "Cutoff", Unit::hertz, 40.0f, 6000.0f, 240.0f), knob ("sweep", "Sweep", Unit::percent, -100.0f, 100.0f, 65.0f), dial ("decay", "Decay", Unit::milliseconds, 20.0f, 4000.0f, 420.0f, true),
                 pick ("steps", "Pattern", { "Off", "Octaves", "Fifths", "Minor", "Major", "Bounce", "Random" }, 1), dial ("rate", "Step Time", Unit::milliseconds, 40.0f, 1000.0f, 125.0f, true), percent ("resonance", "Resonance", 45.0f), percent ("direct", "Direct", 40.0f),
                 percent ("synth", "Synth", 100.0f), percent ("touch", "Touch", 50.0f), level (0.0f) };
    const int waves[] { 1, 2, 1, 4 }, kinds[] { 1, 1, 2, 0 }; const float pitches[] { 0, -12, 12, 12 }, levels[] { 80, 60, 85, 60 };
    for (int k = 0; k < 4; ++k)
    {
        const std::string n = std::to_string (k + 1);
        i.params.push_back (pick ("wave" + n, "Source " + n, { "String", "Saw", "Square", "Triangle", "Sine" }, waves[k]));
        i.params.push_back (knob ("pitch" + n, "Pitch " + n, Unit::semitones, -24.0f, 24.0f, pitches[k]));
        i.params.push_back (percent ("level" + n, "Level " + n, levels[k]));
        i.params.push_back (pick ("filter" + n, "Filter " + n, { "Open", "Low-pass", "Band-pass", "High-pass" }, kinds[k]));
    }
    return i;
}
} // namespace

void addBassSynths (Registry& r)
{
    addBlock<DeepPulse> (r, deepPulse());
    addBlock<UpperBand> (r, upperBand());
    addBlock<LowFloor> (r, lowFloor());
    addBlock<TwinSub> (r, twinSub());
    addBlock<FourLines> (r, fourLines());
    addBlock<HeldBass> (r, heldBass());
    addBlock<FourPaths> (r, fourPaths());
}
} // namespace mr::pitch
