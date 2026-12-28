// Holds what is sounding: forty overlapping grains read the last 400 ms again and again.
// While Hold is off it lives by itself: every new note that lasts is taken and laid softly
// under the playing until the next one takes its place. Hold keeps one and stops the change.
#include "Choir.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
class HeldChord : public EchoBlock
{
public:
    enum Param { hold, interval, effect, attack, decay, moddepth, modrate, randdepth, randspeed, autoeq, operation, level, direct };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 0.001 * value (decay) + kRests + 0.5; }

private:
    static constexpr double kUnder = 0.50, kRests = 1.6; // level by itself; seconds without a note until it lets go
    struct Voice
    {
        Choir choir;
        double gain = 0.0, size = 1.0;
        std::array<double, Choir::kChunk> chunk {};  // the grains work on short stretches
        int at = 0;
        bool held = false, thrown = false;           // thrown: another one has taken its place
    };

    void setup() override
    {
        const double fs = sampleRate();
        ear_.prepare (fs);
        for (auto& v : voice_) v.choir.prepare (ear_, fs);
        onset_.prepare (fs); onset_.set (-44.0);
        dry_.prepare (fs, 5.0); effect_.prepare (fs, 10.0); direct_.prepare (fs, 10.0); level_.prepare (fs, 10.0); speed_.prepare (fs, 20.0); spread_.prepare (fs, 50.0); sway_.prepare (fs);
        lean_.prepare (fs); lean_.setShape (dsp::Lfo::Shape::drift);
    }
    void clear() noexcept override
    {
        ear_.clear();
        for (auto& v : voice_) { v.choir.clear(); v.gain = 0.0; v.held = v.thrown = false;}
        noise_ = dsp::Noise (0x3C6EF372u); lean_ = dsp::Lfo(); lean_.prepare (sampleRate()); lean_.setShape (dsp::Lfo::Shape::drift);
        sway_.clear(); onset_.clear(); held_ = waiting_ = false; now_ = 0; soon_ = -1; rest_ = 0;
    }
    void update (bool now) noexcept override
    {
        const auto op = (Operation) choice (operation);
        effect_.to (op == Operation::muteAll || value (effect) <= -59.99 ? 0.0 : dsp::dbToGain (value (effect)), now);
        level_.to (dsp::dbToGain (value (level)), now); direct_.to (share (direct), now);
        speed_.to (std::exp2 (value (interval) / 12.0), now); spread_.to (share (randdepth), now);
        sway_.set (value (modrate), share (moddepth), now); // 100 %: half a semitone to either side
        lean_.setRate (value (randspeed));
        if (on (hold) != held_)
        {
            held_ = on (hold);
            if (held_)
            {
                for (auto& v : voice_) if (v.choir.awake()) { v.held = false; v.thrown = true; }
                waiting_ = ! grab (1.0); waited_ = -1; soon_ = -1;
            }
            else { waiting_ = false; for (auto& v : voice_) v.held = false; }
        }
        for (auto& v : voice_) v.choir.even (share (autoeq));
        rise_ = 1000.0 / (value (attack) * sampleRate());                       // a straight line
        fall_ = std::pow (10.0, -3.0 * 1000.0 / (value (decay) * sampleRate())); // -60 dB after Decay
        throw_ = std::pow (10.0, -3.0 / (0.060 * sampleRate()));
        mute (now);
    }
    void mute (bool now) noexcept
    {
        const auto op = (Operation) choice (operation);
        dry_.to (held_ && (op == Operation::muteAll || (op == Operation::dryKill && ! waiting_)) ? 0.0 : 1.0, now);
    }
    // Takes what is sounding. In silence the switch waits until a sound has lasted for 400 ms.
    bool grab (double size) noexcept
    {
        if (voice_[(size_t) now_].choir.awake()) now_ ^= 1;
        auto& v = voice_[(size_t) now_];
        if (! v.choir.take (ear_, speed_.value())) return false;
        v.gain = 0.0; v.size = size; v.at = Choir::kChunk; v.held = true; v.thrown = false;
        return true;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            sway_.next();
            const double bent = speed_.next() * (sway_.depth() > 0.0 ? 1.0 + 0.0288811 * sway_.sine() : 1.0), spread = spread_.next(), lean = lean_.next();
            double w = 0.0;
            for (auto& v : voice_)
            {
                if (! v.choir.awake()) continue;
                v.gain = v.held ? std::min (1.0, v.gain + rise_) : v.gain * (v.thrown ? std::min (throw_, fall_) : fall_);
                if (! v.held && v.gain < 1.0e-5) { v.choir.clear(); continue; }
                if (++v.at >= Choir::kChunk) { v.at = 0; v.choir.render (v.chunk.data(), bent, spread, lean, noise_); }
                w += v.size * v.gain * v.chunk[(size_t) v.at];
            }
            const double middle = 0.5 * ((double) l[i] + r[i]);
            ear_.write (middle);
            if (! held_)
            {
                // A note has come: once it has lasted for 400 ms it is what lies under the playing.
                if (onset_.step (middle) && soon_ < 0) { soon_ = ear_.samples(); rest_ = 0; voice_[(size_t) (now_ ^ 1)].thrown = true; }
                if (soon_ >= 0 && --soon_ < 0) { for (auto& v : voice_) v.held = false; grab (kUnder); }
                if (++rest_ == (int) (kRests * sampleRate())) for (auto& v : voice_) v.held = false;
                rest_ = std::min (rest_, 1 << 29);
            }
            if (waiting_)
            {
                if (waited_ < 0 && std::abs (middle) > 1.0e-3) waited_ = 0;
                if (waited_ >= 0 && ++waited_ >= ear_.samples()) { waiting_ = ! grab (1.0); waited_ = -1; mute (false); }
            }
            const double dry = dry_.next() * direct_.next(), g = level_.next(), e = effect_.next();
            l[i] = (float) (g * (dry * l[i] + e * w)); r[i] = (float) (g * (dry * r[i] + e * w));
        }
    }

    Ear ear_;
    std::array<Voice, 2> voice_;
    Ramp dry_;
    Glide effect_, direct_, level_, speed_, spread_;
    Sweep sway_;
    dsp::Lfo lean_;
    Onset onset_;
    dsp::Noise noise_;
    bool held_ = false, waiting_ = false;
    int now_ = 0, waited_ = -1, soon_ = -1, rest_ = 0;
    double rise_ = 0.0, fall_ = 0.0, throw_ = 0.0;
};
} // namespace

void addHeldChord (Registry& r)
{
    EffectInfo i;
    i.id = "delay.held"; i.name = "Held Chord";
    i.reference = "Line 6 HX Poly Sustain";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Mono, like the original. It takes the last 400 ms before the switch and holds their steadiest part; a beat between two notes is only partly kept. "
             "Pressed in silence, it waits for a sound of that length. While Hold is off, every note that lasts is laid softly under the playing until the next one comes.";
    i.params = {
        holdParam(), { "interval", "Interval", Unit::semitones, -24.0f, 24.0f, 0.0f }, effectParam (-3.0), { "attack", "Attack", Unit::milliseconds, 5.0f, 4000.0f, 250.0f, 0.35f },
        { "decay", "Decay", Unit::milliseconds, 20.0f, 10000.0f, 900.0f, 0.35f }, modDepthParam (15.0), hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.5, 0.35, true),
        percentParam ("randdepth", "Random Depth", 25.0), hertzParam ("randspeed", "Random Speed", 0.1, 20.0, 3.0, 0.4), percentParam ("autoeq", "Auto EQ", 40.0), operationParam (2), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<HeldChord> (r, i);
}
} // namespace mr::delay
