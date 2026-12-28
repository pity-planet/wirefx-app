// Three filters that listen to the playing, each in its own way: one follows the
// loudness in real units, one does so with the coarse steps of an early digital rack,
// and one starts the same slow sweep with every note.
#include "FilterBlock.h"
#include "MotionDsp.h"

namespace mr::filter
{
namespace
{
// --- Follow Filter ------------------------------------------------------------------
class FollowFilter : public FilterBlock
{
public:
    enum Param { frequency, q, sensitivity, attack, decay, mode, mix, level, depth, direction, gain };
    explicit FollowFilter (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.05 + ringSeconds (std::max (kLowest, target (frequency) * (selected (direction) == 0 ? 1.0 : std::exp2 (-0.6 * target (depth)))), std::max (target (q), 0.7071)); }

protected:
    static constexpr double kLowest = 20.0;         // Hz; a filter that closes stops here
    void start() override { for (auto& s : side_) { s.first.prepare (rate()); s.second.prepare (rate()); } window_.prepare (rate(), 10.0); }
    void clear() noexcept override { for (auto& s : side_) { s.first.reset(); s.second.reset(); } window_.reset(); level_ = 0.0; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { Blend b = mixAndLevel (mix, level); b.wet *= dsp::dbToGain (value (gain)); return b; }
    void listen (const double* l, const double* r, int n) noexcept override { window_.add (l, r, n); }
    void control() noexcept override
    {
        // One full unit is a sine of -12 dBFS; with Sensitivity and Depth at 10 it moves the
        // cutoff by 4 octaves. Sensitivity says how loud one has to play, Depth how far it goes.
        const double now = window_.portion() / (0.25 * std::sqrt (0.5));
        level_ += (1.0 - std::exp (-1000.0 / (value (now > level_ ? attack : decay) * tickRate()))) * (now - level_);
        const double turn = way_.toward (selected (direction) == 0 ? 1.0 : -1.0, 5.0, tickRate(), fresh());
        const double octaves = 0.4 * value (depth) * std::min (0.1 * value (sensitivity) * level_, 1.5) * turn;
        const double hz = std::clamp (value (frequency) * std::exp2 (octaves), kLowest, 16000.0);
        // Four poles: a maximally flat pair and one that carries the Q. The band-pass is
        // the second pair alone.
        outputs_.choose (selected (mode), tickRate(), fresh());
        const double lp = outputs_.low.value, bp = outputs_.band.value, hp = outputs_.high.value;
        const Shape first { hz, 0.7071, lp, 0.0, hp, bp }, second { hz, value (q), lp, bp, hp, 0.0 };
        for (auto& s : side_) { s.first.aim (first, fresh() ? 0 : kTick); s.second.aim (second, fresh() ? 0 : kTick); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.second.process (s.first.process (in[i]));
    }

private:
    struct Side { SweptFilter first, second; };
    std::array<Side, 2> side_;
    PowerWindow window_;
    Outputs outputs_;
    Ease way_;
    double level_ = 0.0;
};

// --- Rack Follower ---------------------------------------------------------------------
class RackFollower : public FilterBlock
{
public:
    enum Param { sens, frequency, resonance, direction, mix, level, attack, release };
    explicit RackFollower (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.1; }
    static constexpr int kSteps = 64;
    static constexpr double kUpdates = 600.0;       // per second: every 80 samples at 48 kHz

protected:
    void start() override
    {
        // Elliptic low-pass of fourth order, 0.3 dB of ripple, 45 dB of rejection, 3 dB
        // down at 18 kHz: the converters of a unit that samples at 37.1 kHz.
        struct Pair { double zero, pole, q; };
        static constexpr Pair pairs[2] { { 4.291653, 0.640152, 0.688695 }, { 1.875906, 0.959517, 3.127251 } };
        const double corner = std::tan (kPi * 18000.0 / rate());
        for (auto& s : side_)
        {
            for (size_t k = 0; k < 2; ++k)
            {
                const double through = k == 0 ? std::pow (10.0, -0.3 / 20.0) : 1.0, part = pairs[k].pole / pairs[k].zero;
                s.bandLimit[k].prepare (rate());
                s.bandLimit[k].aim ({ std::atan (corner * pairs[k].pole) * rate() / kPi, pairs[k].q, through, 0.0, through * part * part, 0.0 }, 0);
            }
            s.filter.prepare (rate());
        }
        clock_.prepare (rate());
        hush_ = std::exp (-1.0 / (0.040 * rate()));
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { for (auto& b : s.bandLimit) b.reset(); s.filter.reset(); s.dust = dsp::Noise (0x3A7u); s.loud = 0.0; }
        clock_.reset(); quick_ = slow_ = 0.0;
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void listen (const double* l, const double* r, int n) noexcept override
    {
        // Fast up. Two memories on the way down: the second one fills only while a note is
        // held, so short notes close the filter in the time of Release (60 ms) and long ones in
        // eight times that.
        for (int i = 0; i < n; ++i)
        {
            const double x = std::max (std::abs (l[i]), std::abs (r[i]));
            quick_ = x > quick_ ? quick_ + up_ * (x - quick_) : quick_ * fall_;
            slow_ = quick_ > slow_ ? slow_ + charge_ * (quick_ - slow_) : slow_ * hold_;
        }
    }
    void control() noexcept override
    {
        constexpr Rail full { 1.0, 0.2 };
        if (moved (attack))  up_ = 1.0 - std::exp (-1000.0 / (value (attack) * rate()));
        if (moved (release)) 
        {
            // The second memory fills in about four times Release and empties in eight.
            const double samples = 0.001 * value (release) * rate();
            fall_ = std::exp (-1.0 / samples); hold_ = std::exp (-1.0 / (8.33 * samples)); charge_ = 1.0 - std::exp (-1.0 / (4.17 * samples));
        }
        clock_.setRate (kUpdates);
        if (fresh() || clock_.advance (kTick))
        {
            // New coefficients at once, 64 places between 250 Hz and 2.8 kHz: the fine
            // zipper of the sweep belongs to it.
            const double sweep = value (sens) / 10.0 * full (std::max (quick_, slow_) / 0.3);
            const double where = std::clamp (value (frequency) / 10.0 + (selected (direction) == 0 ? sweep : -sweep), 0.0, 1.0);
            const double hz = blendLog (250.0, 2800.0, std::round (where * (kSteps - 1)) / (kSteps - 1));
            const Shape s { hz, 2.0 + 0.7 * value (resonance), 0.0, kPeak, 0.0, 0.0 };
            for (auto& side : side_) side.filter.aim (s, 0);
        }
        wet_[0] = wet_[1]; wet_[1] = value (mix) / 100.0;
        if (fresh()) wet_[0] = wet_[1];
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            // A compander hides its noise under the signal and takes it along when that ends.
            const double limited = s.bandLimit[1].process (s.bandLimit[0].process (in[i]));
            s.loud = std::max (std::abs (limited), s.loud * hush_);
            const double x = limited + s.loud * 1.6e-4 * s.dust.next();
            const double share = wet_[0] + (wet_[1] - wet_[0]) * (place() + i + 1) / kTick;
            out[i] = x * (1.0 - 0.8 * share) + s.filter.process (x) * share;
        }
    }

private:
    static constexpr double kPeak = 3.8;
    struct Side { std::array<SweptFilter, 2> bandLimit; SweptFilter filter; dsp::Noise dust { 0x3A7u }; double loud = 0.0; };
    std::array<Side, 2> side_;
    StepClock clock_;
    double quick_ = 0.0, slow_ = 0.0, up_ = 1.0, fall_ = 0.0, hold_ = 0.0, charge_ = 1.0, hush_ = 0.0;
    double wet_[2] { 0.0, 0.0 };
};

// --- Bloom Filter ------------------------------------------------------------------------
class BloomFilter : public FilterBlock
{
public:
    enum Param { frequency, q, speed, mode, mix, level };
    explicit BloomFilter (const EffectInfo& i) : FilterBlock (i) { glide (speed, 0.0); }
    double tailSeconds() const noexcept override { return 0.02 + ringSeconds (cutoff (target (frequency), 0.0), sharpness (target (q))); }

protected:
    // Closed and open: 180 Hz and 5 kHz in the middle of the Frequency control, two octaves
    // either way at its ends.
    static double cutoff (double knob, double open) noexcept { return std::exp2 (0.4 * (knob - 5.0)) * blendLog (180.0, 5000.0, open); }
    static double sharpness (double knob) noexcept { return blendLog (0.6, 10.0, knob / 10.0); }
    void start() override { for (auto& s : side_) s.prepare (rate()); onset_.prepare (rate()); }
    void clear() noexcept override { for (auto& s : side_) s.reset(); onset_.reset(); done_ = jump_ = last_ = 0.0; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void listen (const double* l, const double* r, int n) noexcept override { onset_.add (l, r, n); }
    void control() noexcept override
    {
        // The sweep covers nine tenths of its way in the time on the display, on a log axis.
        const bool begins = onset_.portion() && ! fresh(), turned = selected (mode) != mode_;
        mode_ = selected (mode);
        if (begins) done_ = 0.0;
        else done_ += (1.0 - std::exp (-std::log (10.0) * 1000.0 / (value (speed) * tickRate()))) * (1.0 - done_);
        const double open = mode_ == 0 ? done_ : 1.0 - done_;
        const double goal = std::log (cutoff (value (frequency), open));
        // The way back to the start takes 3 ms: quick enough for a pick, and no click.
        if (fresh()) jump_ = 0.0;
        else if (begins || turned) jump_ = last_ - goal;
        else jump_ *= std::exp (-1000.0 / (3.0 * tickRate()));
        last_ = goal + jump_;
        const double hz = std::min (std::exp (last_), 18000.0);
        const double sharp = sharpness (value (q));
        const Shape s { hz, sharp, std::pow (std::max (sharp, 1.0), -0.35), 0.0, 0.0, 0.0 };
        for (auto& f : side_) f.aim (s, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        SweptFilter& f = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = f.process (in[i]);
    }

private:
    std::array<SweptFilter, 2> side_;
    OnsetDetector onset_;
    double done_ = 0.0, last_ = 0.0, jump_ = 0.0;   // share of the way; logarithm of the cutoff; what is left of a jump
    int mode_ = 0;
};
} // namespace

void addFollowFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-follow"; i.name = "Follow Filter"; i.category = "Filter"; i.reference = "Line 6 Autofilter";
    i.method = Method::behavioural;
    i.note = "Only the names of the original's controls are published, and what each does here is our reading of its name. The detector of 10 ms, four poles for LP and HP, the ranges and the sweep of 4 octaves for a sine of -12 dBFS are our own.";
    i.params = { logDial ("frequency", "Frequency", Unit::hertz, 50.0f, 5000.0f, 250.0f), { "q", "Q", Unit::none, 0.5f, 15.0f, 3.0f, logSkew (0.5, 15.0), {}, false }, knob ("sensitivity", "Sensitivity", 5.0f),
                 logDial ("attack", "Attack", Unit::milliseconds, 1.0f, 200.0f, 10.0f), logDial ("decay", "Decay", Unit::milliseconds, 20.0f, 2000.0f, 200.0f), choice ("mode", "Mode", { "LP", "BP", "HP" }, 0),
                 percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f), knob ("depth", "Freq Depth", 10.0f), choice ("direction", "Direction", { "Up", "Down" }, 0), decibels ("gain", "Filter Gain", -12.0f, 12.0f, 0.0f) };
    addBlock<FollowFilter> (r, i);
}

void addRackFollower (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-rack"; i.name = "Rack Follower"; i.category = "Filter"; i.reference = "Korg A3 (envelope filter effect)";
    i.method = Method::behavioural;
    i.note = "An interpretation: no parameter list of the original's auto-wah was found. The bandwidth of 18 kHz is published; the 64 steps every 1.7 ms, the noise that hides under the signal, "
             "the release that depends on how long a note was held, and all ranges are our own.";
    i.params = { knob ("sens", "Sensitivity", 5.0f), knob ("frequency", "Frequency", 3.0f), knob ("resonance", "Resonance", 6.0f), choice ("direction", "Direction", { "Up", "Down" }, 0),
                 percent ("mix", "Mix", 85.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f), logDial ("attack", "Attack", Unit::milliseconds, 1.0f, 200.0f, 4.0f), logDial ("release", "Release", Unit::milliseconds, 10.0f, 1000.0f, 60.0f) };
    addBlock<RackFollower> (r, i);
}

void addBloomFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-bloom"; i.name = "Bloom Filter"; i.category = "Filter"; i.reference = "Line 6 Slow Filter";
    i.method = Method::behavioural;
    i.note = "Controls and the way it is triggered are published. The sweep times, the two cutoffs and the note detector (twice the level within 10 ms, 30 ms between two notes) are our own.";
    i.params = { knob ("frequency", "Frequency", 5.0f), knob ("q", "Q", 4.0f), logDial ("speed", "Speed", Unit::milliseconds, 20.0f, 4000.0f, 400.0f, true), choice ("mode", "Mode", { "Up", "Down" }, 0),
                 percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<BloomFilter> (r, i);
}
} // namespace mr::filter
