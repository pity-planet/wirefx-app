#include "PathElements.h"

#include "Simd.h"             // MR_AMP_INLINE
#include "../drive/Shapes.h" // Quadrature: a level detector without ripple

#include <algorithm>

namespace mr::amp::path
{
// --- controls ---------------------------------------------------------------------------
double Settings::position (int param) const noexcept
{
    const Control& c = data->controls[param];
    return ((double) value[param] - c.min) / ((double) c.max - c.min);
}
double Settings::of (const Range& r) const noexcept
{
    if (r.param < 0) return r.hi;
    const double x = r.reverse ? 1.0 - position (r.param) : position (r.param);
    switch (r.way)
    {
        case Way::fixed:    break;
        case Way::straight: return r.flat < 0.0 ? r.lo + (r.hi - r.lo) * x : (x < r.flat ? r.lo * (1.0 - x / r.flat) : r.hi * (x - r.flat) / (1.0 - r.flat));
        case Way::octaves:  return r.lo * std::pow (r.hi / r.lo, x);
        case Way::feedback: return 20.0 * std::log10 (1.0 + r.lo / (r.hi + 100000.0 * (1.0 - lawFraction (Law::reverse15, x))));
        case Way::steps:    return r.step[choice (r.param)];
        case Way::audio10:
        case Way::audio15:
        {
            const double from = r.lo <= kSilent ? 0.0 : dsp::dbToGain (r.lo), to = dsp::dbToGain (r.hi);
            const double g = from + (to - from) * lawFraction (r.way == Way::audio10 ? Law::audio10 : Law::audio15, x);
            return g > 0.0 ? 20.0 * std::log10 (g) : kSilent;
        }
    }
    return r.hi;
}

namespace
{
constexpr double kCoupling = 5.0;                            // hertz: capacitors behind stages whose rest shifts
constexpr double kSourceOhm = 47000.0;                       // what a tube has ahead of its grid

// Half a sample in seconds for the trapezoidal rule, stretched so that a capacitor has its
// right size at rate / 22, which is 8 kHz where the curves work: 0.03 dB off elsewhere below
// 10 kHz instead of 0.08 dB at the top.
inline double halfSample (double rate) noexcept { return 0.5 * 1.00685 / rate; }

inline double amplitude (double db) noexcept { return db <= kSilent ? 0.0 : dsp::dbToGain (db); }

// Takes out what a lopsided curve adds at rest.
struct Coupling
{
    double level = 0.0;
    double process (double x, double k) noexcept { const double y = x - level; level += k * y; return y; }
};
// The curve of a stage and the capacitor behind it.
struct Output
{
    Mean mean;
    Coupling rest;
    void run (const Curve& curve, double* x, int n, double k) noexcept
    {
        mean.run (curve, x, n);
        if (k == 0.0) return;
        Coupling c = rest;
        for (int i = 0; i < n; ++i) x[i] = c.process (x[i], k);
        rest = c;
    }
    static void run (Output (&s)[2], const Curve& curve, double* x, double* y, int n, double k) noexcept
    {
        s[0].mean.run (curve, x, n); s[1].mean.run (curve, y, n);
        if (k == 0.0) return;
        Coupling a = s[0].rest, b = s[1].rest;
        for (int i = 0; i < n; ++i) { x[i] = a.process (x[i], k); y[i] = b.process (y[i], k); }
        s[0].rest = a; s[1].rest = b;
    }
    void calm() noexcept { mean.calm(); small (rest.level); }
};
// A gain on its way.
inline void amplify (double* x, int n, Walk& walk) noexcept
{
    double g = walk.now;
    if (walk.step == 0.0) for (int i = 0; i < n; ++i) x[i] *= g;
    else                  for (int i = 0; i < n; ++i) { g += walk.step; x[i] *= g; }
    walk.end = g;
}

// A stage with a memory, sample by sample: `tick` takes the state, the input and the value of
// the walk. Each sample waits for the one before it, so the second channel runs alongside
// in the same loop and costs little.
template <typename State, typename Tick>
inline void alone (State& state, double* x, int n, Walk& walk, Tick&& tick) noexcept
{
    State s = state;
    double g = walk.now;
    for (int i = 0; i < n; ++i) { g += walk.step; x[i] = tick (s, x[i], g); }
    state = s; walk.end = g;
}
template <typename State, typename Tick>
inline void together (State (&state)[2], double* x, double* y, int n, Walk& walk, Tick&& tick) noexcept
{
    State a = state[0], b = state[1];
    double g = walk.now;
    for (int i = 0; i < n; ++i) { g += walk.step; x[i] = tick (a, x[i], g); y[i] = tick (b, y[i], g); }
    state[0] = a; state[1] = b; walk.end = g;
}

// --- gain ------------------------------------------------------------------------------------
class GainElement final : public Element
{
public:
    GainElement (const Part& p, const Place& at) : part_ (p), place_ (at)
    {
        gain_.prepare (at.stepsPerSecond);
        rolls_ = p.hz.hi > 0.0;
        if (rolls_) for (auto& f : top_) f.set (at.rate, at.rate / dsp::kPi * std::atan (2.0 * dsp::kPi * p.hz.hi * halfSample (at.rate)));
    }
    void aim (const Settings& s) noexcept override { gain_.aim (part_.amount.way == Way::steps && part_.v[0] != 0.0 ? s.of (part_.amount) : amplitude (s.of (part_.amount))); }
    bool step (bool now) noexcept override
    {
        if (now) { gain_.snap(); walk_.snap (gain_.value()); return true; }
        const bool moving = gain_.step();
        walk_.to (gain_.value(), 1.0 / place_.step);
        return moving;
    }
    void run (int c, double* x, int n) noexcept override
    {
        if (rolls_) alone (top_[c], x, n, walk_, &fed); else amplify (x, n, walk_);
    }
    void both (double* x, double* y, int n) noexcept override
    {
        if (rolls_) together (top_, x, y, n, walk_, &fed); else Element::both (x, y, n);
    }
    void commit() noexcept override { walk_.commit(); }
    void reset() noexcept override { for (auto& f : top_) f.reset(); }
    void share() noexcept override { top_[1] = top_[0]; }
private:
    static double fed (dsp::OnePole& top, double x, double g) noexcept { return x + (g - 1.0) * top.low (x); } // the capacitor sits across the feedback resistor
    Part part_; Place place_;
    Glide gain_;
    Walk walk_;
    bool rolls_ = false;
    dsp::OnePole top_[2];
};

// --- filters -----------------------------------------------------------------------------------
class FilterElement final : public Element
{
public:
    FilterElement (const Part& p, const Place& at) : part_ (p), place_ (at)
    {
        db_.prepare (at.stepsPerSecond); pitch_.prepare (at.stepsPerSecond);
        sections_ = p.order == 4 ? 2 : 1;
    }
    void aim (const Settings& s) noexcept override
    {
        const double hz = s.of (part_.hz);
        if (hz > 0.0) pitch_.aim (std::log2 (hz));           // a step without a frequency keeps the last one
        db_.aim (s.of (part_.amount));
    }
    bool step (bool now) noexcept override
    {
        if (now) { db_.snap(); pitch_.snap(); }
        const bool a = db_.step(), b = pitch_.step(), moving = a || b;
        if (moving || now || ! ready_)
        {
            const double hz = std::exp2 (pitch_.value());
            const bool butterworth = part_.kind == Kind::lowpass || part_.kind == Kind::highpass;
            for (int i = 0; i < sections_; ++i)
            {
                if (part_.order == 1)      goal_[i] = designFirst (part_.kind == Kind::lowpass, place_.rate, hz);
                else if (butterworth)      goal_[i] = design (part_.kind, place_.rate, hz, part_.order == 4 ? (i == 0 ? 0.54119610014619698 : 1.3065629648763766) : part_.q, 0.0);
                else                       goal_[i] = tone (hz);
            }
            ready_ = true;
        }
        for (int i = 0; i < sections_; ++i)
        {
            const double* const to = &goal_[i].g;
            for (int k = 0; k < 5; ++k) if (now) walk_[i][k].snap (to[k]); else walk_[i][k].to (to[k], 1.0 / place_.step);
        }
        walking_ = moving;
        // A tone control at 0 dB lets everything through and rests. It wakes from silence: at that
        // moment its share of the sound is nothing.
        const bool flat = ! moving && db_.value() == 0.0 && part_.kind != Kind::lowpass && part_.kind != Kind::highpass;
        if (asleep_ && ! flat) reset();
        asleep_ = flat;
        return moving;
    }
    void run (int c, double* x, int n) noexcept override
    {
        if (asleep_) return;
        for (int i = 0; i < sections_; ++i)
        {
            auto& state = state_[c][i];
            auto& w = walk_[i];
            Section s { w[0].now, w[1].now, w[2].now, w[3].now, w[4].now };
            if (! walking_)
            {
                SectionState::run (state, x, n, Still (s));
                continue;
            }
            for (int k = 0; k < n; ++k)
            {
                s.g += w[0].step; s.k += w[1].step; s.low += w[2].step; s.band += w[3].step; s.high += w[4].step;
                x[k] = state.process (x[k], s, 1.0 / (1.0 + s.g * (s.g + s.k)));
            }
            w[0].end = s.g; w[1].end = s.k; w[2].end = s.low; w[3].end = s.band; w[4].end = s.high;
        }
    }
    void both (double* x, double* y, int n) noexcept override
    {
        if (asleep_) return;
        if (walking_) { Element::both (x, y, n); return; }
        for (int i = 0; i < sections_; ++i)
        {
            const auto& w = walk_[i];
            SectionState::run (state_[0][i], state_[1][i], x, y, n, Still ({ w[0].now, w[1].now, w[2].now, w[3].now, w[4].now }));
        }
    }
    void commit() noexcept override { if (walking_) for (auto& w : walk_) for (auto& k : w) k.commit(); }
    void reset() noexcept override { for (auto& c : state_) for (auto& s : c) s.reset(); }
    void calm() noexcept override { for (auto& c : state_) for (auto& s : c) s.calm(); }
    void share() noexcept override { for (int i = 0; i < 2; ++i) state_[1][i] = state_[0][i]; }
private:
    Section tone (double hz) const noexcept
    {
        double db = db_.value(), q = part_.q;
        if (part_.v[1] > 0.0 && db < part_.amount.lo + 1.0)
        {
            // Into a notch of this width: the poles alone are Q / a, a the depth's fourth root.
            const double t = std::min (1.0, part_.amount.lo + 1.0 - db), depth = part_.v[0], a = std::pow (10.0, depth / 40.0);
            const double narrow = part_.v[1] * std::sqrt (1.0 / (a * a) - 2.0 * a * a);
            db += t * (depth - db);
            q *= std::pow (narrow / q, t);
        }
        return design (part_.kind, place_.rate, hz, q, db);
    }
    Part part_; Place place_;
    Glide db_, pitch_;
    Section goal_[2];
    Walk walk_[2][5];
    SectionState state_[2][2];
    int sections_ = 1;
    bool ready_ = false, walking_ = false, asleep_ = false;
};

// --- curves without memory ------------------------------------------------------------------------
class ClipElement final : public Element
{
public:
    ClipElement (const Part& p, const Place& at) : part_ (p), place_ (at), corner_ (p.shape == Shape::corner)
    {
        gain_.prepare (at.stepsPerSecond);
        if (p.shape == Shape::bipolar || p.v[0] != p.v[1]) coupling_ = 1.0 - std::exp (-2.0 * dsp::kPi * kCoupling / at.rate);
        const auto* v = part_.v;
        const double sign = p.flipped ? -1.0 : 1.0;
        if (p.shape == Shape::ceiling)      curve_.build ([=] (double x) { return sign * ceilingCurve (sign * x, v[0], v[1], v[2], v[3]); }, std::max (v[0], v[1]));
        else if (p.shape == Shape::diodes)  curve_.build ([=] (double x) { return diodeCurve (x, v[0], v[2]); }, v[0]);
        else if (p.shape == Shape::bipolar) curve_.build ([=] (double x) { return sign * bipolarCurve (sign * x, v[0], v[1], v[2]); }, v[0]);
    }
    void aim (const Settings& s) noexcept override { gain_.aim (amplitude (s.of (part_.amount))); }
    bool step (bool now) noexcept override
    {
        if (now) { gain_.snap(); walk_.snap (gain_.value()); return true; }
        const bool moving = gain_.step();
        walk_.to (gain_.value(), 1.0 / place_.step);
        return moving;
    }
    void run (int c, double* x, int n) noexcept override
    {
        amplify (x, n, walk_);
        if (corner_) for (int i = 0; i < n; ++i) x[i] = state_[c].mean.corner (x[i], part_.v[0]);
        else state_[c].run (curve_, x, n, coupling_);
    }
    void both (double* x, double* y, int n) noexcept override
    {
        if (corner_) { Element::both (x, y, n); return; }
        amplify (x, n, walk_); amplify (y, n, walk_);
        Output::run (state_, curve_, x, y, n, coupling_);
    }
    void commit() noexcept override { walk_.commit(); }
    void reset() noexcept override { state_[0] = state_[1] = {}; }
    void calm() noexcept override { for (auto& s : state_) s.calm(); }
    void share() noexcept override { state_[1] = state_[0]; }
private:
    Part part_; Place place_;
    Glide gain_;
    Walk walk_;
    Curve curve_;
    Output state_[2];
    double coupling_ = 0.0;                                    // of a symmetric curve: none
    bool corner_;
};

// --- triode ------------------------------------------------------------------------------------------
class TriodeElement final : public Element
{
public:
    TriodeElement (const Part& p, const Place& at) : part_ (p), place_ (at), sign_ (p.flipped ? -1.0 : 1.0)
    {
        gain_.prepare (at.stepsPerSecond);
        coupling_ = 1.0 - std::exp (-2.0 * dsp::kPi * kCoupling / at.rate);
        if (p.v[7] > 0.0) coupling_ = 0.0;
        const PlateStage stage (p.v[0], p.v[1], p.v[2], p.v[4]);
        const double most = std::max (p.v[0], p.v[1]), scale = p.v[3] > 0.0 ? p.v[3] / most : 1.0;
        curve_.build ([&] (double x) { return sign_ * scale * stage.curve (sign_ * x / scale); }, most * scale);
        grid_ = stage.clamp() * scale;
        if (p.v[5] > 0.0) { leak_ = 1.0 / (at.rate * p.v[5] * p.v[6]); charge_ = 1.0 / (at.rate * p.v[5] * kSourceOhm); }
    }
    void aim (const Settings& s) noexcept override { gain_.aim (amplitude (s.of (part_.amount))); }
    bool step (bool now) noexcept override
    {
        if (now) { gain_.snap(); walk_.snap (gain_.value()); return true; }
        const bool moving = gain_.step();
        walk_.to (gain_.value(), 1.0 / place_.step);
        return moving;
    }
    void run (int c, double* x, int n) noexcept override      { grid (c, x, n); output_[c].run (curve_, x, n, coupling_); }
    void both (double* x, double* y, int n) noexcept override { grid (0, x, n); grid (1, y, n); Output::run (output_, curve_, x, y, n, coupling_); }
    void commit() noexcept override { walk_.commit(); }
    void reset() noexcept override { for (int c = 0; c < 2; ++c) { output_[c] = {}; blocking_[c] = 0.0; } }
    void calm() noexcept override { for (auto& s : output_) s.calm(); for (double& s : blocking_) small (s); }
    void share() noexcept override { output_[1] = output_[0]; blocking_[1] = blocking_[0]; }
private:
    // What the grid draws above zero stays on the capacitor ahead of it: loud notes push the
    // stage towards cut-off, and it comes back with C times R.
    void grid (int c, double* x, int n) noexcept
    {
        amplify (x, n, walk_);
        if (leak_ <= 0.0) return;
        double charge = blocking_[c];
        for (int i = 0; i < n; ++i)
        {
            x[i] -= charge;
            charge += leak_ * x[i] + sign_ * charge_ * std::max (0.0, sign_ * x[i] - grid_);
        }
        blocking_[c] = charge;
    }
    Part part_; Place place_;
    Glide gain_;
    Walk walk_;
    Curve curve_;
    Output output_[2];
    double blocking_[2] {};
    double sign_, coupling_ = 0.0, grid_ = 0.0, leak_ = 0.0, charge_ = 0.0;
};

// --- transistor stages of the bass pedals ----------------------------------------------------------------
// A JFET with a resistor and a capacitor at its source, and a second one as its load, which
// lets the output reach both rails.
class JfetElement final : public Element
{
public:
    JfetElement (const Part& p, const Place& at)
    {
        const double ohm = p.v[2], farad = p.v[3], idss = p.v[4], pinch = -p.v[5];   // pinch-off as a positive number
        double low = 0.0, high = pinch;
        for (int i = 0; i < 60; ++i) { const double s = 0.5 * (low + high); if (idss * (1.0 - s / pinch) * (1.0 - s / pinch) * ohm > s) low = s; else high = s; }
        rest_ = 0.5 * (low + high); room_ = pinch - rest_; bend_ = 0.5 / room_;
        const double gm = 2.0 * idss * room_ / (pinch * pinch), w = 2.0 * dsp::kPi * 1000.0 * ohm * farad;
        current_ = rest_ / ohm; conductance_ = gm;
        gain_ = dsp::dbToGain (p.amount.hi) * std::hypot (1.0 + gm * ohm, w) / std::hypot (1.0, w);        // as stated at 1 kHz
        toSource_ = 1.0 / (at.rate * farad); leak_ = 1.0 / ohm;
        coupling_ = 1.0 - std::exp (-2.0 * dsp::kPi * kCoupling / at.rate);
        const double supply = p.v[0], idle = p.v[1];
        curve_.build ([=] (double x) { return ceilingCurve (x, idle, supply - idle, 0.5, 2.0); }, supply);
        reset();
    }
    void aim (const Settings&) noexcept override {}
    bool step (bool) noexcept override { return false; }
    void run (int c, double* x, int n) noexcept override
    {
        alone (state_[c], x, n, still_, [this] (State& s, double in, double) { return drain (s, in); });
        output_[c].run (curve_, x, n, coupling_);
    }
    void both (double* x, double* y, int n) noexcept override
    {
        together (state_, x, y, n, still_, [this] (State& s, double in, double) { return drain (s, in); });
        Output::run (output_, curve_, x, y, n, coupling_);
    }
    void reset() noexcept override { for (int c = 0; c < 2; ++c) { state_[c] = {}; state_[c].source = rest_; output_[c] = {}; } }
    void calm() noexcept override { for (auto& s : output_) s.calm(); for (auto& s : state_) { small (s.flow); if (std::abs (s.source - rest_) < 1.0e-15) s.source = rest_; } }
    void share() noexcept override { state_[1] = state_[0]; output_[1] = output_[0]; }
private:
    struct State { double source = 0.0, flow = 0.0; };
    double drain (State& s, double x) const noexcept
    {
        const double move = std::min (x - (s.source - rest_), rest_ + 0.5);                    // the gate conducts half a volt above the source
        const double cut = std::max (move, -room_), more = cut + bend_ * cut * cut;             // of the drain's current, against its slope at rest
        const double flow = current_ + conductance_ * more - leak_ * s.source;                  // into the capacitor
        s.source += toSource_ * (1.5 * flow - 0.5 * s.flow);                                  // second order without a look ahead
        s.flow = flow;
        return gain_ * (0.65 * move + 0.35 * more);                                            // the share of the square law that the load leaves
    }
    Walk still_;                                               // nothing here follows a control
    Curve curve_;
    State state_[2];
    Output output_[2];
    double rest_ = 0.0, room_ = 1.0, bend_ = 0.5, current_ = 0.0, conductance_ = 0.0, gain_ = 1.0, toSource_ = 0.0, leak_ = 0.0, coupling_ = 0.0;
};

// A CMOS inverter behind a capacitor and a resistor, with a resistor and a capacitor from its
// output back: as long as the output moves freely its input stands still; near the rails the
// input gives way, and the feedback capacitor stays where it is.
class InverterElement final : public Element
{
public:
    InverterElement (const Part& p, const Settings& s, const Place& at) : p_ (p), place_ (at)
    {
        size_.prepare (at.stepsPerSecond);
        const double supply = p.v[0], idle = p.v[1];
        half_ = halfSample (at.rate); rin_ = p.v[2]; b_ = half_ / p.v[4]; a_ = b_ / p.v[3];
        coupling_ = 1.0 - std::exp (-2.0 * dsp::kPi * kCoupling / at.rate);
        curve_.build ([=] (double x) { return ceilingCurve (x, supply - idle, idle, 0.35, 3.0); }, supply);
        // While the input capacitor stays the same, what the inverter's input gives way is a
        // function of one number: its table takes the place of the iteration.
        const Control& c = s.data->controls[p.hz.param];
        settled_.resize ((size_t) std::lround (c.max) + 1);
        for (size_t i = 0; i < settled_.size(); ++i)
        {
            settled_[i].series = half_ * std::exp (-std::log (p.hz.step[i]));
            for (int half = 0; half < 2; ++half)
            {
                const Steps k = steps (settled_[i].series, half ? 0.5 : 1.0);
                settled_[i].gives[half].build ([&] (double x) { return give (x, k, x / k.own, 60, 1.0e-14); }, supply);
            }
        }
    }
    void aim (const Settings& s) noexcept override { size_.aim (std::log (s.of (p_.hz))); }
    bool step (bool now) noexcept override
    {
        if (now) size_.snap();
        const bool moving = size_.step();
        const double series = half_ * std::exp (-size_.value());                                 // h / 2C of the input capacitor
        if (now) series_.snap (series); else series_.to (series, 1.0 / place_.step);
        rests_ = nullptr;
        if (series_.step == 0.0) for (const auto& s : settled_) if (s.series == series) { rests_ = &s; whole_ = steps (series, 1.0); halved_ = steps (series, 0.5); }
        return moving;
    }
    // The voltages across the feedback capacitor first, then all of them through the curve.
    void run (int c, double* x, int n) noexcept override
    {
        Points p;
        State s = state_[c];
        if (rests_ != nullptr) for (int i = 0; i < n; ++i) next (s.input, s.output, s.current, s.before, x[i], p, i);
        else
        {
            double r = series_.now;
            for (int i = 0; i < n; ++i) { r += series_.step; walk (s, x[i], r, p, i); }
            series_.end = r;
        }
        state_[c] = s;
        finish (c, p, x, n);
    }
    void both (double* x, double* y, int n) noexcept override
    {
        if (rests_ == nullptr) { Element::both (x, y, n); return; }
        // Each sample waits for the one before it, so the second channel costs next to nothing.
        // In numbers of their own: compilers leave structures in memory.
        Points p, q;
        State &s = state_[0], &z = state_[1];
        double a = s.input, b = s.output, c = s.current, d = s.before, e = z.input, f = z.output, g = z.current, h = z.before;
        for (int i = 0; i < n; ++i) { next (a, b, c, d, x[i], p, i); next (e, f, g, h, y[i], q, i); }
        s = { a, b, d, c }; z = { e, f, h, g };
        finish (0, p, x, n); finish (1, q, y, n);
    }
    void commit() noexcept override { series_.commit(); }
    void reset() noexcept override { for (int c = 0; c < 2; ++c) { state_[c] = {}; mean_[c] = {}; rest_[c] = {}; } }
    void calm() noexcept override
    {
        for (int c = 0; c < 2; ++c) { State& s = state_[c]; small (s.input); small (s.output); small (s.before); small (s.current); mean_[c].calm(); small (rest_[c].level); }
    }
    void share() noexcept override { state_[1] = state_[0]; mean_[1] = mean_[0]; rest_[1] = rest_[0]; }
private:
    static constexpr double kSteep = 0.05;                     // volts at the input from one sample to the next
    struct State { double input = 0.0, output = 0.0, before = 0.0, current = 0.0; };
    // Trapezoidal rule for both capacitors over a part of a sample.
    struct Steps { double r, a, b, g, turn, own, share; };
    Steps steps (double r, double part) const noexcept
    {
        const double g = 1.0 / (rin_ + part * r), own = 1.0 + part * a_;
        return { part * r, part * a_, part * b_, g, part * b_ * g, own, 1.0 / own };
    }
    struct Settled { double series = 0.0; Curve gives[2]; };

    struct Points { double across[2 * kLongest]; int point[kLongest], count = 0; }; // point: how many of them up to the end of each sample

    // `output` stands across the feedback capacitor. The inverter's input moves by the
    // difference between that and what the inverter can deliver.
    static MR_AMP_INLINE void solve (double& input, double& output, double& current, double volts, const Steps& k, const Curve& gives) noexcept
    {
        const double drive = volts - input - k.r * current, from = output + k.b * current - k.a * output;
        const double now = k.g * (drive - gives.at (from + k.turn * drive));
        input += k.r * (current + now);
        current = now; output = (from + k.b * now) * k.share;
    }
    // One sample, with the capacitor of the switch.
    MR_AMP_INLINE void next (double& input, double& output, double& current, double& before, double in, Points& p, int i) const noexcept
    {
        if (std::abs (in - before) <= kSteep) solve (input, output, current, in, whole_, rests_->gives[0]);
        else                                                                                  // the steep parts of a loud wave in two halves: the corners are what folds back
        {
            solve (input, output, current, 0.5 * (in + before), halved_, rests_->gives[1]);
            p.across[p.count++] = output;
            solve (input, output, current, in, halved_, rests_->gives[1]);
        }
        before = in;
        p.across[p.count++] = output; p.point[i] = p.count;
    }
    // The same while the switch moves from one capacitor to the next: without the tables.
    void walk (State& s, double in, double r, Points& p, int i) const noexcept
    {
        const bool steep = std::abs (in - s.before) > kSteep;
        const Steps k = steps (r, steep ? 0.5 : 1.0);
        for (int half = steep ? 0 : 1; half < 2; ++half)
        {
            const double volts = half == 1 ? in : 0.5 * (in + s.before), drive = volts - s.input - k.r * s.current, from = s.output + k.b * s.current - k.a * s.output;
            const double now = k.g * (drive - give (from + k.turn * drive, k, s.output, 12, 1.0e-4));
            s.input += k.r * (s.current + now);
            s.current = now; s.output = (from + k.b * now) * k.share;
            p.across[p.count++] = s.output;
        }
        s.before = in; p.point[i] = p.count;
    }
    void finish (int c, const Points& p, double* x, int n) noexcept
    {
        mean_[c].run (curve_, p.across, p.point, x, n);
        Coupling rest = rest_[c];
        for (int i = 0; i < n; ++i) x[i] = rest.process (x[i], coupling_);
        rest_[c] = rest;
    }
    // Root of w own + turn (w - curve (w)) = x from a start w, by Newton's rule: the sum rises with w.
    double give (double x, const Steps& k, double w, int most, double enough) const noexcept
    {
        double y = 0.0, slope = 0.0;
        for (int n = 0; n < most; ++n)
        {
            curve_.at (w, y, slope);
            const double step = (w * k.own + k.turn * (w - y) - x) / (k.own + k.turn * (1.0 - std::min (1.0, slope)));
            w -= step; y -= slope * step;
            if (std::abs (step) <= enough * (1.0 + std::abs (w))) break;                      // what is left is its square
        }
        return w - y;
    }
    Part p_; Place place_;
    Glide size_;
    Walk series_;
    Curve curve_;
    std::vector<Settled> settled_;                             // one for each capacitor of the switch
    const Settled* rests_ = nullptr;
    Steps whole_ {}, halved_ {};                                // for a sample and for half of one
    State state_[2];
    Mean mean_[2];
    Coupling rest_[2];
    double half_ = 0.0, rin_ = 1.0, a_ = 0.0, b_ = 0.0, coupling_ = 0.0;
};

// --- transformer ---------------------------------------------------------------------------------------------
// The current that magnetises the core runs through the resistance ahead of it. It grows with
// the seventh power once the flux reaches its limit: low notes flatten first.
class TransformerElement final : public Element
{
public:
    TransformerElement (const Part& p, const Place& at)
        : low_ (2.0 * dsp::kPi * p.v[0]), flux_ (p.v[2]), half_ (0.5 / at.rate), k_ (half_ * low_), inverse_ (1.0 / flux_), plain_ (1.0 / (1.0 + k_)), top_ (designFirst (true, at.rate, p.v[1])) {}
    void aim (const Settings&) noexcept override {}
    bool step (bool) noexcept override { return false; }
    void run (int c, double* x, int n) noexcept override       { alone (state_[c], x, n, still_, [this] (State& s, double in, double) { return tick (s, in); }); }
    void both (double* x, double* y, int n) noexcept override  { together (state_, x, y, n, still_, [this] (State& s, double in, double) { return tick (s, in); }); }
    void reset() noexcept override { state_[0] = state_[1] = {}; }
    void calm() noexcept override { for (auto& s : state_) { small (s.flux); small (s.volts); s.high.calm(); } }
    void share() noexcept override { state_[1] = state_[0]; }
private:
    struct State { double flux = 0.0, volts = 0.0; SectionState high; };
    double tick (State& s, double x) const noexcept
    {
        const double from = s.flux + half_ * (s.volts + x);
        double f = std::clamp (from * plain_, -8.0 * flux_, 8.0 * flux_);                             // what a core that never saturates does
        for (int j = 0; j < 4; ++j)
        {
            const double q = f * inverse_, q2 = q * q, q6 = q2 * q2 * q2, step = (f + k_ * f * (1.0 + q6) - from) / (1.0 + k_ * (1.0 + 7.0 * q6));
            f -= step;
            if (std::abs (step) < 1.0e-6 * flux_) break;                              // the next one would be its square
        }
        const double q = f * inverse_, q2 = q * q;
        s.volts = x - low_ * f * (1.0 + q2 * q2 * q2);
        s.flux = f;
        return s.high.process (s.volts, top_);
    }
    double low_, flux_, half_, k_, inverse_, plain_;
    Still top_;
    Walk still_;                                               // nothing here follows a control
    State state_[2];
};

// --- compressor --------------------------------------------------------------------------------------------------
class CompressorElement final : public Element
{
public:
    CompressorElement (const Part& p, const Settings& s, const Place& at) : p_ (p), place_ (at), stride_ (at.stride)
    {
        threshold_.prepare (at.stepsPerSecond); share_.prepare (at.stepsPerSecond);
        knob_ = s.data->controls[p.amount.param].unit == Unit::none;
        const double steps = at.rate / (stride_ * kEvery);
        attack_ = 1.0 - std::exp (-1000.0 / (std::max (0.1, p.v[1] - kLate) * steps)); release_ = 1.0 - std::exp (-1000.0 / (p.v[2] * steps));
        for (auto& c : state_) c.detector.prepare (at.rate / stride_);
    }
    void aim (const Settings& s) noexcept override
    {
        threshold_.aim (s.of (p_.amount));
        share_.aim (knob_ ? std::clamp (20.0 * s.position (p_.amount.param), 0.0, 1.0) : 1.0);   // a knob at 0 is off
    }
    bool step (bool now) noexcept override
    {
        if (now) { threshold_.snap(); share_.snap(); }
        const bool a = threshold_.step(), b = share_.step();
        const double makeup = dsp::dbToGain (p_.v[4] * loss (p_.v[5]));
        if (now) makeup_.snap (makeup); else makeup_.to (makeup, 1.0 / place_.step);
        return a || b;
    }
    void run (int c, double* x, int n) noexcept override
    {
        auto& s = state_[c];
        double m = makeup_.now;
        for (int i = 0; i < n; ++i)
        {
            if (--s.count <= 0)
            {
                s.count = stride_;
                s.level = s.detector.process (x[i]);
                if (--s.wait <= 0)
                {
                    s.wait = kEvery;
                    const double wanted = loss (20.0 * std::log10 (s.level + 1.0e-9));
                    s.loss += (wanted > s.loss ? attack_ : release_) * (wanted - s.loss);
                    small (s.loss);
                    s.step = (dsp::dbToGain (-s.loss) - s.gain) / (kEvery * stride_);
                }
            }
            s.gain += s.step;
            m += makeup_.step;
            x[i] *= s.gain * m;
        }
        makeup_.end = m;
    }
    void commit() noexcept override { makeup_.commit(); }
    void reset() noexcept override
    {
        for (auto& s : state_) { s.detector.reset(); s.count = s.wait = 0; s.level = s.loss = s.step = 0.0; s.gain = 1.0; }
    }
    void share() noexcept override { state_[1] = state_[0]; }
    double reduction() const noexcept override { return std::max (state_[0].loss, state_[1].loss); }
private:
    static constexpr double kLate = 0.15;                     // ms the detector itself takes
    static constexpr int kEvery = 2;                          // samples of the host between two looks at the level
    double loss (double level) const noexcept
    {
        return share_.value() * std::min (p_.v[3], -drive::compressed (level, threshold_.value(), p_.v[0], 2.0));
    }
    struct State { drive::Quadrature detector; int count = 0, wait = 0; double level = 0.0, loss = 0.0, gain = 1.0, step = 0.0; };
    Part p_; Place place_;
    int stride_;
    bool knob_ = true;
    Glide threshold_, share_;
    Walk makeup_;
    State state_[2];
    double attack_ = 1.0, release_ = 1.0;
};

// --- passive network ------------------------------------------------------------------------------------------------
// The ladder of the classic amplifiers, solved with its three capacitors at each control step.
class LadderElement final : public Element
{
public:
    LadderElement (const Part& p, const Place& at) : p_ (p), place_ (at)
    {
        for (auto& k : knob_) k.prepare (at.stepsPerSecond);
        for (int i = 0; i < 3; ++i) cap_[i] = 2.0 * p.v[1 + i] * at.rate;
    }
    void aim (const Settings& s) noexcept override { for (int i = 0; i < 3; ++i) knob_[i].aim (s.position (p_.knob[i])); }
    bool step (bool now) noexcept override
    {
        bool moving = false;
        for (auto& k : knob_) { if (now) k.snap(); moving = k.step() || moving; }
        if (moving || now) solve();
        for (int i = 0; i < 16; ++i) if (now) walk_[i].snap (goal_[i]); else walk_[i].to (goal_[i], 1.0 / place_.step);
        return walking_ = moving;
    }
    void run (int c, double* x, int n) noexcept override
    {
        double m[16], *s = state_[c];
        for (int i = 0; i < 16; ++i) m[i] = walk_[i].now;
        for (int i = 0; i < n; ++i)
        {
            if (walking_) for (int k = 0; k < 16; ++k) m[k] += walk_[k].step;
            const double in = x[i], a = s[0], b = s[1], d = s[2];
            x[i] = m[0] * in + m[1] * a + m[2] * b + m[3] * d;
            s[0] = m[4] * in + m[5] * a + m[6] * b + m[7] * d;
            s[1] = m[8] * in + m[9] * a + m[10] * b + m[11] * d;
            s[2] = m[12] * in + m[13] * a + m[14] * b + m[15] * d;
        }
        for (int i = 0; i < 16; ++i) walk_[i].end = m[i];
    }
    void commit() noexcept override { for (auto& w : walk_) w.commit(); }
    void reset() noexcept override { for (auto& c : state_) for (double& s : c) s = 0.0; }
    void calm() noexcept override { for (auto& c : state_) for (double& s : c) small (s); }
    void share() noexcept override { std::copy (state_[0], state_[0] + 3, state_[1]); }
private:
    // Nodes: 0 top of the treble pot, 1 behind the slope resistor, 2 bass, 3 middle, 4 wiper of the middle pot.
    void solve() noexcept
    {
        constexpr double end = 1.0;                          // ohms left at the end of a track
        double g[5][5] {}, r[5][4] {};
        const auto join = [&g] (int a, int b, double s) { g[a][a] += s; if (b >= 0) { g[b][b] += s; g[a][b] -= s; g[b][a] -= s; } };
        const double t = knob_[0].value(), b = knob_[1].value(), m = knob_[2].value();
        join (0, -1, cap_[0]);  r[0][0] += cap_[0];          // from the source
        join (1, -1, 1.0 / p_.v[0]); r[1][0] += 1.0 / p_.v[0];
        join (1, 2, cap_[1]);
        join (1, 4, cap_[2]);
        join (0, 2, 1.0 / p_.v[4]);
        join (2, 3, 1.0 / (end + p_.v[5] * b));
        join (3, 4, 1.0 / (end + p_.v[6] * (1.0 - m)));
        join (4, -1, 1.0 / (end + p_.v[6] * m));
        // What each capacitor remembers, as a current: from the source to 0, from 1 to 2, from 1 to 4.
        r[0][1] = -1.0; r[1][2] = 1.0; r[2][2] = -1.0; r[1][3] = 1.0; r[4][3] = -1.0;
        for (int c = 0; c < 5; ++c)                           // positive definite: no exchange of rows needed
            for (int q = 0; q < 5; ++q)
            {
                if (q == c) continue;
                const double f = g[q][c] / g[c][c];
                for (int k = c; k < 5; ++k) g[q][k] -= f * g[c][k];
                for (int k = 0; k < 4; ++k) r[q][k] -= f * r[c][k];
            }
        double v[5][4];
        for (int c = 0; c < 5; ++c) for (int k = 0; k < 4; ++k) v[c][k] = r[c][k] / g[c][c];
        for (int k = 0; k < 4; ++k)
        {
            goal_[k] = v[2][k] + t * (v[0][k] - v[2][k]);
            goal_[4 + k]  = 2.0 * cap_[0] * ((k == 0 ? 1.0 : 0.0) - v[0][k]) - (k == 1 ? 1.0 : 0.0);
            goal_[8 + k]  = 2.0 * cap_[1] * (v[1][k] - v[2][k]) - (k == 2 ? 1.0 : 0.0);
            goal_[12 + k] = 2.0 * cap_[2] * (v[1][k] - v[4][k]) - (k == 3 ? 1.0 : 0.0);
        }
    }
    Part p_; Place place_;
    Glide knob_[3];
    double cap_[3] {}, goal_[16] {}, state_[2][3] {};
    Walk walk_[16];
    bool walking_ = false;
};

// --- power amplifier ---------------------------------------------------------------------------------------------------
class PowerElement final : public Element
{
public:
    PowerElement (const Part& p, const Settings& s, const Place& at, double trim, double preampTrim)
        : place_ (at), gain_ (dsp::dbToGain (p.amount.hi)), trim_ (trim), preampTrim_ (preampTrim), param_ (s.data->powerAmp)
    {
        on_.prepare (at.stepsPerSecond);
        const auto* v = p.v;
        const double rails = v[0], knee = v[2], bend = v[3], height = v[4], width = v[5];
        const double lost = 1.0 / (1.0 + height / rails);
        curve_.build ([=] (double x) { return ceilingCurve (x - height * x / std::sqrt (width * width + x * x), rails, rails, knee, bend); }, rails * lost);
    }
    void aim (const Settings& s) noexcept override { on_.aim (param_ < 0 || s.value[param_] >= 0.5f ? 1.0 : 0.0); }
    bool step (bool now) noexcept override
    {
        if (now) { on_.snap(); walk_.snap (on_.value()); return true; }
        const bool moving = on_.step();
        walk_.to (on_.value(), 1.0 / place_.step);
        return moving;
    }
    void run (int c, double* x, int n) noexcept override
    {
        double w = walk_.now;
        const bool mixes = w != 1.0 || walk_.step != 0.0;
        double around[kLongest];
        if (mixes) for (int i = 0; i < n; ++i) around[i] = preampTrim_ * x[i];
        for (int i = 0; i < n; ++i) x[i] *= gain_;
        mean_[c].run (curve_, x, n);
        for (int i = 0; i < n; ++i) x[i] *= trim_;
        if (mixes) for (int i = 0; i < n; ++i) { w += walk_.step; x[i] = w * x[i] + (1.0 - w) * around[i]; }
        walk_.end = w;
    }
    void commit() noexcept override { walk_.commit(); }
    void reset() noexcept override { mean_[0] = mean_[1] = {}; }
    void calm() noexcept override { mean_[0].calm(); mean_[1].calm(); }
    void share() noexcept override { mean_[1] = mean_[0]; }
private:
    Place place_;
    double gain_, trim_, preampTrim_;
    int param_;
    Glide on_;
    Walk walk_;
    Curve curve_;
    Mean mean_[2];
};
} // namespace

std::unique_ptr<Element> makeElement (const Part& p, const Settings& s, const Element::Place& at, double powerTrim, double preampTrim)
{
    switch (p.kind)
    {
        case Kind::gain:        return std::make_unique<GainElement> (p, at);
        case Kind::peak: case Kind::lowShelf: case Kind::highShelf: case Kind::lowpass: case Kind::highpass:
                                return std::make_unique<FilterElement> (p, at);
        case Kind::clip:        return std::make_unique<ClipElement> (p, at);
        case Kind::triode:      return std::make_unique<TriodeElement> (p, at);
        case Kind::jfet:        return std::make_unique<JfetElement> (p, at);
        case Kind::inverter:    return std::make_unique<InverterElement> (p, s, at);
        case Kind::transformer: return std::make_unique<TransformerElement> (p, at);
        case Kind::compressor:  return std::make_unique<CompressorElement> (p, s, at);
        case Kind::ladder:      return std::make_unique<LadderElement> (p, at);
        case Kind::power:       return std::make_unique<PowerElement> (p, s, at, powerTrim, preampTrim);
        case Kind::keep: case Kind::split: case Kind::pour: case Kind::blend: case Kind::channels: break; // the path does these itself
    }
    return nullptr;
}
} // namespace mr::amp::path
