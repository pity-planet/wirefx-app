// A guitar that becomes a synthesizer: chords, single notes or an arpeggio, and the
// synthesizer's filter, ring modulator and echo for the plain string as well.
#include "Boutique.h"
#include "ChordFinder.h"
#include "SynthBlock.h"

namespace mr::pitch
{
namespace operatorsynth
{
enum Param : int
{
    pPitch, pFilter, pMix, pSustain, pFilterEnv, pModulation, pMode, pWave, pPortamento, pFilterType, pDelayLevel,
    pRing, pResonance, pFeedback, pTime, pStep, pEnvelope, pLevel, numParams
};
enum Mode : int { mPoly, mMono, mArp, mDry };

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.night-operator";
    i.name = "Night Operator";
    i.category = "Synth";
    i.reference = "Meris Enzo";
    i.method = Method::behavioural;
    i.note = "Turns chords, single notes or an arpeggio of the held chord into two oscillators per note with filter, envelope, "
             "glide, ring modulation and a stereo echo. Our own design after the published controls and modes; the note "
             "detection, ranges and curves are ours.";
    i.params = {
        knob ("pitch", "Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("filter", "Filter", Unit::percent, 0.0f, 100.0f, 42.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("sustain", "Sustain", Unit::percent, 0.0f, 100.0f, 55.0f),
        knob ("filterEnv", "Filter Envelope", Unit::percent, -100.0f, 100.0f, 65.0f),
        knob ("modulation", "Modulation", Unit::percent, 0.0f, 100.0f, 35.0f),
        pick ("mode", "Mode", { "Poly", "Mono", "Arp", "Dry" }, 0),
        pick ("wave", "Wave", { "Saw", "Square" }, 0),
        knob ("portamento", "Portamento", Unit::milliseconds, 0.0f, 2000.0f, 0.0f, 0.3f),
        pick ("filterType", "Filter Type", { "Ladder", "Low-pass", "Band-pass", "High-pass" }, 0),
        knob ("delayLevel", "Delay Level", Unit::percent, 0.0f, 100.0f, 25.0f),
        knob ("ring", "Ring Mod", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("resonance", "Resonance", Unit::percent, 0.0f, 100.0f, 45.0f),
        knob ("feedback", "Delay Feedback", Unit::percent, 0.0f, 100.0f, 35.0f),
        knob ("time", "Delay Time", Unit::milliseconds, 40.0f, 1500.0f, 375.0f, 0.5f, true),
        knob ("step", "Arp Step", Unit::milliseconds, 40.0f, 1000.0f, 125.0f, 0.5f, true),
        pick ("envelope", "Envelope", { "Triggered", "Follower" }, 0),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 2.5f),
    };
    return i;
}

class NightOperator : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        mode_ = whole (pMode); type_ = whole (pFilterType); there_ = 1.0;
        shifter_.setSpeed (ratioOf (whole (pPitch)));
        restart();
        for (auto& e : echo_) e.reset();
        back_[0] = back_[1] = 0.0;
        for (auto* g : { &mix_, &level_, &cut_, &wave_, &echoes_, &feedback_, &ring_, &sing_ }) g->snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            // Another mode or filter comes in silence, the echo goes on.
            const bool same = mode_ == whole (pMode) && type_ == whole (pFilterType);
            there_ = std::clamp (there_ + (same ? fade_ : -fade_), 0.0, 1.0);
            if (! same && there_ <= 0.0) { mode_ = whole (pMode); type_ = whole (pFilterType); restart(); }

            if (picks_.push (x)) due_ = (int) (0.06 * fs());
            if (due_ > 0 && --due_ == 0) strike();
            double l = 0.0, r = 0.0;
            if (mode_ == mDry)
            {
                if (due_ > 0) { due_ = 0; strike(); }
                power_ += calm_ * (x * x - power_);
                loud_ = std::sqrt (2.0 * power_);
                l = r = x;
                shifter_.process (l, r, false);
                r = l *= 0.9;
            }
            else
            {
                if (mode_ == mMono) single (x); else chord (x);
                if (--turn_ <= 0) { turn_ = kTurn; tune(); }
                sound (l, r);
            }
            filter (l, r);
            const double ring = ring_.next();
            if (ring > 0.0)
            {
                const double c = std::sin (2.0 * kPi * carrier_.next (lead_ * 1.4142, fs()));
                l += ring * (1.5 * l * c - l); r += ring * (1.5 * r * c - r);
            }
            const double g = smoothStep (there_);
            l = roundOff (g * l); r = roundOff (g * r);
            // Two echoes that throw each other the ball.
            const double fb = feedback_.next(), e = echoes_.next();
            const double a = echo_[0].process (roundOff (0.7 * (l + r) + fb * back_[1])), c = echo_[1].process (a);
            back_[1] = c;
            l += e * a; r += e * c;

            const double m = mix_.next(), out = level_.next();
            b.left[i]  = (float) (out * ((1.0 - m) * b.left[i]  + m * l));
            b.right[i] = (float) (out * ((1.0 - m) * b.right[i] + m * r));
        }
        showVoiceDelay (mode_ == mDry ? shifter_.latency() : (mode_ == mMono ? 2.0 * fs() / 110.0 : 0.045 * fs()));
    }
    double tailSeconds() const noexcept override
    {
        const double loop = 0.95 * share (pFeedback), echo = share (pDelayLevel) > 0.0 ? 0.002 * value (pTime) * (1.0 + (loop > 0.01 ? 6.91 / -std::log (loop) : 0.0)) : 0.0;
        return 0.3 + 1.2 * ringSeconds() + echo;
    }

private:
    static constexpr int kTurn = 16;
    struct Voice { double note = 6.78, goal = 6.78, held = 0.0, amp = 0.0, hertz = 110.0; Phase a, b; int born = 0; bool on = false; };

    double ringSeconds() const noexcept { return 0.08 * std::pow (300.0, share (pSustain)); }   // to -60 dB
    void strike() noexcept { due_ = 0; if (envelope_ < 0.7) rising_ = true; else envelope_ = 1.0; }

    void restart() noexcept
    {
        finder_.reset(); follower_.reset(); picks_.reset(); shifter_.reset();
        for (auto& f : ladder_) f.reset();
        for (auto& f : svf_) f.reset();
        for (auto& v : voices_) v = Voice {};
        carrier_ = {}; vibrato_.reset();
        last_ = 6.78; lead_ = 110.0; loud_ = envelope_ = power_ = held_ = slide_ = 0.0; rising_ = started_ = false; due_ = 0; phase_ = 3;
        turn_ = 0; clock_ = 0.0; at_ = -1; numChord_ = 0;
    }
    void start (Voice& v, double note) noexcept
    {
        v.goal = note;
        v.note = value (pPortamento) > 0.5 && last_ > 0.0 && started_ ? last_ : note;
        last_ = note; started_ = true;
        strike();
    }
    void chord (double x) noexcept
    {
        const bool fresh = finder_.push (x);
        loud_ = finder_.level();
        const auto& notes = finder_.notes();
        if (mode_ == mPoly)
        {
            for (size_t k = 0; k < voices_.size(); ++k)
            {
                Voice& v = voices_[k];
                const auto& n = notes[k];
                if (fresh)
                {
                    if (n.on && n.born != v.born) { v.born = n.born; start (v, std::log2 (n.hertz)); }
                    if (n.on) v.goal = std::log2 (n.hertz);
                    v.on = n.on;
                }
                hold (v, v.on ? n.share * loud_ : 0.0);
            }
            return;
        }
        // Arpeggio: the notes that sounded last, from the lowest to the highest.
        if (fresh)
        {
            std::array<double, ChordFinder::kSlots> now {};
            int number = 0;
            for (const auto& n : notes) if (n.on) now[(size_t) number++] = std::log2 (n.hertz);
            if (number > 0) { std::sort (now.begin(), now.begin() + number); if (numChord_ == 0) { clock_ = 1.0; at_ = -1; } chord_ = now; numChord_ = number; }
        }
        held_ = std::max (numChord_ > 0 ? loud_ : 0.0, held_ * keep_);
        if (held_ < 1.0e-4) numChord_ = 0;
        clock_ += 1000.0 / (value (pStep) * fs());
        Voice& v = voices_[0];
        if (clock_ >= 1.0 && numChord_ > 0)
        {
            clock_ -= std::floor (clock_);
            const int octaves = numChord_ == 1 ? 3 : (numChord_ == 2 ? 2 : 1);
            at_ = (at_ + 1) % (numChord_ * octaves);
            start (v, chord_[(size_t) (at_ % numChord_)] + at_ / numChord_);
            v.held = 1.15 * held_;
        }
        if (clock_ > 0.72) v.held *= quick_;
        v.amp += rise_ * (v.held - v.amp);
    }
    void single (double x) noexcept
    {
        follower_.push (x);
        Voice& v = voices_[0];
        if (follower_.started()) { v.goal = std::log2 (follower_.hertz()); start (v, v.goal); }
        if (follower_.gate() && follower_.tracker().sure()) v.goal = std::log2 (follower_.tracker().hertz());
        loud_ = follower_.gate() ? follower_.level() : 0.0;
        hold (v, 1.1 * loud_);
    }
    // Never faster down than the sustain allows.
    void hold (Voice& v, double level) noexcept
    {
        v.held = std::max (level, v.held * keep_);
        if (v.held < 1.0e-6) v.held = 0.0;
        v.amp += rise_ * (v.held - v.amp);
    }
    void tune() noexcept
    {
        const double depth = share (pModulation), glide = value (pPortamento) > 0.5 ? 1.0 - std::exp (-2302.6 * kTurn / (value (pPortamento) * fs())) : 1.0;
        vibrato_.advance (5.2 * kTurn, fs());
        const double sway = 0.022 * std::max (0.0, depth - 0.35) * vibrato_.sine();
        bend_ = ratioOf (whole (pPitch));
        spread_ = 0.0022 + 0.011 * depth;
        double most = 0.0;
        for (auto& v : voices_)
        {
            v.note += glide * (v.goal - v.note);
            v.hertz = std::exp2 (v.note + sway) * bend_;
            if (v.amp > most) { most = v.amp; lead_ = v.hertz; }
        }
    }
    double wave (double hz, double p, double square) const noexcept
    {
        if (square <= 0.0) return waves_->falling (hz, p);
        const double q = 0.8 * waves_->pulse (hz, p, 0.42);
        return square >= 1.0 ? q : dsp::lerp (waves_->falling (hz, p), q, square);
    }
    void sound (double& l, double& r) noexcept
    {
        const double square = wave_.next();
        for (auto& v : voices_)
        {
            if (v.amp < 2.0e-5) continue;
            // The single voice has its second oscillator an octave down.
            const double f = v.hertz * (1.0 - spread_), g = v.hertz * (1.0 + spread_) * (mode_ == mMono ? 0.5 : 1.0);
            const double p = v.amp * wave (f, v.a.next (f, fs()), square), q = v.amp * wave (g, v.b.next (g, fs()), square);
            l += 0.85 * p + 0.40 * q; r += 0.40 * p + 0.85 * q;
        }
    }
    void filter (double& l, double& r) noexcept
    {
        if (rising_) { envelope_ += rise_ * (1.15 - envelope_); if (envelope_ >= 1.0) { envelope_ = 1.0; rising_ = false; } }
        else envelope_ *= decay_;
        const double follow = std::clamp ((dsp::gainToDb (loud_) + 48.0) / 36.0, 0.0, 1.0);
        const double shape = whole (pEnvelope) == 0 ? envelope_ : follow;
        const double cut = cut_.next(), q = sing_.next();
        slide_ += rise_ * (4.2 * share (pFilterEnv) * shape - slide_);
        if ((++phase_ & 3) == 0)
        {
            const double hz = std::clamp (std::exp2 (cut + slide_), 30.0, std::min (18000.0, 0.42 * fs()));
            if (type_ == 0) for (auto& f : ladder_) f.set (hz, 0.95 * q, 1.0);
            else            for (auto& f : svf_) f.set (fs(), hz, 0.6 + 9.0 * q * q);
        }
        if (type_ == 0)
        {
            const double g = 1.0 + 1.6 * q;
            l = ladder_[0].process (g * l); r = ladder_[1].process (g * r);
            return;
        }
        const auto a = svf_[0].process (l), c = svf_[1].process (r);
        if (type_ == 1)      { l = a.low;  r = c.low; }
        else if (type_ == 2) { l = 1.6 * a.band; r = 1.6 * c.band; }
        else                 { l = a.high; r = c.high; }
        const double g = 1.0 / (1.0 + 1.5 * q * q);
        l *= g; r *= g;
    }

    void setUp (int) override
    {
        finder_.prepare (fs()); follower_.prepare (fs()); picks_.prepare (fs()); shifter_.prepare (fs(), false);
        shifter_.setTracking (PolyShifter::Tracking::fast);
        follower_.setLegato (true);
        waves_ = WaveTables::get (fs());
        for (auto& f : ladder_) f.prepare (fs());
        for (auto& e : echo_) e.prepare (fs(), 1500.0);
        for (auto* g : { &mix_, &level_, &cut_, &wave_, &echoes_, &feedback_, &ring_, &sing_ }) g->prepare (fs(), 10.0);
        rise_ = 1.0 - std::exp (-1.0 / (0.004 * fs())); decay_ = std::exp (-1.0 / (0.32 * fs())); calm_ = 1.0 - std::exp (-1.0 / (0.01 * fs()));
        quick_ = std::exp (-1.0 / (0.012 * fs())); fade_ = 1.0 / (0.008 * fs());
    }
    void changed (int) noexcept override
    {
        mix_.set (share (pMix)); level_.set (gain (pLevel)); cut_.set (std::log2 (90.0) + 7.0 * share (pFilter));
        wave_.set (whole (pWave)); echoes_.set (share (pDelayLevel)); feedback_.set (0.95 * share (pFeedback)); ring_.set (share (pRing)); sing_.set (share (pResonance));
        for (auto& e : echo_) e.setSamples (0.001 * value (pTime) * fs());
        shifter_.setSpeed (ratioOf (whole (pPitch)));
        keep_ = std::exp (-6.91 / (ringSeconds() * fs()));
    }

    ChordFinder finder_;
    Follower follower_;
    PickDetector picks_;
    PolyShifter shifter_;
    std::shared_ptr<const WaveTables> waves_;
    std::array<Voice, ChordFinder::kSlots> voices_;
    std::array<Ladder, 2> ladder_;
    std::array<dsp::Svf, 2> svf_;
    std::array<FadeDelay, 2> echo_;
    std::array<double, ChordFinder::kSlots> chord_ {};
    Glide mix_, level_, cut_, wave_, echoes_, feedback_, ring_, sing_;
    Phase carrier_;
    Sway vibrato_;
    double back_[2] {};
    double last_ = 6.78, lead_ = 110.0, loud_ = 0.0, envelope_ = 0.0, slide_ = 0.0, power_ = 0.0, held_ = 0.0, clock_ = 0.0, bend_ = 1.0, spread_ = 0.003;
    double keep_ = 0.999, rise_ = 0.01, decay_ = 0.999, calm_ = 0.01, quick_ = 0.99, fade_ = 0.01, there_ = 1.0;
    int mode_ = 0, type_ = 0, due_ = 0, turn_ = 0, at_ = -1, numChord_ = 0;
    unsigned phase_ = 0;
    bool rising_ = false, started_ = false;
};
} // namespace operatorsynth

void addNightOperator (Registry& r) { addBlock<operatorsynth::NightOperator> (r, operatorsynth::info()); }
} // namespace mr::pitch
