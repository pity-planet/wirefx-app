// Chord Voices: up to four voices sing along in a key, each at its own interval.
#include "VoiceBlocks.h"
#include "VoiceSide.h"

namespace mr::vocal
{
namespace
{
constexpr int kVoices = 4, kParallel = 10;
constexpr int kScales[] { major, minor, harmonicMinor, melodicMinor, dorian, phrygian, lydian, mixolydian, majorPentatonic, minorPentatonic };

class Harmony final : public ParamBlock
{
public:
    enum Param { key, scale, interval1, level1, interval2, level2, pan1, timing1, pan2, timing2, interval3, level3, pan3, timing3,
                 interval4, level4, pan4, timing4, lead, leadPath, tune, loose, formant, consonants, range };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        listener_.prepare (fs_, 0.075);     // Timing and Loose
        leadPath_.prepare (fs_, voiceDelay (fs_, 3));
        leadLevel_.prepare (fs_, 15.0);
        for (auto& v : voices_) { v.seat.prepare (fs_); v.match.prepare (fs_); v.offset.prepare (fs_); }
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        listener_.reset(); leadPath_.reset(); leadLevel_.snap();
        for (auto& v : voices_) { v.seat.snap(); v.sounding = false; }
        for (auto& r : shown_) r.show (0.0);
        shown_[0].show (1000.0 * voices_[0].near / fs_);
    }
    int latencySamples() const noexcept override { return choice (leadPath) == 1 ? voiceDelay (fs_, choice (range)) : 0; }
    double tailSeconds() const noexcept override
    {
        const double timing = std::max ({ value (timing1), value (timing2), value (timing3), value (timing4) });
        return (voiceDelay (fs_, choice (range)) + 2.0 * voices_[0].wander.reach()) / fs_ + 0.001 * timing + 0.03;
    }

    void process (Block& b) noexcept override
    {
        listener_.begin (b);
        Listener& in = listener_.in;
        for (int i = 0; i < b.numSamples; ++i)
        {
            double x[2] { b.left[i], b.right[i] };
            if (listener_.push (x)) show (in.notes.latest());
            leadPath_.process (x[0], x[1]);
            const double g = leadLevel_.next();
            double l = g * x[0], r = g * x[1];

            for (Voice& v : voices_)
            {
                if (v.seat.silent()) { v.sounding = false; continue; }
                const auto distance = [&v] (double t) { return v.near + v.wander.reach() + v.wander.offset (t); };
                if (! v.sounding) { v.sounding = true; v.grain.reset (in, distance ((double) in.sound.newest())); v.match.reset(); v.offset.reset(); }
                v.grain.advance (in, fs_, distance, [&] (double t, double position)
                {
                    const double slope = 1.0 - v.wander.slope (t);
                    return GrainVoice::Shape { slope * ratioOfCents (shiftOf (v, in.notes.at (position))), formant_, slope };
                });
                const int late = (int) (v.near + v.wander.reach());
                const double x0 = listener_.sample (late);
                double y = v.offset.process (v.grain.read (in.sound), x0);
                y *= v.match.process (x0 * x0, y * y);
                const double h = listener_.hiss (late);
                if (h > 0.0) y *= gainOf (h * value (consonants));
                l += y * v.seat.left.next(); r += y * v.seat.right.next();
            }
            b.left[i] = (float) l; b.right[i] = (float) r;
        }
    }

    int numReadouts() const noexcept override { return 2 + kVoices; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[] { "Voice delay, ms", "Lead note, semitones", "Voice 1, semitones", "Voice 2, semitones", "Voice 3, semitones", "Voice 4, semitones" };
        return names[std::clamp (i, 0, 1 + kVoices)];
    }
    float readout (int i) const noexcept override { return shown_[(size_t) std::clamp (i, 0, 1 + kVoices)].read(); }

private:
    struct Voice
    {
        GrainVoice grain;
        LevelMatch match;
        OffsetGuard offset;
        Wander wander;
        Seat seat;
        double near = 0.0;                  // shortest distance behind the input, samples
        int steps = 0;                      // -7 .. 7, the ends being octaves
        bool sounding = false;
    };
    struct Places { int interval, level, pan, timing; };
    static constexpr Places kPlaces[kVoices] { { interval1, level1, pan1, timing1 }, { interval2, level2, pan2, timing2 }, { interval3, level3, pan3, timing3 }, { interval4, level4, pan4, timing4 } };

    void update (int index) noexcept override
    {
        for (int k = 0; k < kVoices; ++k)
        {
            const Places& p = kPlaces[k];
            Voice& v = voices_[(size_t) k];
            if (index == p.interval) { v.steps = choice (index) - 7; return; }
            if (index == p.level || index == p.pan) { v.seat.set (atMin (p.level) ? 0.0 : gainOf (value (p.level)), 0.01 * value (p.pan)); return; }
            if (index == p.timing) { setDistances(); return; }
        }
        switch (index)
        {
            case key: case scale: setScale(); break;
            case lead:            leadLevel_.set (atMin (lead) ? 0.0 : gainOf (value (lead))); break;
            case leadPath:        leadPath_.set (latencySamples()); break;
            case formant:         formant_ = std::exp2 (value (formant) / 12.0); break;
            case loose:           for (int k = 0; k < kVoices; ++k) voices_[(size_t) k].wander.set (fs_, 0.08 * value (loose), 1.0 + 0.09 * k, k); break;
            case range:           listener_.in.setRange (choice (range)); setScale(); setDistances(); leadPath_.set (latencySamples()); break;
            default: break;
        }
    }
    // Parallel ignores the key: the lead may be any note.
    void setScale() noexcept
    {
        parallel_ = choice (scale) == kParallel;
        scale_ = &scaleOf (parallel_ ? (int) chromatic : kScales[choice (scale)]);
        listener_.in.notes.setScale (*scale_, choice (key), 440.0);
    }
    void setDistances() noexcept
    {
        for (int k = 0; k < kVoices; ++k) voices_[(size_t) k].near = listener_.in.delay() + std::round (0.001 * value (kPlaces[k].timing) * fs_);
        shown_[0].show (1000.0 * voices_[0].near / fs_);
    }

    // Distance in cents from a note of the scale to the note of a voice.
    double interval (int steps, double note) const noexcept
    {
        if (! parallel_)
        {
            // Five notes in an octave: the steps that come closest to what the interval is called.
            constexpr int five[8] { 0, 1, 2, 2, 3, 4, 4, 5 };
            const int count = scale_->size == 5 ? five[std::abs (steps)] : std::abs (steps);
            return scale_->move (note, choice (key), steps < 0 ? -count : count) - note;
        }
        if (steps == 7 || steps == -7) return steps > 0 ? 1200.0 : -1200.0;
        const double up = 100.0 * scaleOf (major).step[(size_t) std::abs (steps)];
        return steps < 0 ? -up : up;
    }
    double shiftOf (const Voice& v, const NoteInfo& n) const noexcept
    {
        return interval (v.steps, n.target) - 0.01 * value (tune) * (n.slow - n.target);
    }

    void show (const NoteInfo& n) noexcept
    {
        shown_[1].show (n.note ? 0.01 * n.target : 0.0);
        for (int k = 0; k < kVoices; ++k)
        {
            const Voice& v = voices_[(size_t) k];
            shown_[(size_t) k + 2].show (n.note && ! v.seat.silent() ? 0.01 * (n.target + interval (v.steps, n.target)) : 0.0);
        }
    }

    double fs_ = 48000.0, formant_ = 1.0;
    bool parallel_ = false;
    const Scale* scale_ = &scaleOf (major);
    SideListener listener_;
    LeadPath leadPath_;
    Ease leadLevel_;
    std::array<Voice, kVoices> voices_;
    std::array<Readout, 2 + kVoices> shown_;
};
} // namespace

void addHarmony (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.harmony";
    i.name = "Chord Voices";
    i.method = Method::utility;
    i.note = "Follows one voice or one string at a time; a chord is doubled as it is. The voices come later than the lead by the time shown; Lead Path Aligned makes the lead wait for them.";

    std::vector<std::string> scales;
    for (int s : kScales) scales.push_back (scaleOf (s).name);
    scales.push_back ("Parallel");
    const std::vector<std::string> intervals { "Octave down", "7th down", "6th down", "5th down", "4th down", "3rd down", "2nd down", "Unison",
                                               "2nd up", "3rd up", "4th up", "5th up", "6th up", "7th up", "Octave up" };
    const auto name = [] (const char* what, int k) { return std::string (what) + std::to_string (k); };
    const auto interval = [&] (int k, int def) { return choiceParam (name ("interval", k), name ("Voice ", k), intervals, def); };
    const auto level  = [&] (int k, float def) { return dial (name ("level", k), name ("Level ", k), Unit::decibel, -60.0f, 6.0f, def); };
    const auto pan    = [&] (int k, float def) { return dial (name ("pan", k), name ("Pan ", k), Unit::percent, -100.0f, 100.0f, def); };
    const auto timing = [&] (int k, float def) { return dial (name ("timing", k), name ("Timing ", k), Unit::milliseconds, 0.0f, 60.0f, def); };
    i.params = {
        keyParam ("key", "Key", 0),
        choiceParam ("scale", "Scale", scales, 0),
        interval (1, 9),  level (1, -6.0f),
        interval (2, 11), level (2, -60.0f),
        pan (1, -50.0f),  timing (1, 0.0f),
        pan (2, 50.0f),   timing (2, 12.0f),
        interval (3, 4),  level (3, -60.0f), pan (3, -80.0f), timing (3, 20.0f),
        interval (4, 14), level (4, -60.0f), pan (4, 80.0f),  timing (4, 28.0f),
        dial ("lead", "Lead Level", Unit::decibel, -60.0f, 6.0f, 0.0f),
        choiceParam ("leadPath", "Lead Path", { "Direct", "Aligned" }, 0),
        dial ("tune", "Tune", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("loose", "Loose", Unit::percent, 0.0f, 100.0f, 30.0f),
        dial ("formant", "Formant", Unit::semitones, -7.0f, 7.0f, 0.0f),
        dial ("consonants", "Consonants", Unit::decibel, -24.0f, 0.0f, -9.0f),
        rangeParam(),
    };
    addBlock<Harmony> (r, i);
}
} // namespace mr::vocal
