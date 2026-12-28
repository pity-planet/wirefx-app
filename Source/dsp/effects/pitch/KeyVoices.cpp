// Two harmonies in a key, sung rather than sped up: the voices are laid out from grains
// that follow the period of the note.
#include "BlockTools.h"
#include "GrainVoice.h"
#include "KeyMap.h"

namespace mr::pitch
{
namespace keyvoices
{
enum Param : int
{
    pHarmony1, pKey, pLevel1, pDirect, pHarmony2, pVoices, pLevel2, pDelay1, pDelay2, pFeedback, pInstrument,
    pUser1C, pUser1Db, pUser1D, pUser1Eb, pUser1E, pUser1F, pUser1Fs, pUser1G, pUser1Ab, pUser1A, pUser1Bb,
    pUser1B, pUser2C, pUser2Db, pUser2D, pUser2Eb, pUser2E, pUser2F, pUser2Fs, pUser2G, pUser2Ab, pUser2A,
    pUser2Bb, pUser2B, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.key-voices";
    i.name = "Key Voices";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 HARMONIST";
    i.method = Method::behavioural;
    i.note = "Interval names, keys, user tables, delays and levels follow the parameter guides. What the original "
             "does with notes outside the key is not published; here they take the shift of the scale note below. The "
             "voices are laid out from grains of two periods, so their colour stays near that of the instrument.";
    i.params = {
        pick ("harmony1", "Harmony 1", { "-2 oct", "-14th", "-13th", "-12th", "-11th", "-10th", "-9th", "-1 oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd", "Unison", "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+1 oct", "+9th", "+10th", "+11th", "+12th", "+13th", "+14th", "+2 oct", "User" }, 16),
        pick ("key", "Key", { "C (Am)", "Db (Bbm)", "D (Bm)", "Eb (Cm)", "E (C#m)", "F (Dm)", "F# (D#m)", "G (Em)", "Ab (Fm)", "A (F#m)", "Bb (Gm)", "B (G#m)" }, 0),
        knob ("level1", "Level 1", Unit::percent, 0.0f, 100.0f, 85.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 70.0f),
        pick ("harmony2", "Harmony 2", { "-2 oct", "-14th", "-13th", "-12th", "-11th", "-10th", "-9th", "-1 oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd", "Unison", "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+1 oct", "+9th", "+10th", "+11th", "+12th", "+13th", "+14th", "+2 oct", "User" }, 23),
        pick ("voices", "Voices", { "1 Voice", "2 Mono", "2 Stereo" }, 1),
        knob ("level2", "Level 2", Unit::percent, 0.0f, 100.0f, 85.0f),
        knob ("delay1", "Pre-delay 1", Unit::milliseconds, 0.0f, 300.0f, 0.0f, 1.0f, true),
        knob ("delay2", "Pre-delay 2", Unit::milliseconds, 0.0f, 300.0f, 0.0f, 1.0f, true),
        knob ("feedback", "Feedback", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("instrument", "Instrument", { "Guitar", "Bass" }, 0),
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

class KeyVoices : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        nearest_.reset(); aim();                         // back to the shift of a voice that has heard nothing
        for (auto& v : voices_) { v.tracker.reset(); v.note.reset(); v.delay.reset(); v.shift.snap(); v.level.snap(); v.wander.reset(); v.last = 1.0e9; v.back = 0.0; }
        feedback_.snap(); direct_.snap(); side_.snap(); second_.snap(); idle_ = true;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            // Without feedback both voices read the same string.
            const bool loop = feedback_.target() > 0.0 || feedback_.value() > 0.0;
            const double second = second_.next();
            // A second voice that comes back must not bring along what its delay still holds.
            if (second <= 0.0) idle_ = true;
            else if (idle_) { idle_ = false; voices_[1].note.reset(); voices_[1].delay.reset(); voices_[1].shift.snap(); }
            const double x = mono (b, i);
            Tracker& clean = voices_[1].tracker;
            clean.push (x);
            voices_[0].tracker.push (x + feedback_.next() * voices_[0].back);
            if (clean.fresh() && clean.sure()) { nearest_.update (midiOf (clean.hertz())); aim(); }

            double y[2] {};
            for (int k = 0; k < (second > 0.0 ? 2 : 1); ++k)
            {
                Voice& v = voices_[(size_t) k];
                const double p = v.shift.next() + 0.02 * v.wander.next(), on = k == 0 ? 1.0 : second;
                if (++v.count >= 16 || p != v.last) { v.count = 0; v.last = p; v.note.setSpeed (ratioOf (p)); }
                const double s = v.delay.process (on * v.note.next (k == 0 && loop ? v.tracker : clean));
                v.back = s;
                y[k] = on * v.level.next() * s;
            }
            const double d = direct_.next(), a = side_.next();              // 0: both in the middle, 1: apart
            b.left[i]  = (float) (d * b.left[i]  + y[0] + (1.0 - a) * y[1]);
            b.right[i] = (float) (d * b.right[i] + y[1] + (1.0 - a) * y[0]);
        }
        showVoiceDelay (voices_[0].note.baseDelay());
    }
    double tailSeconds() const noexcept override
    {
        const double once = 0.06 + 0.001 * std::max (value (pDelay1), value (pDelay2)), loop = 0.95 * share (pFeedback);
        return once * (loop > 0.01 ? 1.0 + 6.91 / -std::log (loop) : 1.0);
    }

private:
    struct Voice
    {
        explicit Voice (uint32_t seed) noexcept : wander (seed) {}
        Tracker tracker;
        GrainVoice note;
        FadeDelay delay;
        Glide shift, level;
        Drift wander;
        double last = 1.0e9, back = 0.0;
        int count = 0;
    };
    double shiftFor (int voice) const noexcept
    {
        constexpr int kUser = 29, kUnison = 14;
        const int harmony = whole (voice == 0 ? pHarmony1 : pHarmony2), note = nearest_.note();
        if (note < -999) return harmony == kUser ? 0.0 : scaleShift (kScales[0], 0, 0, harmony - kUnison); // nothing heard yet
        if (harmony == kUser) return whole ((voice == 0 ? pUser1C : pUser2C) + (note % 12 + 12) % 12);
        return scaleShift (kScales[0], whole (pKey), note, harmony - kUnison);
    }
    void aim() noexcept { for (int k = 0; k < 2; ++k) voices_[(size_t) k].shift.set (shiftFor (k)); }

    void setUp (int) override
    {
        for (auto& v : voices_)
        {
            v.tracker.prepare (fs()); v.note.prepare (fs()); v.delay.prepare (fs(), 300.0);
            v.shift.prepare (fs(), 5.0); v.level.prepare (fs(), 5.0); v.wander.prepare (fs(), 0.7);   // 95 % of a glide in 15 ms
        }
        feedback_.prepare (fs(), 10.0); direct_.prepare (fs(), 5.0); side_.prepare (fs(), 10.0); second_.prepare (fs(), 6.0);
    }
    void changed (int) noexcept override
    {
        for (auto& v : voices_) v.tracker.setRange (rangeFor (whole (pInstrument)));
        voices_[0].level.set (share (pLevel1)); voices_[1].level.set (share (pLevel2));
        voices_[0].delay.setSamples (0.001 * value (pDelay1) * fs()); voices_[1].delay.setSamples (0.001 * value (pDelay2) * fs());
        feedback_.set (0.95 * share (pFeedback)); direct_.set (share (pDirect)); side_.set (whole (pVoices) == 2 ? 1.0 : 0.0); second_.set (whole (pVoices) > 0 ? 1.0 : 0.0);
        aim();
    }

    std::array<Voice, 2> voices_ { Voice (0x51F15EEDu), Voice (0x2A2B1C0Du) };
    NearestNote nearest_;
    Glide feedback_, direct_, side_, second_;
    bool idle_ = true;
};
} // namespace keyvoices

void addKeyVoices (Registry& r) { addBlock<keyvoices::KeyVoices> (r, keyvoices::info()); }
} // namespace mr::pitch
