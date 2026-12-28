// Three filters on the move: a phasey pair that can go wild, two that sway against
// each other on either side, and one that jumps.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

double withinReach (double hz, double fs) noexcept { return std::clamp (hz, 30.0, 0.42 * fs); }

// --- saucer warble --------------------------------------------------------------------
class SaucerWarble : public ModEffect
{
public:
    enum Param { speed, depth, centre, q, mix, level, notes };
    explicit SaucerWarble (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    static constexpr double kOctaves = 2.0;        // reach either way at full depth
    static constexpr double kWobble = 35.0;        // cents either way at full depth
    static constexpr double kLongest = 2.5e-3;     // seconds of delay either way, which limits the wobble of slow sweeps

    struct Side
    {
        void reset() noexcept { for (auto& p : pair) p.reset(); line.reset(); }
        std::array<Tuned, 2> pair;
        dsp::DelayLine line;
    };
    void build() override { turn_.prepare (fs()); sway_.seconds (fs(), 0.05); for (auto& s : side_) s.line.prepare ((int) (2.0 * kLongest * fs()) + 8); }
    void clear() noexcept override { turn_.reset(); sway_.snap (wantedSway_); for (auto& s : side_) s.reset(); }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.1, 12.0), x = value (depth) / 100.0;
        turn_.setHz (hz);
        const double loop = 0.8 * x * std::sqrt (x), share = 0.2 + 0.8 * x;
        to (reach_, kOctaves * x); to (centre_, std::log2 (value (centre))); to (q_, value (q)); to (loop_, loop); to (share_, share);
        wantedSway_ = std::min (kLongest, x * x * (centsToRatio (kWobble) - 1.0) / (2.0 * kPi * hz)) * fs();
        const Blend b (value (mix));
        const double trim = 1.1 * std::sqrt (1.0 - loop * loop) / (1.0 + share);
        to (dry_, b.dry); to (wet_, b.wet * trim); to (level_, dsp::dbToGain (value (level)) / std::hypot (b.dry, b.wet));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    double run (Side& s, double x, const Tuned::Tuning& t, double loop, double share, double delay) noexcept
    {
        // Two all-pass pairs at one frequency are back in phase there and opposed on
        // either side of it: a peak between two notches. The loop sharpens it.
        double slope = 1.0, offset = 0.0;
        for (const auto& p : s.pair) { const double m = 1.0 - 2.0 * p.slope (t); offset = m * offset - 2.0 * p.offset (t); slope *= m; }
        const double e = (x + loop * offset) / (1.0 - loop * slope);
        double y = e;
        for (auto& p : s.pair) y -= 2.0 * p.band (t, y);
        s.line.push (e + share * y);
        return s.line.read (delay);
    }
    void frame (double& l, double& r) noexcept override
    {
        const double v = sine (turn_.at());
        turn_.advance();
        const Tuned::Tuning t (Tuned::tangent (fs(), withinReach (std::exp2 (centre_.next() + reach_.next() * v), fs())), q_.next());
        const double loop = loop_.next(), share = share_.next(), delay = 1.0 + sway_.next (wantedSway_) * (1.0 - v); // the pitch sways against the filter
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        l = dry * l + wet * run (side_[0], l, t, loop, share, delay);
        r = linked() ? l : dry * r + wet * run (side_[1], r, t, loop, share, delay);
    }

    Phase turn_;
    std::array<Side, 2> side_;
    Lag sway_;
    Ramp dry_, wet_, level_, reach_, centre_, q_, loop_, share_;
    double wantedSway_ = 0.0;
};

// --- twin sweep ---------------------------------------------------------------------------
class TwinSweep : public ModEffect
{
public:
    enum Param { speed, depth, centre, q, mix, level, notes };
    explicit TwinSweep (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    static constexpr double kOctaves = 2.0;

    void build() override { turn_.prepare (fs()); }
    void clear() noexcept override { turn_.reset(); for (auto& b : band_) b.reset(); }
    bool mayLink() const noexcept override { return false; } // the sides are never the same
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 12.0));
        to (reach_, kOctaves * value (depth) / 100.0); to (centre_, std::log2 (value (centre))); to (q_, value (q));
        const EvenBlend b (value (mix));
        // A narrow band lets less through: half of that loss in decibels is made up.
        to (dry_, b.dry); to (wet_, b.wet * std::pow (value (q), 0.25) * 1.2); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double v = reach_.next() * sine (turn_.at()), centre = centre_.next(), q = q_.next();
        turn_.advance();
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        l = dry * l + wet * band_[0].band ({ Tuned::tangent (fs(), withinReach (std::exp2 (centre + v), fs())), q }, l);
        r = dry * r + wet * band_[1].band ({ Tuned::tangent (fs(), withinReach (std::exp2 (centre - v), fs())), q }, r);
    }

    Phase turn_;
    std::array<Tuned, 2> band_;
    Ramp dry_, wet_, level_, reach_, centre_, q_;
};

// --- tumble filter ------------------------------------------------------------------------------
class TumbleFilter : public ModEffect
{
public:
    enum Param { speed, depth, centre, q, mix, level, glide, notes };
    explicit TumbleFilter (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    static constexpr double kOctaves = 2.5;

    void build() override { clock_.prepare (fs()); }
    void clear() noexcept override
    {
        clock_.reset();
        random_ = dsp::Noise (0x51D7u);
        thrown_ = random_.next(); last_ = 0.0; back_ = false;
        at_.snap (height());
        for (auto& f : filter_) f.reset();
    }
    void dials() noexcept override
    {
        clock_.setHz (sweepHz (notes, value (speed), 0.2, 16.0));
        reach_ = kOctaves * value (depth) / 100.0;
        root_ = std::log2 (value (centre)); to (q_, value (q));
        at_.seconds (fs(), std::max (value (glide), 0.1) * 1.0e-3 / 4.6); // the way is made to 1 % after the glide time
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet / std::sqrt (std::max (1.0, value (q)))); to (level_, dsp::dbToGain (value (level)) * 1.5);
    }
    void beforeBlock (int n) noexcept override { followSong (clock_, notes, n); }
    double height() const noexcept { return root_ + reach_ * thrown_; }
    void frame (double& l, double& r) noexcept override
    {
        // A step begins where the clock comes round. While it is being pulled into line with
        // the song it may slip back over the edge, and that step has had its throw.
        const double p = clock_.at();
        if (p - last_ > 0.5) back_ = true;
        else if (last_ - p > 0.5) { if (! back_) thrown_ = random_.next(); back_ = false; }
        last_ = p;
        clock_.advance();
        const double hz = withinReach (std::exp2 (at_.next (height())), fs());
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        const double q = q_.next();
        for (auto& f : filter_) f.set (fs(), hz, q);
        l = dry * l + wet * filter_[0].process (l).low;
        r = dry * r + wet * filter_[1].process (r).low;
    }

    Phase clock_;
    dsp::Noise random_;
    Lag at_;
    std::array<dsp::Svf, 2> filter_;
    Ramp dry_, wet_, level_, q_;
    double thrown_ = 0.0, last_ = 0.0, reach_ = 1.0, root_ = 9.5;
    bool back_ = false;
};
} // namespace

void addSaucerWarble (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.warble-filter";
    i.name = "Saucer Warble";
    i.method = Method::behavioural;
    i.note = "Built from a short published description: mild and phasey at low depth, extreme at full depth. Structure and ranges are our own. "
             "Two all-pass pairs, a loop around them and a small delay are swept together; Depth sets the width of the sweep, the resonance, how deep the notches are, and at its upper end up to 35 cents of pitch movement. Level and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.1f, 12.0f, 1.5f, 0.279f, true),
        percent ("depth", "Depth", 70.0f),
        hertz ("freq", "Frequency", 150.0f, 3000.0f, 700.0f, 0.408f, false),
        dial ("q", "Q", Unit::ratio, 0.5f, 12.0f, 4.0f, 0.391f),
        percent ("mix", "Mix", 70.0f),
        decibels ("level", "Level", -12.0f, 12.0f, -2.0f),
        note(),
    };
    addBlock<SaucerWarble> (r, i);
}

void addTwinSweep (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.twin-sweep";
    i.name = "Twin Sweep";
    i.method = Method::behavioural;
    i.note = "Follows the published description of two wah-like filters on either side that move in opposite positions. Ranges, the sine of the sweep and its two octaves either way at full depth are our choice. Level and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.05f, 12.0f, 1.2f, 0.247f, true),
        percent ("depth", "Depth", 60.0f),
        hertz ("freq", "Frequency", 200.0f, 3000.0f, 800.0f, 0.438f, false),
        dial ("q", "Q", Unit::ratio, 0.7f, 15.0f, 4.0f, 0.401f),
        percent ("mix", "Mix", 60.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        note(),
    };
    addBlock<TwinSweep> (r, i);
}

void addTumbleFilter (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tumble-filter";
    i.name = "Tumble Filter";
    i.method = Method::behavioural;
    i.note = "Follows the published description: a resonant filter that is thrown to another frequency on every step of a clock. "
             "Only a likeness to an old voltage-controlled filter is published, so the two-pole low-pass and the ranges are our choice. Frequencies are drawn evenly over the octaves, 2.5 either way at full depth, in the same order after every reset. Level, Glide and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.2f, 16.0f, 4.0f, 0.302f, true),
        percent ("depth", "Depth", 70.0f),
        hertz ("freq", "Frequency", 150.0f, 3000.0f, 700.0f, 0.408f, false),
        dial ("q", "Q", Unit::ratio, 0.7f, 15.0f, 5.0f, 0.401f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 1.0f),
        dial ("glide", "Glide", Unit::milliseconds, 0.0f, 50.0f, 3.0f),
        note(),
    };
    addBlock<TumbleFilter> (r, i);
}
} // namespace mr::modulation
