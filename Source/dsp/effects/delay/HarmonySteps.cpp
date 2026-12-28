// Repeats moved to notes of a scale. A tracker names the played note, two shifters move
// it by scale steps, and each voice has a line of its own: what is once in a line
// keeps its interval, whatever is played afterwards.
#include "Fit.h"
#include "Pitch.h"

namespace mr::delay
{
namespace
{
struct Scale { int size; std::array<int, 7> notes; };
constexpr std::array<Scale, 8> kScales { {
    { 7, { 0, 2, 4, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 8, 10 } }, { 7, { 0, 2, 3, 5, 7, 8, 11 } }, { 7, { 0, 2, 3, 5, 7, 9, 11 } },
    { 7, { 0, 2, 3, 5, 7, 9, 10 } }, { 7, { 0, 2, 4, 5, 7, 9, 10 } }, { 5, { 0, 3, 5, 7, 10 } }, { 5, { 0, 2, 4, 7, 9 } } } };

// Semitones from a note, `above` the key in semitones, to the one `steps` further along
// the scale. A note between two scale notes counts as the nearer, the lower if both are as near.
int intervalOf (const Scale& s, int above, int steps) noexcept
{
    const int pc = ((above % 12) + 12) % 12;
    int best = 0, off = 99;
    for (int k = 0; k <= s.size; ++k) // the octave above belongs to it, for notes just below the key
    {
        const int d = std::abs ((k == s.size ? 12 : s.notes[(size_t) k]) - pc);
        if (d < off) { off = d; best = k % s.size; }
    }
    const int to = best + steps, octave = to >= 0 ? to / s.size : -((-to + s.size - 1) / s.size);
    return s.notes[(size_t) (to - octave * s.size)] + 12 * octave - s.notes[(size_t) best];
}

class HarmonySteps : public EchoBlock
{
public:
    enum Param { time, feedback, mix, key, scale, voice1, voice2, level1, level2, pan1, pan2, rootlevel, rootpan, time1, time2, lowcut, highcut, note, level };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (std::max (0.001 * timeMs (time, note), 0.08), share (feedback)); }

private:
    struct Voice
    {
        Line line;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        Glide left, right;
        double samples = 0.0;
        void aim (double lag, bool now) noexcept { tap.to (std::max (samples - 1.0 - lag, (double) Line::kNearest), now); }
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& v : voice_)
        {
            v.line.prepare (2.0 * fs); v.tap.prepare (fs); v.low.prepare (fs); v.high.prepare (fs); v.left.prepare (fs, 10.0); v.right.prepare (fs, 10.0);
        }
        for (auto& s : shifter_) s.prepare (fs, 17.0); // seven steps of a scale of five notes
        tracker_.prepare (fs);
        fb_.prepare (fs, 10.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& v : voice_) { v.line.clear(); v.low.clear(); v.high.clear(); }
        for (auto& s : shifter_) s.clear();
        tracker_.clear();
        note_ = heard_ = 999; steady_ = since_ = 0; hz_ = 0.0;
        tune (true);
    }
    void tune (bool now) noexcept
    {
        const Scale& s = kScales[(size_t) std::clamp (choice (scale), 0, (int) kScales.size() - 1)];
        // Before anything has been heard, the voices stand as for the root of the key.
        const int above = note_ == 999 ? 0 : note_ - choice (key);
        shifter_[0].set (intervalOf (s, above, choice (voice1)), now);
        shifter_[1].set (intervalOf (s, above, choice (voice2)), now);
    }
    void update (bool now) noexcept override
    {
        const double samples = 0.001 * timeMs (time, note) * sampleRate();
        const double part[3] { share (time1), share (time2), 1.0 }, gain[3] { share (level1), share (level2), share (rootlevel) }, pan[3] { share (pan1), share (pan2), share (rootpan) };
        for (size_t k = 0; k < 3; ++k)
        {
            auto& v = voice_[k];
            v.samples = part[k] * samples;
            if (k < 2) shifter_[k].fit (v.samples - 1.0 - Line::kNearest, now);
            v.aim (k < 2 ? shifter_[k].latency() : 0.0, now);
            v.low.set (value (lowcut), ! atMin (lowcut), now);
            v.high.set (value (highcut), ! atMax (highcut), now);
            v.left.to (gain[k] * std::min (1.0, 1.0 - pan[k]), now); v.right.to (gain[k] * std::min (1.0, 1.0 + pan[k]), now);
        }
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
        tune (now);
    }
    // A new note counts when it has been heard for 15 ms and the last change is 50 ms ago.
    // Chords have no clear pitch: the interval of the last single note stays.
    void listen (double x) noexcept
    {
        tracker_.process (x);
        if (const double hz = tracker_.pitch(); hz != hz_)
        {
            hz_ = hz;
            const int now = hz > 0.0 ? (int) std::lround (12.0 * std::log2 (hz / 261.62556530)) : 999;
            if (now != heard_) { heard_ = now; steady_ = 0; }
        }
        ++steady_;
        ++since_;
        if (heard_ != 999 && heard_ != note_ && steady_ >= (int) (0.015 * sampleRate()) && (since_ >= (int) (0.050 * sampleRate()) || note_ == 999))
        {
            note_ = heard_; since_ = 0;
            tune (false);
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), middle = 0.5 * ((double) l[i] + r[i]);
            balance_.next();
            listen (middle);
            double left = 0.0, right = 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                auto& v = voice_[k];
                double in = middle;
                if (k < 2)
                {
                    const double before = shifter_[k].latency();
                    in = shifter_[k].process (middle);
                    if (shifter_[k].latency() != before) v.aim (shifter_[k].latency(), false);
                }
                const double w = v.high.process (v.low.process (v.tap.read (v.line)));
                v.line.write (in + loopLimit (fb * w));
                left += v.left.next() * w; right += v.right.next() * w;
            }
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * left);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * right);
        }
    }

    std::array<Voice, 3> voice_;
    std::array<FitShifter, 2> shifter_;
    Tracker tracker_;
    Glide fb_;
    Balance balance_;
    double hz_ = 0.0;
    int note_ = 999, heard_ = 999, steady_ = 0, since_ = 0; // notes in semitones from middle C
};
} // namespace

void addHarmonySteps (Registry& r)
{
    EffectInfo i;
    i.id = "delay.harmony"; i.name = "Harmony Steps";
    i.reference = "Line 6 HX Harmony Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "One note at a time: a chord is moved as a whole, by the interval of the last single note. A voice cannot come sooner than 25 ms after the note.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2000.0, 400.0), feedbackParam (32.0), mixParam (55.0), choiceParam ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0),
        choiceParam ("scale", "Scale", { "Major", "Minor", "Harmonic Minor", "Melodic Minor", "Dorian", "Mixolydian", "Minor Pentatonic", "Major Pentatonic" }, 0),
        { "voice1", "Voice 1 Steps", Unit::none, -7.0f, 7.0f, 2.0f, 1.0f, {} }, { "voice2", "Voice 2 Steps", Unit::none, -7.0f, 7.0f, 4.0f, 1.0f, {} },
        percentParam ("level1", "Voice 1 Level", 80.0), percentParam ("level2", "Voice 2 Level", 70.0), percentParam ("pan1", "Voice 1 Pan", -85.0, -100.0, 100.0), percentParam ("pan2", "Voice 2 Pan", 85.0, -100.0, 100.0),
        percentParam ("rootlevel", "Root Level", 0.0), percentParam ("rootpan", "Root Pan", 0.0, -100.0, 100.0), percentParam ("time1", "Voice 1 Time", 100.0, 10.0, 100.0), percentParam ("time2", "Voice 2 Time", 75.0, 10.0, 100.0),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), noteParam(), levelParam(),
    };
    addBlock<HarmonySteps> (r, i);
}
} // namespace mr::delay
