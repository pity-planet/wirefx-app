// Shadow Take: one to four more takes of the same part. Each has its own timing and
// pitch, a slightly different body and a vibrato out of step with the singer's.
#include "VoiceBlocks.h"
#include "VoiceSide.h"

namespace mr::vocal
{
namespace
{
constexpr int kTakes = 4;
constexpr double kRates[kTakes] { 1.0, 1.11, 0.93, 1.19 }, kBodies[kTakes] { -0.6, 0.7, 1.0, -1.0 };
constexpr double kPlaces[kTakes][kTakes] { { 0.0, 0.0, 0.0, 0.0 }, { -1.0, 1.0, 0.0, 0.0 }, { -1.0, 0.0, 1.0, 0.0 }, { -1.0, -1.0 / 3.0, 1.0 / 3.0, 1.0 } };

class Doubler final : public ParamBlock
{
public:
    enum Param { voices, time, detune, level, width, bodies, consonants, ownVibrato, scatter, dry, range };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        listener_.prepare (fs_, 0.115);     // Time, Scatter and twice the reach of Detune
        dry_.prepare (fs_, 15.0);
        power_.prepare (fs_);
        power_.set (1.0, 10.0);
        for (auto& f : low_) f.highpass (fs_, 120.0, kButterworth);
        for (auto& t : takes_) t.seat.prepare (fs_);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        listener_.reset(); dry_.snap(); power_.reset();
        for (auto& f : low_) f.reset();
        random_ = dsp::Noise (0x51D07Au);
        pause_ = 0;
        for (auto& t : takes_) { t.seat.snap(); t.sounding = t.moved = false; t.scatter = anywhere(); t.next = anywhere(); }
        shown_[0].show (1000.0 * middle (takes_[0]) / fs_); shown_[1].show (0.0);
    }
    double tailSeconds() const noexcept override { return (base_ + 2.0 * takes_[0].wander.reach()) / fs_ + 0.001 * value (scatter) + 0.06; }

    void process (Block& b) noexcept override
    {
        listener_.begin (b);
        Listener& in = listener_.in;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x[2] { b.left[i], b.right[i] };
            listener_.push (x);
            const double t = (double) in.sound.newest();
            // New places between two phrases, while nobody can hear the takes move.
            pause_ = power_.process (0.5 * (x[0] * x[0] + x[1] * x[1])) < 1.0e-5 ? std::min (pause_ + 1, 1 << 30) : 0;

            double l = 0.0, r = 0.0;
            for (size_t k = 0; k < (size_t) kTakes; ++k)
            {
                Take& v = takes_[k];
                if (pause_ == 0 && v.moved) v.moved = false;
                if (! v.moved && pause_ > std::max (0.08 * fs_, middle (v))) { v.moved = true; v.scatter = v.next; v.next = anywhere(); }
                if (v.seat.silent()) { v.sounding = false; continue; }
                const auto distance = [this, &v] (double at) { return middle (v) + v.wander.offset (at); };
                if (! v.sounding) { v.sounding = true; v.grain.reset (in, distance (t)); }
                v.grain.advance (in, fs_, distance, [&] (double at, double position)
                {
                    const double slope = 1.0 - v.wander.slope (at);
                    const double shift = vibrato (in.notes.at (position), at, k);
                    if (k == 0) shown_[1].show (1200.0 * std::log2 (slope) + shift);
                    return GrainVoice::Shape { slope * ratioOfCents (shift), 1.0 + 0.0006 * value (bodies) * kBodies[k], slope };
                });
                double y = v.grain.read (in.sound);
                const double h = listener_.hiss ((int) middle (v));
                if (h > 0.0) y *= gainOf (h * value (consonants));
                l += y * v.seat.left.next(); r += y * v.seat.right.next();
            }
            const double g = dry_.next();
            b.left[i]  = (float) audible (g * x[0] + low_[0].process (l + kTiny));
            b.right[i] = (float) audible (g * x[1] + low_[1].process (r + kTiny));
        }
        shown_[0].show (1000.0 * takes_[0].grain.distance() / fs_);
    }

    int numReadouts() const noexcept override               { return 2; }
    const char* readoutName (int i) const noexcept override { return i <= 0 ? "Voice delay, ms" : "Pitch of the first take, cents"; }
    float readout (int i) const noexcept override           { return shown_[i <= 0 ? 0 : 1].read(); }

private:
    struct Take
    {
        GrainVoice grain;
        Wander wander;
        Seat seat;
        double scatter = 0.0, next = 0.0;   // 0 .. 1
        bool sounding = false, moved = false;
    };
    static constexpr double kTiny = 1.0e-24; // keeps the filter out of the subnormal range

    double anywhere() noexcept { return 0.5 + 0.5 * random_.next(); } // 0 .. 1
    double middle (const Take& t) const noexcept { return base_ + std::round (0.001 * value (scatter) * t.scatter * fs_); }

    // Cents: less of the singer's vibrato, and one of its own on a note that is held.
    double vibrato (const NoteInfo& n, double at, size_t take) const noexcept
    {
        const double share = 0.01 * value (ownVibrato), grown = std::clamp ((n.held - 0.3) / 0.2, 0.0, 1.0);
        const double cycle = (4.9 + 0.35 * (double) take) * at / fs_ + 0.29 * (double) take;
        return share * (20.0 * grown * std::sin (2.0 * kPi * cycle) - (n.pitch - n.slow));
    }

    void update (int index) noexcept override
    {
        switch (index)
        {
            case voices: case level: case width:
            {
                const int n = std::clamp (choice (voices), 1, kTakes);
                for (int k = 0; k < kTakes; ++k)
                    takes_[(size_t) k].seat.set (k < n ? gainOf (value (level)) / std::sqrt ((double) n) : 0.0, 0.01 * value (width) * kPlaces[n - 1][k]);
                break;
            }
            case detune:
                for (int k = 0; k < kTakes; ++k) takes_[(size_t) k].wander.set (fs_, value (detune), kRates[k], k);
                setBase(); break;
            case range: listener_.in.setRange (choice (range)); setBase(); break;
            case time:  setBase(); break;
            case dry:   dry_.set (atMin (dry) ? 0.0 : gainOf (value (dry))); break;
            default: break;
        }
    }
    // Whole samples: without Detune a take is an exact copy.
    void setBase() noexcept
    {
        double reach = 0.0;
        for (const auto& t : takes_) reach = std::max (reach, t.wander.reach());
        base_ = std::max (std::round (0.001 * value (time) * fs_), std::ceil (listener_.in.delay() + reach));
    }

    double fs_ = 48000.0, base_ = 1056.0;
    int pause_ = 0;
    SideListener listener_;
    Ease dry_;
    dsp::Envelope power_;
    dsp::Noise random_;
    std::array<dsp::Biquad, 2> low_;
    std::array<Take, kTakes> takes_;
    std::array<Readout, 2> shown_;
};
} // namespace

void addDoubler (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.doubler";
    i.name = "Shadow Take";
    i.method = Method::utility;
    i.note = "A take is never closer than one longest period of the Range, 6 to 33 ms.";
    i.params = {
        dial ("voices", "Takes", Unit::none, 1.0f, 4.0f, 2.0f),
        dial ("time", "Time", Unit::milliseconds, 5.0f, 60.0f, 22.0f, 0.7f),
        dial ("detune", "Detune", Unit::cents, 0.0f, 25.0f, 8.0f),
        dial ("level", "Level", Unit::decibel, -40.0f, 6.0f, -6.0f),
        dial ("width", "Width", Unit::percent, 0.0f, 100.0f, 80.0f),
        dial ("bodies", "Bodies", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("consonants", "Consonants", Unit::decibel, -24.0f, 0.0f, -9.0f),
        dial ("ownVibrato", "Own Vibrato", Unit::percent, 0.0f, 100.0f, 40.0f),
        dial ("scatter", "Scatter", Unit::milliseconds, 0.0f, 20.0f, 5.0f),
        dial ("dry", "Dry", Unit::decibel, -60.0f, 0.0f, 0.0f),
        rangeParam(),
    };
    addBlock<Doubler> (r, i);
}
} // namespace mr::vocal
