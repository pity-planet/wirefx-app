#pragma once
// What the blocks of this family share: the effect frame with its dials, tempo
// and channel handling, the oscillator, and small parts of pedal circuits.
// Docs/modulation-engine.md explains how a block is put together from them.

#include "Net.h"

#include "../../core/Circuit.h"
#include "../../core/CircuitEffect.h" // kFullScaleVolts
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <cassert>
#include <initializer_list>
#include <utility>

namespace mr::modulation
{
using circuit::Taper;
using circuit::taperFraction;
using dsp::kPi;

// --- parameter lists ---------------------------------------------------------------
inline ParamSpec knob (const char* id, const char* name, float def, float min = 0.0f) { return { id, name, Unit::none, min, 10.0f, def }; }
inline ParamSpec speedKnob (const char* id, const char* name, float def)             { ParamSpec p = knob (id, name, def); p.tempoSync = true; return p; }
inline ParamSpec percent (const char* id, const char* name, float def, float max = 100.0f) { return { id, name, Unit::percent, 0.0f, max, def }; }
inline ParamSpec decibels (const char* id, const char* name, float min, float max, float def) { return { id, name, Unit::decibel, min, max, def }; }
inline ParamSpec degrees (const char* id, const char* name, float def)               { return { id, name, Unit::degrees, 0.0f, 180.0f, def }; }
inline ParamSpec hertz (const char* id, const char* name, float min, float max, float def, float skew, bool sync) { ParamSpec p { id, name, Unit::hertz, min, max, def, skew }; p.tempoSync = sync; return p; }
inline ParamSpec choice (const char* id, const char* name, std::vector<std::string> choices, int def)
{
    const float last = (float) choices.size() - 1.0f;
    return { id, name, Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (choices) };
}
// Length of one sweep as a note. The speed knob of a pedal has no unit the host
// could convert, so the block does it: anything but Off replaces the knob.
inline constexpr std::array<double, 19> kNoteBeats { 0.0, 0.125, 1.0 / 6.0, 0.1875, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 8.0 / 3.0, 3.0, 4.0, 6.0, 8.0 };
inline ParamSpec note (const char* id = "note", const char* name = "Note")
{
    return choice (id, name, { "Off", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "1/1D", "2/1" }, 0);
}

// --- oscillator ----------------------------------------------------------------------
// One turn per sweep. What the pedal's own oscillator does with it is up to the
// block: the functions below give the wave of the usual circuits.
class Phase
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept                     { p_ = 0.0; pull_ = 0.0; }
    void setHz (double hz) noexcept           { step_ = hz / fs_; }
    double hz() const noexcept                { return step_ * fs_; }
    double at (double offset = 0.0) const noexcept { const double p = p_ + offset; return p - std::floor (p); }
    void advance() noexcept                   { p_ += step_ + pull_; p_ -= std::floor (p_); }
    // Glides to the song position within a few tenths of a second.
    void pullTowards (double phase, int samples) noexcept
    {
        double e = phase - p_; e -= std::floor (e + 0.5);
        pull_ = samples > 0 ? e * (1.0 - std::exp (-samples / (0.15 * fs_))) / samples : 0.0;
    }
    void release() noexcept { pull_ = 0.0; }
    void advance (double factor) noexcept     { p_ += step_ * factor + pull_; p_ -= std::floor (p_); }

private:
    double fs_ = 48000.0, p_ = 0.0, step_ = 0.0, pull_ = 0.0;
};

inline double triangle (double p) noexcept { return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0); } // starts in the middle, going up
inline double sine (double p) noexcept     { return std::sin (2.0 * kPi * p); }
// A capacitor charged through one resistor towards the output of a comparator that
// flips at -b and +b of its own swing. -1..1, starts at the bottom.
inline double relaxation (double p, double b) noexcept
{
    const bool up = p < 0.5;
    const double t = up ? 2.0 * p : 2.0 * p - 1.0, v = 1.0 - (1.0 + b) * std::pow ((1.0 - b) / (1.0 + b), t);
    return (up ? v : -v) / b;
}
inline double relaxationHz (double ohms, double farads, double b) noexcept { return 1.0 / (2.0 * ohms * farads * std::log ((1.0 + b) / (1.0 - b))); }
// Integrator and comparator: the triangle turns at sum / feedback of the square,
// and `share` of the square reaches the integrator's resistor.
inline double integratorHz (double fromComparator, double fromIntegrator, double share, double ohms, double farads) noexcept
{
    return fromComparator / fromIntegrator * share / (4.0 * ohms * farads);
}
// Share of the square that a pot with an end stop below it passes on to `load`.
inline double potShare (double low, double total, double load) noexcept
{
    const double a = low / total;
    return a * load / (load + a * (1.0 - a) * total);
}
// What is left of a reverse-audio speed pot wired as a series resistor.
inline double speedPot (double ohms, double position) noexcept { return ohms * taperFraction (Taper::audio, 1.0 - position); }

// --- small parts ------------------------------------------------------------------------
// First-order smoothing of a control voltage, once per host sample.
class Lag
{
public:
    void prepare (double sampleRate, double hz) noexcept { k_ = 1.0 - std::exp (-2.0 * kPi * hz / sampleRate); }
    void seconds (double sampleRate, double s) noexcept  { k_ = 1.0 - std::exp (-1.0 / (s * sampleRate)); }
    void snap (double v) noexcept  { v_ = v; }
    double next (double x) noexcept { return v_ += k_ * (x - v_); }
    double value() const noexcept  { return v_; }
private:
    double k_ = 1.0, v_ = 0.0;
};

// Gain that moves in a straight line between two readings of the dials.
class Ramp
{
public:
    void set (double target, int samples) noexcept { target_ = target; left_ = samples; step_ = (target - v_) / samples; }
    void snap (double v) noexcept { v_ = target_ = v; left_ = 0; }
    double next() noexcept        { if (left_ > 0) { v_ += step_; if (--left_ == 0) v_ = target_; } return v_; }
    double value() const noexcept { return v_; }
private:
    double v_ = 0.0, target_ = 0.0, step_ = 0.0;
    int left_ = 0;
};

// An op-amp output near its supply: straight until 85 % of the swing, then round.
inline double rail (double v, double up, double down) noexcept
{
    const double limit = v >= 0.0 ? up : down, size = std::abs (v), knee = 0.85 * limit;
    if (size <= knee) return v;
    const double r = knee + (limit - knee) * std::tanh ((size - knee) / (limit - knee));
    return v >= 0.0 ? r : -r;
}
inline double rail (double v, double both) noexcept { return rail (v, both, both); }

// tanh (u) to 2 % and without its cost; exactly 1 from 3 on.
inline double soft (double u) noexcept
{
    if (u >= 3.0) return 1.0;
    if (u <= -3.0) return -1.0;
    const double s = u * u;
    return u * (27.0 + s) / (27.0 + 9.0 * s);
}

// A curve worked out beforehand, such as the transfer curve of a transistor stage.
class Curve
{
public:
    template <typename Fn>
    void fill (double low, double high, Fn&& f)
    {
        low_ = low; step_ = (high - low) / kSteps;
        for (int i = 0; i <= kSteps; ++i) y_[(size_t) i] = f (low + step_ * i);
        for (int i = 0; i <= kSteps; ++i)
        {
            const size_t a = (size_t) std::max (i - 1, 0), b = (size_t) std::min (i + 1, kSteps);
            d_[(size_t) i] = (y_[b] - y_[a]) / (double) (b - a);
        }
    }
    double operator() (double x) const noexcept
    {
        const double p = (x - low_) / step_;
        if (p <= 0.0) return y_[0] + p * d_[0];
        if (p >= kSteps) return y_[kSteps] + (p - kSteps) * d_[kSteps];
        const size_t i = (size_t) p;
        const double t = p - (double) i, y0 = y_[i], y1 = y_[i + 1], d0 = d_[i], d1 = d_[i + 1], e = y1 - y0;
        return y0 + t * (d0 + t * ((3.0 * e - 2.0 * d0 - d1) + t * (d0 + d1 - 2.0 * e)));
    }
private:
    static constexpr int kSteps = 512;
    double low_ = 0.0, step_ = 1.0;
    std::array<double, kSteps + 1> y_ {}, d_ {};
};

// Transfer curves of a stage without capacitors, read from its netlist. Input 0
// moves by `low`..`high`; curve i gets output i, less its value at rest.
template <size_t N>
void traceStage (circuit::Circuit& c, double low, double high, const std::array<Curve*, N>& curves)
{
    constexpr int kSide = 400;
    std::array<std::vector<double>, N> y;
    for (auto& v : y) v.assign (2 * kSide + 1, 0.0);
    [[maybe_unused]] const bool ok = c.prepare (48000.0);
    assert (ok);
    for (int side : { -1, 1 })
    {
        c.reset();
        for (int i = 0; i <= kSide; ++i)
        {
            const double u[1] { (side < 0 ? -low : high) * side * i / kSide };
            c.processMulti (u);
            for (size_t n = 0; n < N; ++n) y[n][(size_t) (kSide + side * i)] = c.out ((int) n);
        }
    }
    assert (c.stats().failures == 0);
    for (size_t n = 0; n < N; ++n)
    {
        const double rest = y[n][kSide];
        curves[n]->fill (low, high, [&] (double x)
        {
            const double p = x < 0.0 ? kSide * (1.0 - x / low) : kSide * (1.0 + x / high);
            const int i = std::clamp ((int) p, 0, 2 * kSide - 1);
            return y[n][(size_t) i] + (p - i) * (y[n][(size_t) i + 1] - y[n][(size_t) i]) - rest;
        });
    }
}

// Photocell behind a lamp: conductance follows the light quickly upwards and
// slowly downwards. Works on the logarithm, as the resistance spans decades.
class Photocell
{
public:
    void prepare (double sampleRate, double brighterSeconds, double darkerSeconds) noexcept
    {
        fast_ = 1.0 - std::exp (-1.0 / (brighterSeconds * sampleRate));
        slow_ = 1.0 - std::exp (-1.0 / (darkerSeconds * sampleRate));
    }
    void snap (double ohms) noexcept { log_ = std::log (ohms); }
    double next (double steadyOhms) noexcept { const double t = std::log (steadyOhms); log_ += (t < log_ ? fast_ : slow_) * (t - log_); return std::exp (log_); }
private:
    double fast_ = 1.0, slow_ = 1.0, log_ = 0.0;
};

// Op-amp all-pass stage with equal resistors around the op-amp: a capacitor from
// the input to the + pin and a variable conductance from there to the reference.
// output = 2 * pin - input.
struct AllPass
{
    double g = 0.0, x = 0.0;                                  // capacitor: conductance and history
    void prepare (double rate, double farads) noexcept        { g = 2.0 * rate * farads; }
    void reset() noexcept                                     { x = 0.0; }
    double pin (double in, double conductance) const noexcept { return (g * in - x) / (g + conductance); }
    void settle (double in, double pinVolts) noexcept         { x = 2.0 * g * (in - pinVolts) - x + 1.0e-30; }
    // The output is slope * in + offset, for loops around several stages.
    double slope (double conductance) const noexcept          { return 2.0 * g / (g + conductance) - 1.0; }
    double offset (double conductance) const noexcept         { return -2.0 * x / (g + conductance); }
    double run (double in, double conductance) noexcept       { const double p = pin (in, conductance); settle (in, p); return 2.0 * p - in; }
};

// Raises a sweep rate with the playing level, for blocks with a Follow dial.
class LevelFollower
{
public:
    void prepare (double sampleRate) noexcept { e_.prepare (sampleRate); e_.set (15.0, 250.0); }
    void reset() noexcept { e_.reset(); }
    // `share` 0..1: up to three times the rate at the level of a hard chord.
    double factor (double volts, double share) noexcept { return 1.0 + 2.0 * share * std::min (1.0, e_.process (std::abs (volts))); }
private:
    dsp::Envelope e_;
};

// High-pass on a wet path. At or below `off` it is out of the way.
class LowCut
{
public:
    void prepare (double sampleRate) noexcept { fs_ = sampleRate; reset(); }
    void reset() noexcept { f_.reset(); }
    void set (double hz, double off = 20.0) noexcept { share_ = std::clamp ((hz - off) / 5.0, 0.0, 1.0); f_.set (fs_, hz, 0.7071); }
    double process (double x) noexcept { const auto o = f_.process (x); return x + share_ * (o.high - x); }
private:
    dsp::Svf f_;
    double fs_ = 48000.0, share_ = 0.0;
};

// Twice the host rate for circuits in which left and right meet.
class StereoOversampler
{
public:
    void enable (bool on) noexcept { on_ = on; }
    void reset() noexcept { for (auto& f : up_) f.reset(); for (auto& f : down_) f.reset(); }
    template <typename Fn>
    void process (double& l, double& r, Fn&& fn) noexcept
    {
        if (! on_) { fn (l, r); return; }
        double a[2], b[2];
        up_[0].up (l, a[0], a[1]); up_[1].up (r, b[0], b[1]);
        fn (a[0], b[0]); fn (a[1], b[1]);
        l = down_[0].down (a[0], a[1]); r = down_[1].down (b[0], b[1]);
    }
private:
    bool on_ = true;
    std::array<dsp::HalfBand<12>, 2> up_ { dsp::HalfBand<12> { 0.02 }, dsp::HalfBand<12> { 0.02 } }, down_ { dsp::HalfBand<12> { 0.02 }, dsp::HalfBand<12> { 0.02 } };
};

// --- effect frame ----------------------------------------------------------------------------
// Holds the dials, keeps left and right as one circuit while they are the same, and
// hands every host sample to frame() in volts.
class ModEffect : public Effect
{
public:
    explicit ModEffect (const EffectInfo& info, int oversampling = 2) : wanted_ (oversampling)
    {
        for (const auto& p : info.params) dials_.push_back ({ p.min, p.max, p.def, p.def, p.unit == Unit::choice || p.unit == Unit::onOff });
    }

    void prepare (double sampleRate, int) final
    {
        fs_ = sampleRate;
        // At 96 kHz the host has done half of the oversampling already.
        factor_ = std::max (1, sampleRate > 120000.0 ? wanted_ / 4 : (sampleRate > 60000.0 ? wanted_ / 2 : wanted_));
        glide_ = 1.0 - std::exp (-(double) kStep / (0.012 * sampleRate));
        relinkAfter_ = (int) (sampleRate * (tailSeconds() + 0.5));
        build();
        reset();
    }

    void reset() noexcept final
    {
        for (auto& d : dials_) d.now = d.target;
        step_ = 0; same_ = 0; split_ = false; moving_ = false; snap_ = true;
        dials();
        clear();
        snap_ = false;
    }

    void setParameter (int index, float wanted) noexcept final
    {
        if (index < 0 || index >= (int) dials_.size()) return;
        Dial& d = dials_[(size_t) index];
        d.target = wanted > d.min ? (wanted < d.max ? wanted : d.max) : d.min; // NaN ends at the minimum
        if (d.steps) d.target = std::round (d.target);
        moving_ = true;
    }

    void process (Block& b) noexcept final
    {
        const int n = b.numSamples;
        if (b.transport.bpm != transport_.bpm) moving_ = true;
        transport_ = b.transport;
        beforeBlock (n);

        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) n) == 0;
        const bool one = same && mayLink();
        if (! one) { if (! split_) unlink(); split_ = true; same_ = 0; }
        else if (split_ && (same_ += n) > relinkAfter_) split_ = false; // both circuits have forgotten the difference

        bool fine = true;
        for (int i = 0; i < n; ++i)
        {
            if (step_ == 0) { if (moving_) turn(); }
            if (++step_ == kStep) step_ = 0;
            double l = b.left[i] * kFullScaleVolts, r = b.right[i] * kFullScaleVolts;
            frame (l, r);
            fine = fine && std::abs (l) < 1.0e6 && std::abs (r) < 1.0e6;
            b.left[i]  = fine ? (float) (l / kFullScaleVolts) : 0.0f;
            b.right[i] = fine ? (float) (r / kFullScaleVolts) : 0.0f;
        }
        if (! fine) reset(); // something not finite came in
    }

    double tailSeconds() const noexcept override { return 0.3; }

protected:
    static constexpr int kStep = 8;                    // host samples between two readings of moving dials

    virtual void build() = 0;                          // rates are known; may allocate
    virtual void clear() noexcept = 0;                 // no memory of earlier sound; dials() has just run
    virtual void dials() noexcept = 0;                 // read value() and work out what depends on it
    virtual void frame (double& l, double& r) noexcept = 0;
    virtual void unlink() noexcept {}                  // sides start to differ: copy the left circuit to the right
    virtual bool mayLink() const noexcept { return true; }
    virtual void beforeBlock (int) noexcept {}

    double value (int i) const noexcept  { return dials_[(size_t) i].now; }
    double target (int i) const noexcept { return dials_[(size_t) i].target; }
    int    picked (int i) const noexcept { return (int) dials_[(size_t) i].target; }
    bool   linked() const noexcept       { return ! split_; }

    double fs() const noexcept    { return fs_; }
    double rate() const noexcept  { return fs_ * factor_; } // of the audio path
    int    factor() const noexcept { return factor_; }
    // Gains land on a new value within one step, or at once in reset().
    void to (Ramp& r, double v) const noexcept { if (snap_) r.snap (v); else r.set (v, kStep); }

    double songBpm() const noexcept { return std::clamp (transport_.bpm, 10.0, 1000.0); }
    // Sweep rate: the knob's, or the note's folded into the range of the circuit.
    double sweepHz (int noteDial, double knobHz, double lowest, double highest) const noexcept
    {
        const double beats = kNoteBeats[(size_t) picked (noteDial)];
        if (beats <= 0.0) return knobHz;
        double hz = std::clamp (transport_.bpm, 10.0, 1000.0) / 60.0 / beats;
        while (hz > highest) hz *= 0.5;
        while (hz < lowest) hz *= 2.0;
        return hz;
    }
    // Lines a synchronised sweep up with the bar. Call from beforeBlock().
    void followSong (Phase& p, int noteDial, int samples) const noexcept
    {
        if (picked (noteDial) == 0 || ! transport_.playing) { p.release(); return; }
        const double turns = transport_.ppq * 60.0 / std::clamp (transport_.bpm, 10.0, 1000.0) * p.hz(); // seconds times turns per second
        p.pullTowards (turns - std::floor (turns), samples);
    }

private:
    struct Dial { float min, max, target; double now; bool steps; };

    void turn() noexcept
    {
        bool more = false;
        for (auto& d : dials_)
        {
            const double gap = d.target - d.now;
            if (d.steps || std::abs (gap) <= 1.0e-5 * (d.max - d.min)) d.now = d.target;
            else { d.now += glide_ * gap; more = true; }
        }
        dials();
        moving_ = more;
    }

    std::vector<Dial> dials_;
    Transport transport_;
    double fs_ = 48000.0, glide_ = 1.0;
    int wanted_, factor_ = 1, step_ = 0, same_ = 0, relinkAfter_ = 0;
    bool moving_ = false, split_ = false, snap_ = false;
};

// Dry and wet at a mixer: both at full gain in the middle, as the pedals have it.
struct Blend
{
    explicit Blend (double percentWet) noexcept : dry (std::min (1.0, 2.0 - 0.02 * percentWet)), wet (std::min (1.0, 0.02 * percentWet)) {}
    double dry, wet;
};

// A mono pedal: one Voice per side behind a common panel. The effect moves its
// oscillator in sweep() and says in control() what a side gets to hear of it;
// Voice::run() then works on the oversampled signal with that Control held.
template <class Voice, class Control>
class MonoPedal : public ModEffect
{
public:
    using ModEffect::ModEffect;

protected:
    virtual void sweep() noexcept = 0;
    virtual Control control (int side) noexcept = 0;

    void build() override
    {
        for (int s = 0; s < 2; ++s) { voice_[(size_t) s].prepare (rate(), s); over_[(size_t) s].setFactor (factor()); }
    }
    void clear() noexcept override { for (auto& v : voice_) v.reset(); for (auto& o : over_) o.reset(); }
    void unlink() noexcept override { voice_[1] = voice_[0]; over_[1] = over_[0]; }
    void frame (double& l, double& r) noexcept override
    {
        sweep();
        const double in = in_.next(), out = out_.next();
        l = out * side (0, in * l);
        r = linked() ? l : out * side (1, in * r);
    }
    virtual double side (int s, double x) noexcept
    {
        const Control c = control (s);
        Voice& v = voice_[(size_t) s];
        return over_[(size_t) s].process (x, [&v, &c] (double y) noexcept { return v.run (y, c); });
    }

    std::array<Voice, 2> voice_;
    std::array<dsp::Oversampler, 2> over_;
    Ramp in_, out_;                                    // gains around the circuit
};

template <typename T>
void addBlock (Registry& r, EffectInfo info)
{
    info.category = "Modulation";
    [[maybe_unused]] const bool added = r.add ({ info, [info] { return std::make_unique<T> (info); } });
    assert (added); // the id is taken
}
} // namespace mr::modulation
