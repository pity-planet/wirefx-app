// Night Whisper and Tin Voice: the mouth is the singer's, the vocal cords are replaced,
// by breath in the one and by a strict pulse in the other. Consonants keep their own
// sound in both.
#include "SourceFilter.h"
#include "VoiceBlocks.h"
#include "VoiceEngine.h"

namespace mr::vocal
{
namespace
{
// --- what both have in common ---------------------------------------------------------
class OtherCords : public ParamBlock
{
public:
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) final
    {
        fs_ = sampleRate;
        hiss_.prepare (fs_);
        soft_ = onePole (3.0, fs_);
        for (auto& m : mouth_) m.prepare (fs_);
        amount_.prepare (fs_, 15.0); level_.prepare (fs_, 15.0);
        setUp();
        updateAll();
        reset();
    }
    void reset() noexcept final
    {
        hiss_.reset(); twin_.reset(); amount_.snap(); level_.snap();
        share_ = shareNow();
        for (auto& m : mouth_) m.reset();
        h_ = 0.0;
        clear();
        shown_.show (0.0);
    }

    void process (Block& b) noexcept final
    {
        const int sides = twin_.sides (b, [this] { hiss_.part(); mouth_[1] = mouth_[0]; part(); });
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            h_ += soft_ * (hiss_.process (x, sides) - h_);
            // Two sounds that have nothing in common: their powers add up to that of the
            // voice, wherever the dial stands.
            if (amount_.moving()) { amount_.next(); share_ = shareNow(); }
            const double part = share_ * (1.0 - h_), own = std::sqrt (1.0 - part), other = std::sqrt (part), source = tick();
            const double g = level_.next() * (h_ > 0.0 ? gainOf (h_ * consonants_) : 1.0);
            double y[2];
            for (int s = 0; s < sides; ++s)
            {
                SourceFilter& mouth = mouth_[(size_t) s];
                mouth.listen (x[s]);
                y[s] = audible (g * (own * x[s] + other * finish (s, mouth.speak (source), x[s])));
            }
            b.left[i] = (float) y[0]; b.right[i] = (float) y[sides - 1];
        }
        shown_.show (h_);
    }

    int numReadouts() const noexcept final               { return 1; }
    const char* readoutName (int) const noexcept final   { return "Hiss, 0 to 1"; }
    float readout (int) const noexcept final             { return shown_.read(); }

protected:
    virtual void setUp() = 0;
    virtual void clear() noexcept = 0;
    virtual void part() noexcept {}                                         // copies what finish() keeps for side 0 to side 1
    virtual double tick() noexcept = 0;                                     // the new source, rms 1
    virtual double finish (int, double y, double) noexcept { return y; }    // side, new voice, sound it was made from

    // The dial glides as an angle: the root of a share would leave 0 with a jerk.
    void setAmount (double percent) noexcept { amount_.set (std::asin (std::sqrt (0.01 * percent))); }

    double fs_ = 48000.0, consonants_ = 0.0;                                // dB
    std::array<SourceFilter, 2> mouth_;
    Ease level_;

private:
    double shareNow() const noexcept { const double s = std::sin (amount_.value()); return s * s; }

    Ease amount_;
    double share_ = 1.0;                                                    // of the power that is the new voice
    double soft_ = 1.0, h_ = 0.0;
    HissDetector hiss_;
    Twin twin_;
    Readout shown_;
};

// --- breath ---------------------------------------------------------------------------
// First-order tilt (g s + w) / (s + g w): 1 / g in the lows, g in the highs, 1 at the corner.
struct Tilt
{
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, z = 0.0;
    void set (double fs, double hz, double g) noexcept
    {
        const double w = std::tan (kPi * hz / fs), n = 1.0 / (1.0 + g * w);
        b0 = (g + w) * n; b1 = (w - g) * n; a1 = (g * w - 1.0) * n;
    }
    double process (double x) noexcept { const double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
};

class Whisper final : public OtherCords
{
public:
    enum Param { whisper, brightness, smear, lowCut, consonants, level };
    using OtherCords::OtherCords;
    double tailSeconds() const noexcept override { return 0.05 + 0.0098 * value (smear); }

private:
    void setUp() override { corner_.prepare (fs_ / kControlStep, 15.0); }
    void clear() noexcept override
    {
        noise_ = dsp::Noise (0xB4EA7Bu);
        cut_.reset(); tilt_.z = 0.0; corner_.snap(); clock_ = 0;
        cut_.set (fs_, std::exp (corner_.value()), kButterworth);
    }
    double tick() noexcept override
    {
        if (clock_ == 0 && corner_.moving()) cut_.set (fs_, std::exp (corner_.next()), kButterworth);
        clock_ = (clock_ + 1) % kControlStep;
        return tilt_.process (cut_.process (std::sqrt (3.0) * noise_.next()).high);
    }
    void update (int index) noexcept override
    {
        switch (index)
        {
            case whisper:    setAmount (value (whisper)); break;
            case brightness: tilt_.set (fs_, 1500.0, gainOf (0.06 * value (brightness))); break;
            case smear:      for (auto& m : mouth_) m.setGlide (value (smear)); break;
            case lowCut:     corner_.set (std::log (value (lowCut))); break;
            case consonants: consonants_ = value (consonants); break;
            case level:      level_.set (gainOf (value (level))); break;
            default: break;
        }
    }

    dsp::Noise noise_;
    dsp::Svf cut_;                          // on the breath only: it has no chest tone
    Tilt tilt_;
    Ease corner_;                           // logarithm of the frequency
    int clock_ = 0;
};

// --- pulses ------------------------------------------------------------------------------
// A band-limited pulse train: every pulse is a short windowed sinc at its exact place
// between two samples, so nothing folds back. Flat up to 0.42 of the sample rate and
// as strong there as white noise of rms 1.
class PulseTrain
{
public:
    void reset (double phase) noexcept { ahead_.fill (0.0); at_ = 0; phase_ = phase; sign_ = 1.0; }
    void set (double pulsesPerSample, bool alternating) noexcept { step_ = pulsesPerSample; height_ = 1.0 / std::sqrt (step_); alternating_ = alternating; }
    double next() noexcept
    {
        phase_ += step_;
        if (phase_ >= 1.0) { phase_ -= 1.0; add (phase_ / step_); if (alternating_) sign_ = -sign_; }
        // Pulses that all point upwards have an offset, one that is known.
        const double y = ahead_[at_] - (alternating_ ? 0.0 : height_ * step_);
        ahead_[at_] = 0.0;
        at_ = (at_ + 1) & (kLength - 1);
        return y;
    }

private:
    static constexpr size_t kLength = 64;
    static constexpr int kHalf = 16;
    // `ago`: 0 .. 1 samples before the newest one.
    void add (double ago) noexcept
    {
        constexpr double band = 0.9;        // of half the sample rate
        for (int i = 0; i < 2 * kHalf; ++i)
        {
            const double t = i - kHalf + ago, u = t / kHalf;
            if (u <= -1.0 || u >= 1.0) continue;
            const double sinc = std::abs (t) < 1.0e-9 ? band : std::sin (kPi * band * t) / (kPi * t);
            const double window = 0.42 + 0.5 * std::cos (kPi * u) + 0.08 * std::cos (2.0 * kPi * u);
            ahead_[(at_ + (size_t) i) & (kLength - 1)] += sign_ * height_ * sinc * window;
        }
    }
    std::array<double, kLength> ahead_ {};
    size_t at_ = 0;
    double phase_ = 0.0, step_ = 0.002, height_ = 1.0, sign_ = 1.0;
    bool alternating_ = false;
};

class Robot final : public OtherCords
{
public:
    enum Param { note, octave, voice, metal, steps, robot, consonants, level };
    enum Voice { buzz, hollow, twoTone, chatter };
    using OtherCords::OtherCords;
    double tailSeconds() const noexcept override           // until the comb has lost 60 dB
    {
        const double back = 0.009 * value (metal);
        return 0.05 + (back > 0.001 ? std::log (1000.0) / -std::log (back) * (delay_ + 1.0) / fs_ : 0.0);
    }

private:
    void setUp() override
    {
        for (auto& c : comb_) c.prepare ((int) (fs_ / (3.5 * 30.0)) + 8);
        for (auto& m : match_) m.prepare (fs_, 60.0, 4.0);
        slow_ = onePole (200.0, fs_); quick_ = onePole (30.0, fs_);
        blend_.prepare (fs_, 15.0); feedback_.prepare (fs_, 15.0); second_.prepare (fs_, 10.0);
    }
    void clear() noexcept override
    {
        for (auto& c : comb_) c.reset();
        for (auto& m : match_) m.reset();
        gain_ = { 1.0, 1.0 };
        blend_.snap(); feedback_.snap(); second_.snap();
        first_.reset (0.0); fifth_.reset (0.5);
        untilStep_ = 0.0;
    }
    void part() noexcept override { comb_[1] = comb_[0]; match_[1] = match_[0]; gain_[1] = gain_[0]; }

    double tick() noexcept override
    {
        if (stepLength_ > 0.0 && (untilStep_ -= 1.0) <= 0.0) { untilStep_ += stepLength_; for (auto& m : mouth_) m.renew(); }
        mix_ = blend_.next(); back_ = feedback_.next();
        const double s = second_.next(), a = first_.next();
        return s > 0.0 ? std::sqrt (1.0 - 0.5 * s) * a + std::sqrt (0.5 * s) * fifth_.next() : a;
    }
    // Metal: a comb between the harmonics, tuned to three and a half times the pitch.
    double finish (int side, double x, double before) noexcept override
    {
        dsp::DelayLine& line = comb_[(size_t) side];
        double y = x;
        if (mix_ == 0.0 && back_ == 0.0) line.push (x);
        else
        {
            const double ring = x + back_ * line.read (delay_);
            line.push (std::abs (ring) > 1.0e-30 ? ring : 0.0);
            y += mix_ * (std::sqrt (1.0 - back_ * back_) * ring - x);
        }
        // A high note may have a harmonic right on a formant or none near it, and a resonance
        // of the comb may meet one: without this some notes were 27 dB louder than others.
        // The mouth is known some 10 ms after the voice sets in, so more is given slowly.
        const double wanted = match_[(size_t) side].process (before * before, y * y);
        double& gain = gain_[(size_t) side];
        gain += (wanted > gain ? slow_ : quick_) * (wanted - gain);
        return y * gain;
    }

    void update (int index) noexcept override
    {
        switch (index)
        {
            case note: case octave: case voice: tune(); if (index == voice) setSteps(); break;
            case metal:      blend_.set (0.005 * value (metal)); feedback_.set (0.009 * value (metal)); break;
            case steps:      setSteps(); break;
            case robot:      setAmount (value (robot)); break;
            case consonants: consonants_ = value (consonants); break;
            case level:      level_.set (gainOf (value (level))); break;
            default: break;
        }
    }
    void tune() noexcept
    {
        const double hz = 440.0 * std::exp2 ((24.0 + choice (note) + 12.0 * choice (octave) - 69.0) / 12.0);
        const int v = choice (voice);
        first_.set ((v == hollow ? 2.0 : 1.0) * hz / fs_, v == hollow);     // pulses up and down in turn: odd harmonics only
        fifth_.set (std::exp2 (7.0 / 12.0) * hz / fs_, false);
        second_.set (v == twoTone ? 1.0 : 0.0);
        delay_ = std::max (2.0, fs_ / (3.5 * hz) - 1.0);                    // the line is read before it is written
    }
    void setSteps() noexcept
    {
        const double perSecond = choice (voice) == chatter ? std::max (8.0, value (steps)) : value (steps);
        const bool on = perSecond >= 0.05;
        stepLength_ = on ? fs_ / perSecond : 0.0;
        untilStep_ = std::min (untilStep_, stepLength_);
        for (auto& m : mouth_) m.hold (on);
    }

    PulseTrain first_, fifth_;
    std::array<dsp::DelayLine, 2> comb_;
    std::array<LevelMatch, 2> match_;
    std::array<double, 2> gain_ { 1.0, 1.0 };
    double slow_ = 1.0, quick_ = 1.0;
    Ease blend_, feedback_, second_;
    double mix_ = 0.0, back_ = 0.0, delay_ = 100.0, stepLength_ = 0.0, untilStep_ = 0.0;
};
} // namespace

void addWhisperAndRobot (Registry& r)
{
    {
        EffectInfo i;
        i.id = "vocal.whisper";
        i.name = "Night Whisper";
        i.method = Method::utility;
        i.note = "The first formant of a real whisper lies a little higher; that is not imitated.";
        i.params = {
            dial ("whisper", "Whisper", Unit::percent, 0.0f, 100.0f, 100.0f),
            dial ("brightness", "Brightness", Unit::percent, -100.0f, 100.0f, 0.0f),
            dial ("smear", "Smear", Unit::milliseconds, 3.0f, 200.0f, 3.0f, 0.4f),
            dial ("lowCut", "Low Cut", Unit::hertz, 50.0f, 800.0f, 150.0f, 0.5f),
            dial ("consonants", "Consonants", Unit::decibel, -24.0f, 12.0f, 0.0f),
            dial ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        };
        addBlock<Whisper> (r, i);
    }
    {
        EffectInfo i;
        i.id = "vocal.robot";
        i.name = "Tin Voice";
        i.method = Method::utility;
        i.note = "Notes above about 300 Hz blur the vowels, as they do for any high voice.";
        ParamSpec steps = dial ("steps", "Steps per second", Unit::hertz, 0.0f, 30.0f, 0.0f);
        steps.tempoSync = true;
        i.params = {
            keyParam ("note", "Note", 9),
            choiceParam ("octave", "Octave", { "1", "2", "3", "4" }, 1),
            choiceParam ("voice", "Voice", { "Buzz", "Hollow", "Two-Tone", "Chatter" }, 0),
            dial ("metal", "Metal", Unit::percent, 0.0f, 100.0f, 15.0f),
            steps,
            dial ("robot", "Robot", Unit::percent, 0.0f, 100.0f, 100.0f),
            dial ("consonants", "Consonants", Unit::decibel, -24.0f, 12.0f, 0.0f),
            dial ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        };
        addBlock<Robot> (r, i);
    }
}
} // namespace mr::vocal
