// Two harmonies in one of many scales, by splicing: the string is read faster or slower and
// whole periods are repeated or left out.
#include "BlockTools.h"
#include "KeyMap.h"

namespace mr::pitch
{
namespace scalepair
{
enum Param : int
{
    pShift1, pShift2, pKey, pScale, pMix, pLevel, pVoices, pKey2, pScale2, pLevel1, pLevel2, pPan1, pPan2,
    pDelay, pFeedback, pQuantize, pSource, pLowNote, pHighNote, pUser1C, pUser1Db, pUser1D, pUser1Eb,
    pUser1E, pUser1F, pUser1Fs, pUser1G, pUser1Ab, pUser1A, pUser1Bb, pUser1B, pUser2C, pUser2Db, pUser2D,
    pUser2Eb, pUser2E, pUser2F, pUser2Fs, pUser2G, pUser2Ab, pUser2A, pUser2Bb, pUser2B, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.scale-pair";
    i.name = "Scale Pair";
    i.category = "Pitch";
    i.reference = "Eventide H3000, Diatonic Shift";
    i.method = Method::behavioural;
    i.note = "Algorithm structure, keys, step range, pedal notes, quantise, delay and source settings follow a "
             "contemporary review. The scale list, the two free scales as tables of twelve shifts and all splice "
             "details are ours.";
    i.params = {
        pick ("shift1", "Shift 1", { "-1 oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd", "Unison", "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+1 oct", "Tonic pedal", "Dominant pedal", "User 1", "User 2" }, 9),
        pick ("shift2", "Shift 2", { "-1 oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd", "Unison", "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+1 oct", "Tonic pedal", "Dominant pedal", "User 1", "User 2" }, 11),
        pick ("key", "Key", { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 0),
        pick ("scale", "Scale", { "Major", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Minor", "Locrian", "Harmonic minor", "Melodic minor", "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone", "Diminished" }, 0),
        knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        pick ("voices", "Voices", { "Shift 1 only", "Mono pair", "Stereo pair" }, 2),
        pick ("key2", "Key 2", { "As voice 1", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 0),
        pick ("scale2", "Scale 2", { "As voice 1", "Major", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Minor", "Locrian", "Harmonic minor", "Melodic minor", "Major pentatonic", "Minor pentatonic", "Blues", "Whole tone", "Diminished" }, 0),
        knob ("level1", "Level 1", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("level2", "Level 2", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("pan1", "Pan 1", Unit::percent, -100.0f, 100.0f, -100.0f),
        knob ("pan2", "Pan 2", Unit::percent, -100.0f, 100.0f, 100.0f),
        knob ("delay", "Delay", Unit::milliseconds, 0.0f, 1000.0f, 0.0f, 0.3f, true),
        knob ("feedback", "Feedback", Unit::percent, 0.0f, 100.0f, 0.0f),
        toggle ("quantize", "Quantise", false),
        pick ("source", "Source", { "Solo", "Mid", "Polyphonic" }, 0),
        knob ("lowNote", "Lowest Note", Unit::hertz, 29.0f, 400.0f, 75.0f, 0.3f),
        knob ("highNote", "Highest Note", Unit::hertz, 200.0f, 1500.0f, 1400.0f, 0.3f),
        knob ("user1C", "User 1 C", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1Db", "User 1 Db", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1D", "User 1 D", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1Eb", "User 1 Eb", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1E", "User 1 E", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1F", "User 1 F", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1Fs", "User 1 F#", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1G", "User 1 G", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1Ab", "User 1 Ab", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1A", "User 1 A", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1Bb", "User 1 Bb", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user1B", "User 1 B", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2C", "User 2 C", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2Db", "User 2 Db", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2D", "User 2 D", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2Eb", "User 2 Eb", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2E", "User 2 E", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2F", "User 2 F", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2Fs", "User 2 F#", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2G", "User 2 G", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2Ab", "User 2 Ab", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2A", "User 2 A", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2Bb", "User 2 Bb", Unit::semitones, -24.0f, 24.0f, 0.0f),
        knob ("user2B", "User 2 B", Unit::semitones, -24.0f, 24.0f, 0.0f),
    };
    return i;
}

class ScalePair : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        clean_.reset(); nearest_.reset(); midi_ = 0.0; aim();
        for (auto& v : voices_) { v.tracker.reset(); v.note.reset(); v.delay.reset(); v.shift.snap(); v.level.snap(); v.left.snap(); v.right.snap(); v.last = 1.0e9; v.back = 0.0; }
        feedback_.snap(); dry_.snap(); wet_.snap(); level_.snap(); second_.snap(); idle_ = true; looping_ = false;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i), back = feedback_.next(), second = second_.next();
            const bool loop = back > 0.0;
            clean_.push (x);
            // The strings of their own that the voices need for the feedback begin as copies.
            if (loop && ! looping_) for (auto& v : voices_) v.tracker = clean_;
            if (second <= 0.0) idle_ = true;
            else if (idle_) { idle_ = false; Voice& v = voices_[1]; v.note.reset(); v.delay.reset(); v.shift.snap(); v.back = 0.0; if (loop) v.tracker = clean_; }
            if (clean_.fresh() && clean_.sure()) { midi_ = midiOf (clean_.hertz()); nearest_.update (midi_); aim(); }

            double l = 0.0, r = 0.0;
            for (int k = 0; k < (second > 0.0 ? 2 : 1); ++k)
            {
                Voice& v = voices_[(size_t) k];
                const double on = k == 0 ? 1.0 : second;
                if (loop && looping_) v.tracker.push (x + back * v.back);
                const double p = v.shift.next();
                if (p != v.last) { v.last = p; v.note.setSpeed (ratioOf (p)); }
                const double s = v.delay.process (on * v.note.next (loop ? v.tracker : clean_));
                v.back = s;
                const double y = on * v.level.next() * s;
                l += v.left.next() * y; r += v.right.next() * y;
            }
            looping_ = loop;
            const double d = dry_.next(), w = wet_.next(), g = level_.next();
            b.left[i]  = (float) (g * (d * b.left[i]  + w * l));
            b.right[i] = (float) (g * (d * b.right[i] + w * r));
        }
        showVoiceDelay (voices_[0].note.baseDelay());
    }
    double tailSeconds() const noexcept override
    {
        const double once = 0.08 + 0.001 * value (pDelay), loop = 0.95 * share (pFeedback);
        return once * (loop > 0.01 ? 1.0 + 6.91 / -std::log (loop) : 1.0);
    }

private:
    struct Voice
    {
        Tracker tracker;
        MonoVoice note;
        FadeDelay delay;
        Glide shift, level, left, right;
        double last = 1.0e9, back = 0.0;
    };
    enum { unison = 7, tonic = 15, dominant = 16, user1 = 17, user2 = 18 };

    double shiftFor (int voice) const noexcept
    {
        const int way = whole (voice == 0 ? pShift1 : pShift2);
        const bool own = voice == 1 && whole (pKey2) > 0;
        const int key = own ? whole (pKey2) - 1 : whole (pKey);
        const int list = voice == 1 && whole (pScale2) > 0 ? whole (pScale2) - 1 : whole (pScale);
        const Scale& scale = kScales[list];
        const int note = nearest_.note();
        if (note < -999) return way < tonic ? scaleShift (scale, 0, 0, way - unison) : 0.0;   // nothing heard yet
        const double off = midi_ - note;                                 // what the player bends
        if (way == tonic || way == dominant)
        {
            // One note under everything: the nearest one of that name, bends taken out.
            const int name = key + (way == tonic ? 0 : 7);
            const int up = ((name - note) % 12 + 12) % 12;
            return (up > 6 ? up - 12 : up) - off;
        }
        const double steps = way == user1 || way == user2 ? whole ((way == user1 ? pUser1C : pUser2C) + (note % 12 + 12) % 12)
                                                          : scaleShift (scale, key, note, way - unison);
        return isOn (pQuantize) ? steps - off : steps;
    }
    void aim() noexcept { for (int k = 0; k < 2; ++k) voices_[(size_t) k].shift.set (shiftFor (k)); }

    void setUp (int) override
    {
        clean_.prepare (fs());
        for (auto& v : voices_)
        {
            v.tracker.prepare (fs()); v.note.prepare (fs()); v.delay.prepare (fs(), 1000.0);
            v.shift.prepare (fs(), 5.0);
            for (auto* g : { &v.level, &v.left, &v.right }) g->prepare (fs(), 5.0);
        }
        for (auto* g : { &feedback_, &dry_, &wet_, &level_ }) g->prepare (fs(), 10.0);
        second_.prepare (fs(), 6.0);
    }
    void changed (int) noexcept override
    {
        NoteRange range;
        range.low = value (pLowNote); range.high = std::max (value (pHighNote), 1.2 * range.low);
        range.cutoff = std::clamp (range.high, 400.0, 1200.0);
        clean_.setRange (range);
        // The less clean the source, the longer the splices, and the less the period counts.
        const int source = whole (pSource);
        for (auto& v : voices_)
        {
            v.tracker.setRange (range);
            v.note.setLoose (source == 2, source == 0 ? 6.0 : (source == 1 ? 10.0 : 16.0));
            if (source == 2) v.note.setSearch (15.0, 45.0); else if (source == 1) v.note.setSearch (8.0, 30.0); else v.note.setSearch (5.0, 25.0);
            v.delay.setSamples (0.001 * value (pDelay) * fs());
        }
        voices_[0].level.set (share (pLevel1)); voices_[1].level.set (share (pLevel2));
        second_.set (whole (pVoices) > 0 ? 1.0 : 0.0);
        const bool apart = whole (pVoices) == 2;
        const Pan one = Pan::at (apart ? share (pPan1) : 0.0), two = Pan::at (apart ? share (pPan2) : 0.0);
        voices_[0].left.set (one.left); voices_[0].right.set (one.right); voices_[1].left.set (two.left); voices_[1].right.set (two.right);
        feedback_.set (0.95 * share (pFeedback));
        const double m = share (pMix);
        dry_.set (std::min (1.0, 2.0 - 2.0 * m)); wet_.set (0.7 * std::min (1.0, 2.0 * m)); level_.set (gain (pLevel));
        aim();
    }

    Tracker clean_;
    std::array<Voice, 2> voices_;
    NearestNote nearest_;
    Glide feedback_, dry_, wet_, level_, second_;
    double midi_ = 0.0;
    bool idle_ = true, looping_ = false;
};
} // namespace scalepair

void addScalePair (Registry& r) { addBlock<scalepair::ScalePair> (r, scalepair::info()); }
} // namespace mr::pitch
