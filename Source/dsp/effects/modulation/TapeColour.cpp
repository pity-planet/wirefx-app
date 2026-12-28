// Tape without echo, a machine in good order: the coat with its memory, the heads, the motor.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

// The coat takes on what the head tells it with a delay of its own: five kinds of particles,
// each of which follows until its limit and then stays where it is until the field has turned
// back. Quiet sounds pass unchanged; loud ones go round a loop instead of along a curve.
class Coat
{
public:
    void prepare (double rate) noexcept { keep_ = std::exp (-2.0 * kPi * 4.0 / rate); reset(); }
    void reset() noexcept { held_ = {}; last_ = 0.0; }
    double process (double field) noexcept
    {
        const double step = field - last_;
        last_ = field;
        double y = 0.0;
        for (size_t i = 0; i < held_.size(); ++i) { held_[i] = std::clamp (keep_ * held_[i] + step, -kLimit[i], kLimit[i]); y += kShare[i] * held_[i]; }
        return y;
    }
private:
    static constexpr std::array<double, 5> kLimit { 0.22, 0.45, 0.85, 1.5, 2.6 }, kShare { 0.17, 0.21, 0.22, 0.20, 0.20 };
    std::array<double, 5> held_ {};
    double last_ = 0.0, keep_ = 1.0;
};

class TapeColour : public ModEffect
{
public:
    enum Param { wow, saturation, speed, texture, lowcut, highcut, level };
    explicit TapeColour (const EffectInfo& i) : ModEffect (i, 4) {}

private:
    static constexpr double kCeiling = 3.0;            // volts at which the tape is full
    static constexpr double kEmphasis = 7.0, kShelf = 3200.0;
    static constexpr double kWowCents = 28.0, kFlutterCents = 14.0; // either way at 7.5 ips and full Wow Flutter
    static constexpr std::array<double, 6> kSpread { 0.8, 1.0, 1.28, 0.85, 1.0, 1.2 }; // reels, then capstan and rollers
    static constexpr int kTune = 16;                   // samples between two settings of the filters while the motor changes speed

    struct Side
    {
        void reset() noexcept
        {
            over.reset(); line.reset(); band.reset(); loud.reset(); dull.reset();
            for (auto* f : { &pre, &post, &bump, &foot }) f->reset();
            loss.reset(); coat.reset();
        }
        dsp::Oversampler over;
        dsp::Biquad pre, post, bump, foot;
        dsp::Svf loss;
        Coat coat;
        dsp::DelayLine line;
        dsp::Envelope loud;
        dsp::OnePole dull;
        parts::WetBand band;
    };

    void build() override
    {
        for (auto& s : side_)
        {
            s.over.setFactor (factor()); s.coat.prepare (rate());
            s.pre.highShelf (rate(), kShelf, 0.7071, kEmphasis); s.post.highShelf (rate(), kShelf, 0.7071, -kEmphasis);
            s.line.prepare ((int) (0.030 * fs()));
            s.loud.prepare (fs()); s.loud.set (4.0, 90.0);
            s.dull.set (fs(), 1800.0);
            s.band.prepare (fs());
        }
        amount_.seconds (fs(), 0.3); motor_.seconds (fs(), 0.08);
        flicker_.prepare (fs(), 9.0, 0x7A9Eu);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.reset();
        amount_.snap (value (wow) / 100.0); motor_.snap (picked (speed));
        for (size_t k = 0; k < wheel_.size(); ++k) wheel_[k].reset (0.37 * (double) k + 0.11);
        stray_ = dsp::Noise (0x3C6Fu); hiss_ = dsp::Noise (0x9E11u); flicker_.reset();
        tick_ = 0; tuned_ = -1.0;
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        const double x = value (saturation) / 100.0;
        const double drive = dsp::dbToGain (-14.0 + 32.0 * x);
        to (in_, drive / kCeiling); to (out_, kCeiling / drive * std::pow (std::max (1.0, drive), 0.55)); // louder, but not by the whole drive
        texture_ = std::sqrt (x) * value (texture) / 100.0; // a tape without a recording on it is silent
        to (level_, dsp::dbToGain (value (level)));
        for (auto& s : side_) s.band.set (value (lowcut), value (highcut));
    }
    // Everything that depends on how fast the tape runs, in octaves above 3.75 ips.
    void tune (double octaves) noexcept
    {
        const double head = 30.0 * std::exp2 (octaves);           // the wave as long as the head: twice the speed, twice the pitch
        const double top = std::min (6500.0 * std::pow (1.75, octaves), 0.45 * fs());
        for (auto& s : side_) { s.bump.peak (fs(), head, 0.9, 3.5); s.foot.highpass (fs(), 0.45 * head, 0.6); s.loss.set (fs(), top, 0.6); }
        const double shake = 1.6 * std::pow (0.6, octaves);       // a slow machine runs less steadily
        double farthest = 0.0;
        const bool first = tuned_ < 0.0;
        const auto lead = [first] (Ramp& r, double v) noexcept { if (first) r.snap (v); else r.set (v, kTune); };
        for (size_t k = 0; k < wheel_.size(); ++k)
        {
            const bool reel = k < 3;
            const double hz = (reel ? 0.7 * std::pow (1.45, octaves) : 6.2 * std::pow (1.26, octaves)) * kSpread[k];
            wheel_[k].set (fs(), hz);
            const double sway = (centsToRatio ((reel ? kWowCents : kFlutterCents) * shake / 3.0) - 1.0) / (2.0 * kPi * hz) * fs();
            farthest += sway;
            lead (sway_[k], sway);
        }
        lead (farthest_, farthest);
        tuned_ = octaves;
    }
    void frame (double& l, double& r) noexcept override
    {
        const double octaves = motor_.next (picked (speed));
        if (tick_ == 0 && std::abs (octaves - tuned_) > 1.0e-5) tune (octaves);
        if (++tick_ == kTune) tick_ = 0;

        double away = farthest_.next();
        for (size_t k = 0; k < wheel_.size(); ++k) away += sway_[k].next() * wheel_[k].next ((k < 3 ? 0.0012 : 0.004) * stray_.next());
        const double delay = 1.0 + amount_.next (value (wow) / 100.0) * away;
        const double hiss = 0.045 * texture_ * hiss_.next();
        const double level = level_.next() * (1.0 + 0.15 * texture_ * std::clamp (flicker_.next(), -2.5, 2.5));
        const double in = in_.next(), out = out_.next();
        const auto run = [&] (Side& s, double x) noexcept
        {
            const double taped = s.over.process (x, [&] (double v) noexcept { return s.post.process (out * soft (s.coat.process (in * s.pre.process (v)))); });
            s.line.push (s.loss.process (s.foot.process (s.bump.process (taped))).low);
            const double y = s.line.read (delay);
            // The particles are heard only where something is recorded, and mostly in the treble.
            const double grain = s.loud.process (std::abs (y)) * hiss;
            return level * s.band.process (y + s.dull.high (grain));
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    std::array<Side, 2> side_;
    std::array<Wheel, 6> wheel_;
    std::array<Ramp, 6> sway_;
    Ramp farthest_;
    dsp::Noise stray_, hiss_;
    SlowNoise flicker_;
    Lag amount_, motor_;
    Ramp in_, out_, level_;
    double texture_ = 0.0, tuned_ = -1.0;
    int tick_ = 0;
};

} // namespace

void addTapeColour (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tape-colour";
    i.name = "Tape Colour";
    i.method = Method::behavioural;
    i.note = "Follows the published controls; speeds and curves are typical tape values chosen by us. Treble emphasis around the coat, whose particles remember where they were pushed, so that loud sounds go round a loop; a head bump at 30, 60 or 120 Hz, treble loss from 6.5, 11 or 20 kHz, reels between 0.5 and 2 Hz and capstan and rollers between 5 and 12 Hz that stray a little. "
             "Texture is hiss and flicker in proportion to the signal, none at Saturation 0. The loop is a simple one of five steps, not a solved model of magnetism. Both sides are moved alike. Level is an addition.";
    i.params = {
        percent ("wow", "Wow Flutter", 45.0f),
        percent ("saturation", "Saturation", 75.0f),
        choice ("speed", "Tape Speed", { "3.75 ips", "7.5 ips", "15 ips" }, 1),
        percent ("texture", "Texture", 60.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 500.0f, 20.0f, 0.387f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 16000.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
    };
    addBlock<TapeColour> (r, i);
}

} // namespace mr::modulation
