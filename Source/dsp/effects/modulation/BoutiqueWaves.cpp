// A chorus whose clock can be thrown over, and a phaser with eight kinds of weather.
#include "Boutique.h"
#include "Bucket.h"
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

// --- crooked wave --------------------------------------------------------------------------
class CrookedWave : public ModEffect
{
public:
    enum Param { offset, speed, depth, mix, wave, tone, havoc, spread, level, notes };
    explicit CrookedWave (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    static constexpr double kTicks = 512.0;
    void build() override
    {
        // A low ceiling, and the hiss of a chip that is asked for more than it can do.
        for (size_t s = 0; s < 2; ++s) { side_[s].over.setFactor (factor()); side_[s].line.prepare ({ 1024, 2.6, 0.004 }, rate(), 0x3D7Bu + (uint32_t) s * 0x1111u); }
        turn_.prepare (fs()); bright_.seconds (fs(), 0.01); follow_ = 1.0 - std::exp (-1.0 / (0.03 * fs()));
        for (auto& l : lean_) l.seconds (fs(), 0.0012);
        up_ = 1.0 - std::exp (-1.0 / (0.22 * fs())); down_ = 1.0 - std::exp (-1.0 / (0.30 * fs()));
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.reset();
        turn_.reset(); rush_ = picked (havoc) ? 1.0 : 0.0; bright_.snap (picked (tone)); loud_ = 0.0;
        for (auto& l : lean_) l.snap (0.0);
    }
    void unlink() noexcept override { side_[1] = side_[0]; lean_[1] = lean_[0]; }
    bool mayLink() const noexcept override { return target (spread) <= 0.0 && value (spread) <= 0.0; }
    void dials() noexcept override
    {
        to (centre_, std::log2 (0.001 * value (offset))); to (swing_, 1.15 * value (depth) / 100.0);
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 15.0));
        const movement::EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, 1.12 * b.wet); to (level_, dsp::dbToGain (value (level)));
        apart_ = value (spread) / 360.0;
    }
    void beforeBlock (int n) noexcept override { if (rush_ < 0.001) followSong (turn_, notes, n); else turn_.release(); }
    double shaped (double p) const noexcept
    {
        const int w = picked (wave);
        return w == 0 ? triangle (p) : (w == 1 ? (p < 0.5 ? 1.0 : -1.0) : sine (p));
    }
    void frame (double& l, double& r) noexcept override
    {
        // The foot on the switch: up to ten times the speed, and it takes a moment to get there and back.
        const double goal = picked (havoc) ? 1.0 : 0.0;
        rush_ += (goal > rush_ ? up_ : down_) * (goal - rush_);
        const double centre = centre_.next(), swing = swing_.next(), dry = dry_.next(), wet = wet_.next(), level = level_.next();
        const double corner = 2300.0 * std::exp2 (1.35 * bright_.next (picked (tone)));
        if (std::abs (corner - corner_) > 0.01) { corner_ = corner; for (auto& s : side_) { s.in.set (rate(), corner, 0.6); s.out.set (rate(), corner, 0.9); } }
        loud_ += follow_ * (std::min (1.0, 0.5 * (std::abs (l) + std::abs (r))) - loud_);
        const auto run = [&] (size_t which, double x) noexcept
        {
            Side& s = side_[which];
            // The clock moves, not the reading place: the pitch goes up while old buckets are emptied faster.
            const double seconds = std::clamp (std::exp2 (centre + swing * lean_[which].next (shaped (turn_.at (which == 0 ? 0.0 : apart_)))), 0.0015, 0.12);
            const double clock = kTicks / seconds;
            return level * s.over.process (x, [&] (double v) noexcept
            {
                return dry * v + wet * s.out.process (s.line.process (1.25 * s.in.process (v).low, clock, loud_)).low;
            });
        };
        l = run (0, l);
        r = linked() ? l : run (1, r);
        turn_.advance (1.0 + 9.0 * rush_ * rush_);
    }

    struct Side
    {
        void reset() noexcept { over.reset(); line.reset(); in.reset(); out.reset(); }
        dsp::Oversampler over;
        Bucket line;
        dsp::Svf in, out;
    };
    std::array<Side, 2> side_;
    std::array<Lag, 2> lean_;
    Phase turn_;
    Lag bright_;
    Ramp centre_, swing_, dry_, wet_, level_;
    double rush_ = 0.0, up_ = 0.0, down_ = 0.0, follow_ = 0.0, loud_ = 0.0, apart_ = 0.0, corner_ = 0.0;
};

// --- weather phaser ----------------------------------------------------------------------------
class WeatherPhaser : public ModEffect
{
public:
    enum Param { speed, wave, regeneration, depth, source, sensitivity, decay, centre, point, emphasis, stages, output, spread, mix, level, notes };
    explicit WeatherPhaser (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    enum Wave { wTriangle, wSine, wUp, wDown, wSquare, wHold, wSlope, wSteps };
    static constexpr double kFarads = 15.0e-9;
    static constexpr std::array<double, 8> kPattern { -1.0, 0.25, -0.45, 0.9, -0.75, 0.6, 0.0, 1.0 };

    struct Side
    {
        void reset() noexcept { over.reset(); still(); }
        void still() noexcept { for (auto& s : stage) s.reset(); low.reset(); back = 0.0; }
        dsp::Oversampler over;
        std::array<AllPass, 8> stage;
        dsp::OnePole low;
        double back = 0.0;
    };
    void build() override
    {
        for (auto& s : side_) { s.over.setFactor (factor()); for (auto& a : s.stage) a.prepare (rate(), kFarads); s.low.set (rate(), 110.0); }
        turn_.prepare (fs()); route_.prepare (fs()); envelope_.prepare (fs());
        for (auto& l : sway_) l.seconds (fs(), 0.0025);
        hot_.seconds (fs(), 0.01); aside_.seconds (fs(), 0.01);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.reset();
        turn_.reset(); envelope_.reset(); noise_ = dsp::Noise (0x77E1u); held_ = noise_.next(); next_ = noise_.next();
        route_.snap (routing()); hot_.snap (picked (emphasis)); aside_.snap (0.0);
        for (size_t s = 0; s < 2; ++s) sway_[s].snap (lean (s));
    }
    void unlink() noexcept override { side_[1] = side_[0]; sway_[1] = sway_[0]; }
    bool mayLink() const noexcept override { return picked (source) != 0 || (target (spread) <= 0.0 && value (spread) <= 0.0); }
    int routing() const noexcept { return picked (stages) * 4 + picked (point); }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 25.0));
        envelope_.set (6.0, value (decay));
        const double loop = 0.93 * value (regeneration) / 100.0, trim = 1.15 * std::sqrt (1.0 - 0.8 * loop * loop);
        to (regen_, loop); to (reach_, 2.3 * value (depth) / 100.0); to (middle_, std::log2 (160.0) + 4.6 * value (centre) / 100.0);
        const movement::EvenBlend b (value (mix));
        to (dry_, trim * b.dry); to (wet_, trim * b.wet); to (level_, dsp::dbToGain (value (level)));
        gain_ = dsp::dbToGain (-14.0 + 0.44 * value (sensitivity));
        apart_ = value (spread) / 360.0;
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }

    // Where the sweep of one side stands, -1 to 1.
    double lean (size_t which) const noexcept
    {
        if (picked (source) == 1) return 2.0 * std::min (1.0, gain_ * envelope_.value()) - 1.0;
        if (picked (source) == 2) return 0.0;
        const double p = turn_.at (which == 0 ? 0.0 : apart_), q = turn_.at();
        const double turned = which == 0 ? 1.0 : 1.0 - 4.0 * apart_;       // chance cannot be read ahead: the other side leans the other way
        switch (picked (wave))
        {
            case wTriangle: return triangle (p);
            case wSine:     return sine (p);
            case wUp:       return 2.0 * p - 1.0;
            case wDown:     return 1.0 - 2.0 * p;
            case wSquare:   return p < 0.5 ? 1.0 : -1.0;
            case wHold:     return turned * held_;
            case wSlope:    return turned * dsp::lerp (held_, next_, q * q * (3.0 - 2.0 * q));
            default:        return kPattern[(size_t) std::min (7, (int) (8.0 * p))];
        }
    }
    void frame (double& l, double& r) noexcept override
    {
        envelope_.process (0.5 * std::abs (l + r));
        if (route_.step (routing())) for (auto& s : side_) s.still();
        const int count = route_.now() >= 4 ? 8 : 4, entry = (route_.now() & 3) * count / 4;
        const double there = route_.gain(), reach = reach_.next(), middle = middle_.next(), dry = dry_.next(), wet = wet_.next(), level = level_.next();
        // Emphasis drives the loop beyond the point of singing, but only while something is played.
        const double hot = hot_.next (picked (emphasis)) * std::min (1.0, envelope_.value() / 0.03);
        const double loop = regen_.next() * (1.0 + 0.55 * hot), drive = (1.0 + 5.0 * hot) / 1.6, size = 1.6 / (1.0 + 2.2 * hot);
        const auto run = [&] (size_t which, double x) noexcept
        {
            Side& s = side_[which];
            const double hz = std::clamp (std::exp2 (middle + reach * sway_[which].next (lean (which))), 40.0, 0.4 * fs());
            const double g = 2.0 * kPi * hz * kFarads;
            const double y = s.over.process (x, [&] (double v) noexcept
            {
                double a = v;
                for (int k = 0; k < count; ++k)
                {
                    if (k == entry) a += loop * s.back;
                    a = s.stage[(size_t) k].run (a, g);
                }
                s.back = size * soft (drive * s.low.high (a));
                return dry * v + wet * a;
            });
            return level * dsp::lerp (x, y, there);
        };
        l = run (0, l);
        r = linked() ? l : run (1, r);
        const double pan = aside_.next (picked (output) == 1 && picked (source) == 0 ? 0.9 * sine (turn_.at()) : 0.0);
        if (std::abs (pan) > 1.0e-6) { const Place p (pan); l *= p.left; r *= p.right; }
        const double before = turn_.at();
        turn_.advance();
        if (turn_.at() < before - 0.5) { held_ = next_; next_ = noise_.next(); }
    }

    std::array<Side, 2> side_;
    std::array<Lag, 2> sway_;
    Phase turn_;
    parts::Changeover route_;
    dsp::Envelope envelope_;
    dsp::Noise noise_;
    Lag hot_, aside_;
    Ramp regen_, reach_, middle_, dry_, wet_, level_;
    double held_ = 0.0, next_ = 0.0, gain_ = 1.0, apart_ = 0.0;
};
} // namespace

void addCrookedWave (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.crooked-wave";
    i.name = "Crooked Wave";
    i.reference = "Caroline Guitar Company Somersault";
    i.method = Method::behavioural;
    i.note = "A lo-fi chorus and vibrato whose delay chip runs on a clock that bends, with a switch that makes the wave race while it is held. "
             "Our own design after the published controls; the sine wave and Spread are additions.";
    i.params = {
        dial ("offset", "Offset", Unit::milliseconds, 3.0f, 50.0f, 26.0f, 0.5f),
        hertz ("speed", "Speed", 0.1f, 12.0f, 1.6f, 0.3f, true),
        percent ("depth", "Depth", 80.0f),
        percent ("mix", "Mix", 60.0f),
        choice ("wave", "Wave", { "Triangle", "Square", "Sine" }, 1),
        choice ("tone", "Tone", { "Dark", "Bright" }, 1),
        toggle ("havoc", "Havoc", false),
        degrees ("spread", "Spread", 90.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<CrookedWave> (r, i);
}

void addWeatherPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.weather-phaser";
    i.name = "Weather Phaser";
    i.reference = "KMA Machines Horizont";
    i.method = Method::behavioural;
    i.note = "A stereo phaser with eight wave shapes, an envelope or a hand to sweep it, a choice of where the feedback enters and an emphasis that drives "
             "it into fuzz. Our own design after the published controls; the eight-stage setting and the step pattern are ours.";
    i.params = {
        hertz ("speed", "Speed", 0.05f, 25.0f, 0.9f, 0.25f, true),
        choice ("wave", "Wave", { "Triangle", "Sine", "Ramp up", "Ramp down", "Square", "Sample and hold", "Random slope", "Steps" }, 0),
        percent ("regeneration", "Regeneration", 72.0f),
        percent ("depth", "Depth", 80.0f),
        choice ("source", "Sweep", { "LFO", "Envelope", "Manual" }, 0),
        percent ("sensitivity", "Sensitivity", 50.0f),
        dial ("decay", "Decay", Unit::milliseconds, 30.0f, 1500.0f, 250.0f, 0.4f),
        percent ("centre", "Manual", 50.0f),
        choice ("point", "Feedback To", { "Stage 1", "Stage 2", "Stage 3", "Stage 4" }, 0),
        toggle ("emphasis", "Emphasis", false),
        choice ("stages", "Stages", { "4", "8" }, 1),
        choice ("output", "Output", { "Stereo", "Panning" }, 0),
        degrees ("spread", "Spread", 90.0f),
        percent ("mix", "Mix", 50.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<WeatherPhaser> (r, i);
}
} // namespace mr::modulation
