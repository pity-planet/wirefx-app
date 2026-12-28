// Side Stage: up to sixteen singers behind the lead. Each has its own pitch, body,
// place, lateness and vibrato; sections may sing an octave lower or higher.
#include "VoiceBlocks.h"
#include "VoiceSide.h"

namespace mr::vocal
{
namespace
{
constexpr int kSingers = 16;
constexpr double kDetune[kSingers] { -0.55, 0.35, -0.90, 0.80, -0.20, 1.00, -0.75, 0.55, -1.00, 0.10, 0.70, -0.40, 0.95, -0.65, 0.25, -0.10 };
constexpr double kBodies[kSingers] { 0.3, -0.5, 0.8, -0.9, 0.1, 0.6, -0.3, 1.0, -0.7, 0.45, -0.15, 0.9, -1.0, 0.2, -0.6, 0.7 };
constexpr int kSections[4][4] { { 0, 0, 0, 0 }, { 0, -1, 0, -1 }, { 0, 1, 0, 1 }, { 0, -1, 1, 0 } }; // octaves, in turn
constexpr double kHushed = 0.25118864315095801; // -12 dB

class Choir final : public ParamBlock
{
public:
    enum Param { singers, sections, level, spread, timing, width, bodies, vibrato, lead, leadPath, range };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        listener_.prepare (fs_, 0.1);       // Timing and the wander of Spread
        leadPath_.prepare (fs_, voiceDelay (fs_, 3));
        leadLevel_.prepare (fs_, 15.0); level_.prepare (fs_, 15.0);
        match_.prepare (fs_);
        for (auto& f : floor_) f.set (fs_, 10.0);
        for (auto& s : singers_) s.seat.prepare (fs_);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        listener_.reset(); leadPath_.reset(); leadLevel_.snap(); level_.snap(); match_.reset();
        for (auto& f : floor_) f.reset();
        for (auto& s : singers_) { s.seat.snap(); s.sounding = false; }
        shown_[1].show (0.0);
    }
    int latencySamples() const noexcept override { return choice (leadPath) == 1 ? voiceDelay (fs_, choice (range)) : 0; }
    double tailSeconds() const noexcept override { return (voiceDelay (fs_, choice (range)) + 2.0 * singers_[0].wander.reach()) / fs_ + 0.001 * value (timing) + 0.11; } // 10 Hz take a while

    void process (Block& b) noexcept override
    {
        listener_.begin (b);
        Listener& in = listener_.in;
        for (int i = 0; i < b.numSamples; ++i)
        {
            double x[2] { b.left[i], b.right[i] };
            if (listener_.push (x)) { const auto& n = in.notes.latest(); shown_[1].show (n.note ? 0.01 * n.slow : 0.0); }
            leadPath_.process (x[0], x[1]);

            double l = 0.0, r = 0.0;
            for (size_t k = 0; k < (size_t) kSingers; ++k)
            {
                Singer& v = singers_[k];
                if (v.seat.silent()) { v.sounding = false; continue; }
                const auto distance = [&v] (double t) { return v.near + v.wander.reach() + v.wander.offset (t); };
                if (! v.sounding) { v.sounding = true; v.grain.reset (in, distance ((double) in.sound.newest())); }
                v.grain.advance (in, fs_, distance, [&] (double t, double)
                {
                    const double slope = 1.0 - v.wander.slope (t);
                    const double cycle = (4.9 + 0.09 * (double) k) * t / fs_ + 0.618034 * (double) k;
                    return GrainVoice::Shape { slope * ratioOfCents (v.shift + 0.35 * value (vibrato) * std::sin (2.0 * kPi * cycle)), v.body, slope };
                });
                double y = v.grain.read (in.sound);
                if (v.hushed) y *= 1.0 - (1.0 - kHushed) * listener_.hiss (v.late);
                l += y * v.seat.left.next(); r += y * v.seat.right.next();
            }
            l = floor_[0].high (l); r = floor_[1].high (r);
            // Hiss is left out of the comparison: it is meant to be softer.
            const double x0 = listener_.sample (middle_), sung = 1.0 - listener_.hiss (middle_);
            const double g = level_.next() * match_.process (sung * x0 * x0, sung * (l * l + r * r)), h = leadLevel_.next();
            b.left[i]  = (float) audible (h * x[0] + g * l);
            b.right[i] = (float) audible (h * x[1] + g * r);
        }
    }

    int numReadouts() const noexcept override               { return 2; }
    const char* readoutName (int i) const noexcept override { return i <= 0 ? "Voice delay, ms" : "Note found, semitones"; }
    float readout (int i) const noexcept override           { return shown_[i <= 0 ? 0 : 1].read(); }

private:
    struct Singer
    {
        GrainVoice grain;
        Wander wander;
        Seat seat;
        double near = 0.0, shift = 0.0, body = 1.0; // samples, cents, formant factor
        int late = 0;                               // samples, in the middle of the wander
        bool sounding = false, hushed = false;      // two of three sing the consonants softly
    };

    void update (int index) noexcept override
    {
        switch (index)
        {
            case singers: case width:
            {
                const int n = std::clamp (choice (singers), 1, kSingers);
                for (int k = 0; k < kSingers; ++k)
                {
                    const double place = (k % 2 == 0 ? 1.0 : -1.0) * (k + 1) / n;
                    singers_[(size_t) k].seat.set (k < n ? 1.0 / std::sqrt ((double) n) : 0.0, n == 1 ? 0.0 : 0.01 * value (width) * place);
                }
                break;
            }
            case spread: case sections:
                for (int k = 0; k < kSingers; ++k)
                {
                    Singer& s = singers_[(size_t) k];
                    s.shift = kDetune[k] * value (spread) + 1200.0 * kSections[choice (sections)][k % 4];
                    if (index == spread) s.wander.set (fs_, 0.25 * value (spread), 1.0 + 0.031 * k, k);
                }
                setDistances(); break;
            case bodies: for (int k = 0; k < kSingers; ++k) singers_[(size_t) k].body = 1.0 + 0.0012 * value (bodies) * kBodies[k]; break;
            case range:  listener_.in.setRange (choice (range)); setDistances(); leadPath_.set (latencySamples()); break;
            case timing: setDistances(); break;
            case leadPath: leadPath_.set (latencySamples()); break;
            case level:  level_.set (gainOf (value (level))); break;
            case lead:   leadLevel_.set (atMin (lead) ? 0.0 : gainOf (value (lead))); break;
            default: break;
        }
    }
    void setDistances() noexcept
    {
        const double late = 0.001 * value (timing) * fs_;
        for (int k = 0; k < kSingers; ++k)
        {
            const double u = 0.618 * k;
            Singer& s = singers_[(size_t) k];
            s.near = listener_.in.delay() + std::round (late * (0.1 + 0.9 * (u - std::floor (u))));
            s.late = (int) (s.near + s.wander.reach());
            s.hushed = k % 3 != 0;
        }
        middle_ = listener_.in.delay() + (int) (0.5 * late);
        shown_[0].show (1000.0 * singers_[0].near / fs_);
    }

    double fs_ = 48000.0;
    int middle_ = 0;
    SideListener listener_;
    LeadPath leadPath_;
    Ease leadLevel_, level_;
    LevelMatch match_;
    std::array<dsp::OnePole, 2> floor_;     // other bodies may leave an offset
    std::array<Singer, kSingers> singers_;
    std::array<Readout, 2> shown_;
};
} // namespace

void addChoir (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.choir";
    i.name = "Side Stage";
    i.method = Method::utility;
    i.note = "One voice many times: all singers have the same syllables. They come later than the lead by the time shown; Lead Path Aligned makes the lead wait for the first of them.";
    i.params = {
        dial ("singers", "Singers", Unit::none, 1.0f, 16.0f, 8.0f),
        choiceParam ("sections", "Sections", { "Unison", "With low", "With high", "Full" }, 0),
        dial ("level", "Choir Level", Unit::decibel, -40.0f, 6.0f, -3.0f),
        dial ("spread", "Spread", Unit::cents, 0.0f, 50.0f, 14.0f),
        dial ("timing", "Timing", Unit::milliseconds, 0.0f, 80.0f, 30.0f),
        dial ("width", "Width", Unit::percent, 0.0f, 100.0f, 80.0f),
        dial ("bodies", "Bodies", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("vibrato", "Vibrato", Unit::percent, 0.0f, 100.0f, 35.0f),
        dial ("lead", "Lead Level", Unit::decibel, -60.0f, 6.0f, 0.0f),
        choiceParam ("leadPath", "Lead Path", { "Direct", "Aligned" }, 0),
        rangeParam(),
    };
    addBlock<Choir> (r, i);
}
} // namespace mr::vocal
