// A shifter that makes patterns: three voices in a key, each with its own place in the bar.
// (The one that chases its own echoes up or down is in CandySpiral.cpp.)
#include "Boutique.h"
#include "BlockTools.h"
#include "ChordFinder.h"
#include "KeyMap.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace ladders
{
enum Param : int
{
    pKey, pPitch1, pPitch2, pPitch3, pMix, pMicro, pScale, pPlace1, pPlace2, pPlace3, pFeedback, pTime, pRouting,
    pGlide, pCorrection, pHalf, pSmooth, pSwell, pLevel, numParams
};
enum Routing : int { rSeries, rClimb, rDual, rCross };

// Seven scales; the fourth and the last two are the ones a list of common scales leaves out.
constexpr Scale kChoices[7] {
    { 7, { 0, 2, 4, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 8, 10 } }, { 7, { 0, 2, 3, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 8, 11 } },
    { 7, { 0, 1, 4, 5, 7, 8, 11 } }, { 5, { 0, 2, 4, 7, 11 } }, { 5, { 0, 3, 5, 7, 10 } }
};
constexpr double kPlaces[9] { 0.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0 };   // in quarter notes

EffectInfo info()
{
    const std::vector<std::string> places { "Off", "1/16", "1/8T", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2" };
    EffectInfo i;
    i.id = "pitch.three-ladders";
    i.name = "Three Ladders";
    i.category = "Pitch";
    i.reference = "Meris Hedra";
    i.method = Method::behavioural;
    i.note = "Three shifted voices, chromatic or bound to a key and scale, each on its own fraction of the beat, with glide, pitch "
             "correction and four ways to route the echoes. Our own design after the published controls; in a key it follows single notes.";
    i.params = {
        pick ("key", "Key", { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B", "Chromatic" }, 12),
        knob ("pitch1", "Pitch 1", Unit::semitones, -24.0f, 24.0f, 7.0f),
        knob ("pitch2", "Pitch 2", Unit::semitones, -24.0f, 24.0f, 12.0f),
        knob ("pitch3", "Pitch 3", Unit::semitones, -24.0f, 24.0f, 19.0f),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("micro", "Micro Tune", Unit::cents, 0.0f, 50.0f, 7.0f),
        pick ("scale", "Scale", { "Major", "Minor", "Melodic minor", "Harmonic minor", "Double harmonic", "Lydian pentatonic", "Minor pentatonic" }, 0),
        pick ("place1", "Division 1", places, 3),
        pick ("place2", "Division 2", places, 6),
        pick ("place3", "Division 3", places, 7),
        knob ("feedback", "Feedback", Unit::percent, 0.0f, 100.0f, 35.0f),
        knob ("time", "Time", Unit::milliseconds, 60.0f, 1200.0f, 400.0f, 0.5f, true),
        pick ("routing", "Delay Mode", { "Series", "Series with pitch", "Dual", "Dual and series" }, 0),
        knob ("glide", "Glide", Unit::milliseconds, 0.0f, 1500.0f, 0.0f, 0.3f),
        pick ("correction", "Correction", { "Off", "Loose", "Strict" }, 0),
        toggle ("half", "Half Speed", false),
        toggle ("smooth", "Smooth Knobs", false),
        toggle ("swell", "Volume Swell", false),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -1.0f),
    };
    return i;
}

// The scale note nearest to a pitch; of two at the same distance the lower one.
int snap (const Scale& scale, int key, double midi) noexcept
{
    int best = (int) std::lround (midi);
    double least = 1.0e9;
    const int octave = (int) std::floor ((midi - key) / 12.0);
    for (int o = octave - 1; o <= octave + 1; ++o)
        for (int k = 0; k < scale.count; ++k)
        {
            const int note = key + 12 * o + scale.notes[k];
            if (std::abs (midi - note) < least - 1.0e-9) { least = std::abs (midi - note); best = note; }
        }
    return best;
}

class ThreeLadders : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        clean_.reset(); loop_.reset(); nearest_.reset(); note_ = played_ = 57.0; known_ = false;
        aim();
        for (auto& v : voices_) { v.shifter.reset(); v.delay.reset(); v.goal.snap(); v.round.snap(); v.pitch = v.goal.target(); v.back = 0.0; v.shifter.setSpeed (ratioOf (v.pitch - 57.0 + v.tune)); }
        for (auto* g : { &mix_, &level_, &feedback_, &swells_, &climb_ }) g->snap();
        for (auto& g : wide_) g.snap();
        swell_ = 1.0; falling_ = false; turn_ = 0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            clean_.push (x);
            if (clean_.fresh() && clean_.sure())
            {
                const double was = note_;
                played_ = midiOf (clean_.hertz()); note_ = nearest_.update (played_);
                if (value (pGlide) < 1.0) for (auto& v : voices_) v.pitch += note_ - was;      // without a glide only the distance moves
                if (! known_) { known_ = true; aim(); for (auto& v : voices_) v.pitch = v.goal.target(); }
                else aim();
            }
            // Swell: every pick starts in silence and grows.
            if (clean_.picked()) falling_ = true;
            swell_ = falling_ ? swell_ - drop_ : std::min (1.0, swell_ + grow_);
            if (swell_ <= 0.0) { swell_ = 0.0; falling_ = false; }
            const double hush = 1.0 - swells_.next() * (1.0 - smoothStep (swell_));

            const double fb = feedback_.next(), climb = climb_.next();
            loop_.push (roundOff (hush * x + climb * fb * voices_[2].round.value() * voices_[2].back));
            if (--turn_ <= 0)
            {
                turn_ = kTurn;
                for (auto& v : voices_) { v.goal.next(); v.pitch += glide_ * (v.goal.value() - v.pitch); v.shifter.setSpeed (ratioOf (v.pitch - note_ - (1.0 - keep_) * (played_ - note_) + v.tune)); }
            }
            double y[3];
            const double again = (1.0 - climb) * fb;
            const double before[3] { voices_[0].round.next() * voices_[0].back, voices_[1].round.next() * voices_[1].back, voices_[2].round.next() * voices_[2].back };
            for (size_t k = 0; k < 3; ++k)
            {
                Voice& v = voices_[k];
                y[k] = v.back = v.delay.process (roundOff (v.shifter.next (loop_) + again * before[(size_t) from_[k]]));
            }
            const double w = wide_[0].next(), in = 1.0 - w, m = mix_.next(), g = level_.next();
            const double dry = std::min (1.0, 2.0 - 2.0 * m) * hush, wet = 0.72 * std::min (1.0, 2.0 * m);
            b.left[i]  = (float) (g * (dry * b.left[i]  + wet * roundOff (y[0] + 0.7 * y[1] + in * y[2])));
            b.right[i] = (float) (g * (dry * b.right[i] + wet * roundOff (y[2] + 0.7 * y[1] + in * y[0])));
        }
        showVoiceDelay (voices_[0].shifter.baseDelay());
    }
    double tailSeconds() const noexcept override
    {
        const double loop = 0.95 * share (pFeedback), once = 0.001 * value (pTime) * 2.0 * (isOn (pHalf) ? 2.0 : 1.0);
        return 0.1 + once * (loop > 0.01 ? 1.0 + 6.91 / -std::log (loop) : 1.0);
    }

private:
    static constexpr int kTurn = 8;
    struct Voice { MonoVoice shifter; FadeDelay delay; Glide goal, round; double pitch = 57.0, tune = 0.0, back = 0.0; };

    // Where the voices should be, as notes. Outside a key the distance is all that counts.
    void aim() noexcept
    {
        const int key = whole (pKey);
        const bool free = key == 12;
        const Scale& scale = kChoices[whole (pScale)];
        double root = note_;
        if (! free && whole (pCorrection) > 0) root = snap (scale, key, root);
        for (size_t k = 0; k < 3; ++k)
        {
            const double way = isOn (pSmooth) ? value (pPitch1 + (int) k) : whole (pPitch1 + (int) k);
            voices_[k].goal.set (free ? root + way : (double) snap (scale, key, root + way));
        }
        keep_ = whole (pCorrection) == 2 ? 0.0 : 1.0;
    }
    void setUp (int) override
    {
        clean_.prepare (fs()); clean_.setRange (NoteRange::full()); loop_.prepare (fs()); loop_.setRange (NoteRange::full());
        for (auto& v : voices_) { v.shifter.prepare (fs()); v.delay.prepare (fs(), 4800.0); v.goal.prepare (fs() / kTurn, 1.0); v.round.prepare (fs(), 10.0); }
        for (auto* g : { &mix_, &level_, &feedback_, &swells_, &climb_ }) g->prepare (fs(), 10.0);
        for (auto& g : wide_) g.prepare (fs(), 15.0);
        drop_ = 1.0 / (0.003 * fs()); grow_ = 1.0 / (0.55 * fs());
    }
    void changed (int) noexcept override
    {
        mix_.set (share (pMix)); level_.set (gain (pLevel)); feedback_.set (0.95 * share (pFeedback)); swells_.set (isOn (pSwell) ? 1.0 : 0.0);
        const int routing = whole (pRouting);
        climb_.set (routing == rClimb ? 1.0 : 0.0); wide_[0].set (routing >= rDual ? 1.0 : 0.55);
        // Series: the third voice comes round for all. Dual: each its own. Crossed: one and three swap.
        from_ = routing <= rClimb ? std::array<int, 3> { 2, 2, 2 } : (routing == rDual ? std::array<int, 3> { 0, 1, 2 } : std::array<int, 3> { 2, 1, 0 });
        const double beat = 0.001 * value (pTime) * fs() * (isOn (pHalf) ? 2.0 : 1.0), micro = 0.01 * value (pMicro);
        for (int k = 0; k < 3; ++k)
        {
            voices_[(size_t) k].delay.setSamples (beat * kPlaces[whole (pPlace1 + k)]);
            voices_[(size_t) k].round.set (whole (pPlace1 + k) == 0 ? 0.0 : 1.0);      // without a delay there is nothing to repeat
        }
        voices_[0].tune = micro; voices_[1].tune = -0.5 * micro; voices_[2].tune = -micro;
        const double ms = std::max (isOn (pSmooth) ? 60.0 : 4.0, value (pGlide));
        glide_ = 1.0 - std::exp (-2302.6 * kTurn / (ms * fs()));
        aim();
    }

    Tracker clean_, loop_;
    NearestNote nearest_;
    std::array<Voice, 3> voices_;
    std::array<int, 3> from_ { 2, 2, 2 };
    Glide mix_, level_, feedback_, swells_, climb_;
    std::array<Glide, 1> wide_;
    double note_ = 57.0, played_ = 57.0, keep_ = 1.0, glide_ = 1.0, swell_ = 1.0, drop_ = 0.01, grow_ = 0.001;
    int turn_ = 0;
    bool known_ = false, falling_ = false;
};
} // namespace ladders

void addThreeLadders (Registry& r) { addBlock<ladders::ThreeLadders> (r, ladders::info()); }
} // namespace mr::pitch
