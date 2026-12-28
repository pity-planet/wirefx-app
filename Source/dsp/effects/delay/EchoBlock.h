#pragma once
// The frame every block of this family stands in: parameters kept inside their
// ranges, note values from the host's tempo, glides, the mix law, ducking and the
// limiter of the digital loops. See Docs/delay-engine.md.

#include "../../core/CircuitEffect.h"
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <array>
#include <atomic>
#include <cassert>
#include <initializer_list>
#include <utility>

namespace mr::delay
{
using dsp::kPi;
constexpr double kButterworth = 0.70710678118654752;
constexpr double kLongestTail = 30.0; // seconds, told to the host when a loop holds or oscillates

// --- note values ------------------------------------------------------------------
constexpr int kNoteCount = 19;
constexpr std::array<double, kNoteCount> kNoteBeats {
    0.0, 0.125, 1.0 / 6.0, 0.1875, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75,
    1.0, 4.0 / 3.0, 1.5, 2.0, 8.0 / 3.0, 3.0, 4.0, 6.0, 8.0 };

// Milliseconds of a note, moved by octaves until it fits the control's range.
inline double noteMs (int note, double bpm, double minMs, double maxMs) noexcept
{
    double ms = kNoteBeats[(size_t) std::clamp (note, 0, kNoteCount - 1)] * 60000.0 / bpm;
    while (ms > maxMs) ms *= 0.5;
    while (ms < minMs) ms *= 2.0;
    return std::min (ms, maxMs);
}

// --- parameter tables -----------------------------------------------------------------
inline ParamSpec timeParam (const char* id, const char* name, double min, double max, double def, double skew = 0.5)
{
    return { id, name, Unit::milliseconds, (float) min, (float) max, (float) def, (float) skew, {}, true };
}
inline ParamSpec knobParam (const char* id, const char* name, double def) { return { id, name, Unit::none, 0.0f, 10.0f, (float) def }; }
inline ParamSpec percentParam (const char* id, const char* name, double def, double min = 0.0, double max = 100.0) { return { id, name, Unit::percent, (float) min, (float) max, (float) def }; }
inline ParamSpec decibelParam (const char* id, const char* name, double min, double max, double def) { return { id, name, Unit::decibel, (float) min, (float) max, (float) def }; }
inline ParamSpec hertzParam (const char* id, const char* name, double min, double max, double def, double skew, bool sync = false)
{
    return { id, name, Unit::hertz, (float) min, (float) max, (float) def, (float) skew, {}, sync };
}
inline ParamSpec choiceParam (const char* id, const char* name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { id, name, Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices) };
}
inline ParamSpec switchParam (const char* id, const char* name, bool def) { return { id, name, Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f }; }
inline ParamSpec noteParam (const char* id = "note", const char* name = "Note")
{
    return choiceParam (id, name, { "Off", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D",
                                    "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "1/1D", "2/1" }, 0);
}
// Controls that several blocks have in the same form.
inline ParamSpec mixParam (double def)      { return percentParam ("mix", "Mix", def); }
inline ParamSpec feedbackParam (double def) { return percentParam ("feedback", "Feedback", def); }
inline ParamSpec highCutParam (double def = 20000.0)  { return hertzParam ("highcut", "High Cut", 500.0, 20000.0, def, 0.35); }
inline ParamSpec modRateParam()             { return hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.8, 0.35, true); }
inline ParamSpec modDepthParam (double def) { return percentParam ("moddepth", "Mod Depth", def); }
inline ParamSpec duckSensParam()            { return percentParam ("ducksens", "Duck Sens", 50.0); }
inline ParamSpec duckPreParam()             { return percentParam ("duckpre", "Duck Pre", 0.0); }
inline ParamSpec duckPostParam()            { return percentParam ("duckpost", "Duck Post", 0.0); }
inline ParamSpec levelParam()               { return decibelParam ("level", "Level", -24.0, 12.0, 0.0); }
inline ParamSpec scaleParam()               { return percentParam ("scale", "Time Scale", 100.0, 10.0, 100.0); }

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Delay";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}

// --- glides -------------------------------------------------------------------------------
// Exponential approach that comes to rest exactly on its target.
class Glide
{
public:
    void prepare (double sampleRate, double ms) noexcept { s_.prepare (sampleRate, ms); }
    void set (double target) noexcept  { if (target != s_.target()) { s_.set (target); moving_ = true; } }
    void snap (double v) noexcept      { s_.snap (v); moving_ = false; }
    void to (double v, bool now) noexcept { if (now) snap (v); else set (v); }
    bool moving() const noexcept       { return moving_; }
    double value() const noexcept      { return s_.value(); }
    double target() const noexcept     { return s_.target(); }
    double next() noexcept
    {
        if (! moving_) return s_.value();
        const double v = s_.next();
        if (s_.moving()) return v;
        s_.snap (s_.target()); moving_ = false;
        return s_.value();
    }

private:
    dsp::Smoother s_;
    bool moving_ = false;
};

// The time of a delay whose clock is turned while it sounds. What lies in the memory was written with the old clock and is read
// with the new one: let go as fast as a dial can be thrown, it would rush by as a chirp. So it never sounds higher than three times.
class TimeGlide
{
public:
    void prepare (double sampleRate, double ms, double unitsPerSecond) noexcept { ease_ = 1.0 - std::exp (-1000.0 / (ms * sampleRate)); down_ = 1.1 * unitsPerSecond / sampleRate; up_ = 4.0 * down_; }
    void to (double v, bool now) noexcept { goal_ = v; if (now) at_ = v; }
    double value() const noexcept { return at_; }
    double next() noexcept { const double d = goal_ - at_; if (std::abs (d) <= 1.0e-6 * (1.0 + std::abs (goal_))) at_ = goal_; else at_ += std::clamp (ease_ * d, -down_, up_); return at_; }

private:
    double at_ = 0.0, goal_ = 0.0, ease_ = 0.001, down_ = 0.001, up_ = 0.004;
};

// --- the frame ------------------------------------------------------------------------------
// A block implements setup(), clear(), update() and run().
class EchoBlock : public Effect
{
public:
    explicit EchoBlock (const EffectInfo& info)
    {
        for (const auto& p : info.params) params_.push_back ({ p.min, p.max, p.def });
    }

    void prepare (double sampleRate, int) final { fs_ = sampleRate; setup(); reset(); }
    void reset() noexcept final                 { clear(); fresh_ = dirty_ = true; }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) params_.size()) return;
        Param& p = params_[(size_t) index];
        const float v = wanted > p.min ? (wanted < p.max ? wanted : p.max) : p.min; // NaN ends at the minimum
        if (v != p.value) { p.value = v; dirty_ = true; }
    }

    void process (Block& b) noexcept final
    {
        if (b.numSamples <= 0) return;
        const double bpm = b.transport.bpm;
        if (bpm >= 1.0 && bpm <= 1000.0 && bpm != bpm_) { bpm_ = bpm; dirty_ = true; }
        if (dirty_)
        {
            const bool now = fresh_;
            dirty_ = fresh_ = false;
            update (now);
        }
        run (b.left, b.right, b.numSamples);
        // A loop fades for ever. Below -400 dBFS it is over, or it would end in subnormal numbers.
        for (float* side : { b.left, b.right })
            for (int i = 0; i < b.numSamples; ++i) if (std::abs (side[i]) < 1.0e-20f) side[i] = 0.0f;
    }

protected:
    virtual void setup() = 0;                       // sampleRate() is known: allocate and set rates
    virtual void clear() noexcept = 0;              // forget all sound, restart oscillators and noise
    virtual void update (bool now) noexcept = 0;    // parameters or tempo changed; `now`: no glide, nothing sounds yet
    virtual void run (float* left, float* right, int n) noexcept = 0;

    double sampleRate() const noexcept      { return fs_; }
    double bpm() const noexcept             { return bpm_; }
    double value (int i) const noexcept     { return params_[(size_t) i].value; }
    double share (int i) const noexcept     { return 0.01 * params_[(size_t) i].value; } // percent as 0..1
    int    choice (int i) const noexcept    { return (int) std::lround (params_[(size_t) i].value); }
    bool   on (int i) const noexcept        { return params_[(size_t) i].value >= 0.5f; }
    bool   atMin (int i) const noexcept     { const Param& p = params_[(size_t) i]; return p.value <= p.min * (1.0f + 1.0e-5f) + 1.0e-9f; }
    bool   atMax (int i) const noexcept     { const Param& p = params_[(size_t) i]; return p.value >= p.max * (1.0f - 1.0e-5f); }
    // The time control, or the note next to it.
    double timeMs (int time, int note) const noexcept { return timeMs (time, note, params_[(size_t) time].min, params_[(size_t) time].max); }
    double timeMs (int time, int note, double minMs, double maxMs) const noexcept
    {
        return choice (note) > 0 ? noteMs (choice (note), bpm_, minMs, maxMs) : std::clamp (value (time), minMs, maxMs);
    }

private:
    struct Param { float min, max, value; };
    std::vector<Param> params_;
    double fs_ = 48000.0, bpm_ = 120.0;
    bool dirty_ = true, fresh_ = true;
};

// --- level laws ----------------------------------------------------------------------------------
// Both halves at 0 dB in the middle.
inline double dryGain (double mix) noexcept { return std::min (1.0, 2.0 - 2.0 * mix); }
inline double wetGain (double mix) noexcept { return std::min (1.0, 2.0 * mix); }

// Level of an effect whose dial is a plain gain: unchanged up to `knee`, and above it up to `db`
// more at `top`, so that the end of the dial is louder than the dry sound.
inline double loudTop (double x, double knee, double db, double top = 1.0) noexcept
{
    return x <= knee ? x : x * dsp::dbToGain (db * (x - knee) / (top - knee));
}

// Time for a loop with delay `seconds` and gain g to fall by 60 dB.
inline double loopTail (double seconds, double g) noexcept
{
    if (g >= 0.999) return kLongestTail;
    if (g <= 1.0e-4) return seconds;
    return std::min (kLongestTail, seconds * (1.0 + std::log (1.0e-3) / std::log (g)));
}

// The limit inside digital loops: nothing below -6 dBFS, never above 0 dBFS. The bend is
// long, so a loop that is fed until it is full gets denser instead of turning into a square.
inline double loopLimit (double x) noexcept
{
    constexpr double knee = 0.5;
    const double a = std::abs (x);
    if (a <= knee) return x;
    return std::copysign (knee + (1.0 - knee) * std::tanh ((a - knee) / (1.0 - knee)), x);
}

// Clips the output of an op-amp at its supply rails. Linear parts pass untouched and
// without delay; only what is cut away is anti-aliased, by the mean over the
// step between two samples (first-order antiderivative method).
class Rails
{
public:
    void set (double lo, double hi) noexcept { lo_ = lo; hi_ = hi; }
    void reset() noexcept { last_ = 0.0; }
    double process (double x) noexcept
    {
        const double a = last_;
        last_ = x;
        if (x <= hi_ && x >= lo_ && a <= hi_ && a >= lo_) return x;
        const double d = x - a;
        return x - (std::abs (d) > 1.0e-9 ? (area (x) - area (a)) / d : excess (x));
    }

private:
    double excess (double x) const noexcept { return x > hi_ ? x - hi_ : (x < lo_ ? x - lo_ : 0.0); }
    double area (double x) const noexcept   { const double e = excess (x); return 0.5 * e * e; }
    double lo_ = -1.0e9, hi_ = 1.0e9, last_ = 0.0;
};

// --- ducking ------------------------------------------------------------------------------------------
// The input's level sets two gains: `pre` for what enters a line, `post` for what
// leaves it. Threshold -10 dBFS at Sens 0 to -60 dBFS at 100, full effect 10 dB
// above it, up to 40 dB of cut.
class Ducker
{
public:
    void prepare (double fs) noexcept
    {
        fall_ = std::exp (-1.0 / (0.030 * fs));
        fast_ = 1.0 - std::exp (-1.0 / (0.0005 * fs)); // 99.7 % within the foresight of Intake
        slow_ = 1.0 - std::exp (-1.0 / (0.004 * fs));
        release_ = 1.0 - std::exp (-1.0 / (0.100 * fs));
        ease_ = 1.0 - std::exp (-1.0 / (0.010 * fs));
        reset();
    }
    void reset() noexcept { level_ = pre_ = post_ = 0.0; fresh_ = true; }
    // 0..1 each. While something sounds, the depths glide, so turning them never clicks.
    void set (double sens, double pre, double post) noexcept
    {
        start_ = dsp::dbToGain (-10.0 - 50.0 * sens);
        preWant_ = kFull * pre; postWant_ = kFull * post;
        if (fresh_) { preDepth_ = preWant_; postDepth_ = postWant_; }
        fresh_ = false;
    }
    bool active() const noexcept { return preDepth_ > 0.0 || postDepth_ > 0.0 || preWant_ > 0.0 || postWant_ > 0.0; }
    void step (double left, double right) noexcept
    {
        level_ = std::max ({ std::abs (left), std::abs (right), level_ * fall_ });
        if (preDepth_ != preWant_)   { preDepth_  += ease_ * (preWant_ - preDepth_);   if (std::abs (preWant_ - preDepth_) < 1.0e-6) preDepth_ = preWant_; }
        if (postDepth_ != postWant_) { postDepth_ += ease_ * (postWant_ - postDepth_); if (std::abs (postWant_ - postDepth_) < 1.0e-6) postDepth_ = postWant_; }
        double want = 0.0;
        if (level_ > start_)
        {
            const double t = std::min (1.0, std::log (level_ / start_) / kRange);
            want = t * t * (3.0 - 2.0 * t);
        }
        pre_  += (want > pre_  ? fast_ : release_) * (want - pre_);
        post_ += (want > post_ ? slow_ : release_) * (want - post_);
    }
    double pre() const noexcept  { return preDepth_  * pre_  > 1.0e-6 ? std::exp (-preDepth_  * pre_)  : 1.0; }
    double post() const noexcept { return postDepth_ * post_ > 1.0e-6 ? std::exp (-postDepth_ * post_) : 1.0; }

private:
    static constexpr double kFull = 4.60517018599, kRange = 1.15129254650; // 40 dB and 10 dB in nepers
    double fall_ = 0.0, fast_ = 1.0, slow_ = 1.0, release_ = 1.0;
    double start_ = 0.1, preDepth_ = 0.0, postDepth_ = 0.0, level_ = 0.0, pre_ = 0.0, post_ = 0.0, preWant_ = 0.0, postWant_ = 0.0, ease_ = 1.0;
    bool fresh_ = true;
};

// Tells a machine with one channel of electronics when it needs a second one. Left
// and right have to be the same for longer than anything can still ring apart.
class StereoGate
{
public:
    void reset() noexcept { apart_ = 0.0; }
    bool stereo() const noexcept { return apart_ > 0.0; }
    // Returns true when the second channel has to start as a copy of the first.
    bool step (const float* l, const float* r, int n, bool forced, double holdSamples) noexcept
    {
        const bool was = stereo();
        const bool differ = forced || (l != r && std::memcmp (l, r, sizeof (float) * (size_t) n) != 0);
        apart_ = differ ? holdSamples : std::max (0.0, apart_ - n);
        return stereo() && ! was;
    }

private:
    double apart_ = 0.0;
};
} // namespace mr::delay
