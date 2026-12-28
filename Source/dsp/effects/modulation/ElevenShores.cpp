// Eleven movements in one box, each a program of its own behind the same five knobs.
//
// The original is a digital pedal, so there is no circuit to solve. What its knobs do in every program, the ends of their ranges, the
// order on the dial, the notes of the tap switch and the numbers behind MIDI are printed; how a program gets there is not. Below, one
// structure per program. A dial position keeps its value when the program changes, as the software of 2023 does it.
#include "Modulation.h"

#include <array>

namespace mr::modulation
{
namespace shores
{
constexpr double kTurn = 2.0 * kPi;

// What the panel says, worked out once for all programs.
struct Panel
{
    double fs = 48000.0, hz = 1.0, rate = 0.5, depth = 0.5, variable = 0.5, blend = 0.5, feedback = 0.0;
    bool newer = true, fast = true;
};
struct Pair { double l = 0.0, r = 0.0; };

inline double glide (double fs, double seconds) noexcept { return 1.0 - std::exp (-1.0 / (seconds * fs)); }
inline double wave (double p) noexcept { return std::sin (kTurn * p); }
inline double ramp (double lo, double mid, double hi, double x) noexcept { return x < 0.5 ? lo * std::pow (mid / lo, 2.0 * x) : mid * std::pow (hi / mid, 2.0 * x - 1.0); }

struct Turner { double p = 0.0; double next (double hz, double fs) noexcept { p += hz / fs; p -= std::floor (p); return p; } double at (double off) const noexcept { const double q = p + off; return q - std::floor (q); } };

// 0 --- Auto-Wah: two formants like those of a mouth, both opened by the oscillator, one after the other. The knob called Q moves
// energy from the edges of the formants into the space between them as it gets fatter.
struct Mouth
{
    Turner turn; dsp::Svf low[2], high[2];
    void reset() noexcept { turn = {}; for (auto& f : low) f.reset(); for (auto& f : high) f.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); const double x[2] { l, r }; double y[2];
        for (int s = 0; s < 2; ++s)
        {
            const double t = turn.at (0.12 * s), up = 0.5 - 0.5 * std::cos (kTurn * t), late = 0.5 - 0.5 * std::cos (kTurn * (t - 0.09)), q = 1.6 + 6.5 * (1.0 - p.variable);
            low[s].set (p.fs, 260.0 * std::exp2 (1.7 * p.depth * up), q); high[s].set (p.fs, 780.0 * std::exp2 (1.9 * p.depth * late), 1.3 * q);
            const auto a = low[s].process (x[s]), b = high[s].process (x[s]);
            const double body = 0.10 + 0.55 * p.variable; y[s] = 1.25 * a.band / q + 0.8 * body * a.low + 1.75 * b.band / q * (0.6 + 0.4 * p.variable);
        }
        return { y[0], y[1] };
    }
};

// 1 --- Envelope Filter: four poles that the strength of the playing opens. Rate makes both ways of the detector faster.
struct Touch
{
    dsp::Svf a[2], b[2]; double hear = 0.0, open = 0.0;
    void reset() noexcept { for (auto& f : a) f.reset(); for (auto& f : b) f.reset(); hear = open = 0.0; }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        const double now = std::max (std::abs (l), std::abs (r));
        hear += glide_ (now > hear ? 0 : 1, p) * (now - hear);
        // Half a second and more at the left stop, a twentieth of that at the right one.
        const double loud = std::log2 (1.0 + 40.0 * std::pow (30.0, p.depth - 0.5) * hear); open += late (p) * (loud - open);
        const double f = std::min (170.0 * std::exp2 (0.85 * std::min (open, 6.2)), 0.4 * p.fs), q = 0.62 + 5.2 * p.variable * p.variable;
        const double x[2] { l, r }; double y[2];
        for (int s = 0; s < 2; ++s) { a[s].set (p.fs, f, q); b[s].set (p.fs, 1.12 * f, 0.62); y[s] = 1.1 * b[s].process (a[s].process (x[s]).low).low / (1.0 + 0.24 * (q - 0.62)); }
        return { y[0], y[1] };
    }
private:
    double rate_ = -1.0, fs_ = 0.0, up_ = 0.0, down_ = 0.0, late_ = 0.0;
    void times (const Panel& p) noexcept { if (rate_ == p.rate && fs_ == p.fs) return; rate_ = p.rate; fs_ = p.fs; const double k = std::pow (0.05, p.rate); up_ = glide (p.fs, 0.030 * k + 0.0008); down_ = glide (p.fs, 0.60 * k); late_ = glide (p.fs, 0.045 * k + 0.002); }
    double glide_ (int way, const Panel& p) noexcept { times (p); return way == 0 ? up_ : down_; }
    double late (const Panel& p) noexcept { times (p); return late_; }
};

// 2 --- Flanger: the dry sound is a little late as well, so that the moving one can overtake it. It does at the right end of Depth.
struct Overtake
{
    static constexpr double kDry = 0.0012;                    // seconds
    Turner turn; dsp::DelayLine line[2], dry[2]; dsp::OnePole block[2]; double back[2] {};
    void prepare (double fs) { for (auto& d : line) d.prepare ((int) (0.02 * fs)); for (auto& d : dry) d.prepare ((int) (0.004 * fs)); for (auto& b : block) b.set (fs, 90.0); }
    void reset() noexcept { turn = {}; for (auto& d : line) d.reset(); for (auto& d : dry) d.reset(); for (auto& b : block) b.reset(); back[0] = back[1] = 0.0; }
    Pair run (double& l, double& r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); double* const x[2] { &l, &r }; double y[2]; const double g = -0.93 * p.variable;
        // Closest: 0.9 ms behind the dry one, less with Depth, 0.5 ms ahead of it at the end. Farthest: up to 8 ms.
        const double close = kDry + 0.0009 * (1.0 - p.depth) - 0.0005 * std::max (0.0, 10.0 * p.depth - 9.0), far = kDry + 0.0009 + 0.0072 * p.depth;
        for (int s = 0; s < 2; ++s)
        {
            const double t = triangle (turn.at (0.25 * s)), way = 0.5 + 0.5 * t, d = close * std::pow (far / close, way * way * (3.0 - 2.0 * way));
            line[s].push (*x[s] + g * back[s]); y[s] = line[s].read (d * p.fs); back[s] = 3.2 * soft (block[s].high (y[s]) / 3.2);
            dry[s].push (*x[s]); *x[s] = dry[s].read (kDry * p.fs); y[s] *= 1.0 - 0.35 * p.variable;
        }
        return { y[0], y[1] };
    }
};

// 3 --- Phaser: four equal stages. In the software of 2019 Variable sets how far the sides are apart, in that of 2023 it is a tone control, and
// the feedback has a place of its own: none (script), some (block) and more than the old boxes had.
struct Swoop
{
    Turner turn; std::array<std::array<double, 4>, 2> z {}; double back[2] {}; dsp::OnePole tone[2];
    void reset() noexcept { turn = {}; for (auto& s : z) s.fill (0.0); back[0] = back[1] = 0.0; for (auto& t : tone) t.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); const double x[2] { l, r }, given = p.newer ? p.feedback : 0.5, fb = given < 0.5 ? 0.9 * given : 0.45 + 0.84 * (given - 0.5); double y[2];
        for (int s = 0; s < 2; ++s)
        {
            // An oscillator that lingers at the bottom, as a channel that closes makes it.
            const double t = triangle (turn.at (s * (p.newer ? 0.25 : 0.5 * p.variable))), way = 0.5 + 0.5 * t * (1.25 - 0.25 * t * t), f = 170.0 * std::exp2 (4.1 * (0.15 * (1.0 - p.depth) + p.depth * way * (0.55 + 0.45 * way)));
            const double w = std::tan (kPi * std::min (f, 0.4 * p.fs) / p.fs), a = (w - 1.0) / (w + 1.0); double v = x[s] - fb * back[s];
            for (auto& m : z[(size_t) s]) { const double o = a * v + m; m = v - a * o; v = o; }
            back[s] = 3.0 * soft (v / 3.0);
            if (p.newer) { tone[s].set (p.fs, 1500.0); const double low = tone[s].low (v), t2 = 2.0 * p.variable - 1.0; v = low * dsp::dbToGain (-5.0 * t2) + (v - low) * dsp::dbToGain (9.0 * t2); }
            y[s] = v / (1.0 + 0.5 * fb);
        }
        return { y[0], y[1] };
    }
};

// 4 --- U-Vibe: a lamp between four stages with four different capacitors. Variable bends the light, so that the throb leans on its
// upper or its lower part.
struct Lamp
{
    Turner turn; std::array<double, 2> glow {}; std::array<std::array<double, 4>, 2> z {}; dsp::OnePole warm[2]; double fs = 0.0, on = 0.0, off = 0.0;
    void prepare (double rate) { fs = rate; on = glide (rate, 0.012); off = glide (rate, 0.045); for (auto& w : warm) w.set (rate, 5200.0); }
    void reset() noexcept { turn = {}; glow = { 0.3, 0.3 }; for (auto& s : z) s.fill (0.0); for (auto& w : warm) w.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        static constexpr double kFarads[] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };
        turn.next (p.hz, p.fs); const double x[2] { l, r }; double y[2];
        const double bend = std::exp2 (2.6 * p.variable - 1.3), lift = 0.22 * (1.0 - p.depth);
        for (size_t s = 0; s < 2; ++s)
        {
            const double light = lift + p.depth * std::pow (0.5 + 0.5 * wave (turn.at (0.17 * (double) s)), bend); glow[s] += (light > glow[s] ? on : off) * (light - glow[s]);
            const double ohms = 4.7e3 + 230.0e3 * std::exp (-4.4 * glow[s]); double v = 3.0 * soft ((x[s] + 0.10) / 3.0) - 0.0999;
            for (size_t k = 0; k < 4; ++k)
            {
                // Each stage loses a little on the way, as an emitter follower between two others does.
                const double w = std::min (1.0 / (2.0 * p.fs * ohms * kFarads[k]), 4.0), a = (w - 1.0) / (w + 1.0), o = a * v + z[s][k]; z[s][k] = v - a * o; v = 0.985 * o;
            }
            y[s] = warm[s].low (v) * 0.45 + v * 0.55;
        }
        return { y[0], y[1] };
    }
};

// 5 --- Rotary: a horn and a drum that are heavy and get to their speeds in their own time, two microphones, and a speaker that gives in.
struct Turning
{
    double fs = 48000.0, horn = 0.0, drum = 0.5, hornHz = 0.8, drumHz = 0.7; dsp::Svf split, split2; dsp::DelayLine air, floor; dsp::OnePole shade[2], under[2]; bool started = false;
    void prepare (double rate) { fs = rate; air.prepare ((int) (0.006 * rate)); floor.prepare ((int) (0.006 * rate)); split.set (rate, 800.0, 0.7071); split2.set (rate, 800.0, 0.7071); for (auto& u : under) u.set (rate, 35.0); }
    void reset() noexcept { horn = 0.0; drum = 0.5; started = false; split.reset(); split2.reset(); air.reset(); floor.reset(); for (auto& s : shade) s.reset(); for (auto& u : under) u.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        // The knobs set the fast speeds: 1.6 to 10 turns a second for the horn, 1.4 to 8.5 for the drum. Slow is an eighth.
        const double most = 1.6 * std::pow (6.25, p.rate), less = 1.4 * std::pow (6.07, p.depth), hornTo = p.fast ? most : 0.125 * most, drumTo = p.fast ? less : 0.115 * less;
        if (! started) { hornHz = hornTo; drumHz = drumTo; started = true; }
        const double heavy = 5.0 * std::pow (0.05, p.variable), k = 1.0 / (heavy * fs), m = 1.0 / (2.3 * heavy * fs);
        hornHz += k * (hornHz < hornTo ? 1.0 : 1.35) * (hornTo - hornHz); drumHz += m * (drumTo - drumHz);
        horn += hornHz / fs; horn -= std::floor (horn); drum -= drumHz / fs; drum -= std::floor (drum);
        const double in = 0.5 * (l + r), v = 2.6 * (soft ((in + 0.25) / 2.6) - 0.0958);                 // 0.0958: the curve at 0.25 V
        const auto a = split.process (v); const auto b = split2.process (a.low); air.push (a.high - 0.35 * a.band); floor.push (b.low);
        const double bass = std::min (1.0, 2.0 - 2.0 * p.blend), top = std::min (1.0, 2.0 * p.blend); double y[2];
        for (int s = 0; s < 2; ++s)
        {
            const double near = std::cos (kTurn * (horn + 0.32 * s)), front = std::cos (kTurn * (drum + 0.30 * s)), way = (0.0011 - 0.00052 * near) * fs, slow = (0.0011 - 0.00016 * front) * fs;
            const double h = air.read (way); shade[s].set (fs, 2100.0 + 3900.0 * (0.5 + 0.5 * near) * (0.5 + 0.5 * near));
            const double dark = shade[s].low (h), hornOut = (0.62 + 0.38 * near) * (dark + (0.35 + 0.35 * near) * (h - dark));
            y[s] = under[s].high (1.55 * top * hornOut + 1.25 * bass * (0.76 + 0.24 * front) * floor.read (slow));
        }
        return { y[0], y[1] };
    }
};

// 6 --- Auto Swell: a new note closes the volume and lets it come back. The harder the pick, the sooner, and Variable says how much of that
// counts. What swells can waver a little on its way: Depth.
struct Dawn
{
    double quick = 0.0, slow = 0.0, open = 0.0, height = 0.0, hold = 0.0, strong = 0.5; bool rising = false; Turner turn; dsp::DelayLine line[2];
    void prepare (double fs) { for (auto& d : line) d.prepare ((int) (0.03 * fs)); }
    void reset() noexcept { quick = slow = open = height = hold = 0.0; strong = 0.5; rising = false; turn = {}; for (auto& d : line) d.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        const double now = std::max (std::abs (l), std::abs (r)); quick = std::max (now, quick - 28.0 * quick / p.fs); slow += (quick > slow ? 9.0 : 14.0) / p.fs * (quick - slow);
        hold -= 1.0 / p.fs;
        const double eager = 1.0 - p.variable;
        if (quick > (1.35 + 0.65 * p.variable) * slow + 0.006 && hold <= 0.0) { hold = 0.09; rising = true; height = 0.0; strong = 0.0; }
        if (hold > 0.0) strong = std::max (strong, std::min (1.0, quick / 0.9));
        if (quick < 0.004) { rising = false; height = std::max (0.0, height - 6.0 / p.fs); }
        // From 40 ms at the left stop of Rate to 3 s at the right one, up to six times sooner for a hard pick.
        const double seconds = 0.04 * std::pow (75.0, p.rate) / (1.0 + 5.0 * eager * strong);
        if (rising) height = std::min (1.0, height + 1.0 / (seconds * p.fs));
        const double aim = height * height * (3.0 - 2.0 * height); open += (aim < open ? 1.0 / 0.009 : 1.0 / 0.004) / p.fs * (aim - open);
        turn.next (0.65, p.fs); const double x[2] { l, r }; double y[2];
        for (int s = 0; s < 2; ++s) { line[s].push (x[s]); const double d = 0.0065 + 0.0036 * p.depth * wave (turn.at (0.25 * s)), m = line[s].read (d * p.fs), mix = std::min (1.0, 4.0 * p.depth); y[s] = open * (x[s] + mix * (0.62 * (x[s] + m) - x[s])); }
        return { y[0], y[1] };
    }
};

// The wave of both tremolos: hardly anything at the left stop of Depth, a full sine near the end, a square at the end. `share`: of a turn
// spent open.
struct Throb
{
    double smooth[2] { 0.5, 0.5 };
    double at (int s, double p, double share, double depth, double fs) noexcept
    {
        const double q = p < share ? 0.5 * p / share : 0.5 + 0.5 * (p - share) / (1.0 - share), sine = 0.5 + 0.5 * wave (q), hard = std::clamp (10.0 * depth - 9.0, 0.0, 1.0), square = q < 0.5 ? 1.0 : 0.0;
        smooth[s] += glide_ (fs) * (sine + hard * (square - sine) - smooth[s]); return smooth[s];
    }
    void reset() noexcept { smooth[0] = smooth[1] = 0.5; }
private:
    double fs_ = 0.0, k_ = 1.0; double glide_ (double fs) noexcept { if (fs != fs_) { fs_ = fs; k_ = glide (fs, 0.0012); } return k_; }
};

// 7 --- Tremolo: Blend turns the right side against the left one, up to half a turn.
struct Swamp
{
    Turner turn; Throb throb; void reset() noexcept { turn = {}; throb.reset(); }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); const double share = 0.22 + 0.56 * p.variable, d = std::min (1.0, p.depth / 0.9), a = throb.at (0, turn.at (0.0), share, p.depth, p.fs), b = throb.at (1, turn.at (0.5 * p.blend), share, p.depth, p.fs);
        return { l * (1.0 - d * (1.0 - a)), r * (1.0 - d * (1.0 - b)) };
    }
};

// 8 --- Harmonic Tremolo: lows and highs take turns. Blend is where they part: 100, 700, 2500 Hz.
struct Tides
{
    Turner turn; Throb throb; dsp::OnePole a[2], b[2], c[2], d[2]; void reset() noexcept { turn = {}; throb.reset(); for (int s = 0; s < 2; ++s) { a[s].reset(); b[s].reset(); c[s].reset(); d[s].reset(); } }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); const double share = 0.22 + 0.56 * p.variable, deep = std::min (1.0, p.depth / 0.9), f = ramp (100.0, 700.0, 2500.0, p.blend), x[2] { l, r }; double y[2];
        for (int s = 0; s < 2; ++s)
        {
            // Two poles to each side, the upper one turned over: together they are flat.
            a[s].set (p.fs, f); b[s].set (p.fs, f); c[s].set (p.fs, f); d[s].set (p.fs, f); const double low = b[s].low (a[s].low (x[s])), high = d[s].high (c[s].high (x[s])), t = throb.at (s, turn.at (0.0), share, p.depth, p.fs);
            y[s] = 1.12 * (low * (1.0 - deep * (1.0 - t)) - high * (1.0 - deep * t));
        }
        return { y[0], y[1] };
    }
};

// 9 --- Chorus: one wave, one line a side. The way of the line gets shorter the faster it goes, so the pitch never strays beyond a third of
// a semitone. Variable: a tone control in 2023, before that how much of the lows the effect keeps.
struct OneWave
{
    Turner turn; dsp::DelayLine line[2]; dsp::OnePole tilt[2], cut[2];
    void prepare (double fs) { for (auto& d : line) d.prepare ((int) (0.03 * fs)); for (auto& t : tilt) t.set (fs, 1300.0); }
    void reset() noexcept { turn = {}; for (int s = 0; s < 2; ++s) { line[s].reset(); tilt[s].reset(); cut[s].reset(); } }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        turn.next (p.hz, p.fs); const double x[2] { l, r }, way = p.depth * std::min (0.0042, 0.019 / (kTurn * p.hz)); double y[2];
        for (int s = 0; s < 2; ++s)
        {
            line[s].push (x[s]); double v = line[s].read ((0.0072 + 0.0008 * s + way * wave (turn.at (0.25 * s))) * p.fs);
            if (p.newer) { const double low = tilt[s].low (v), t = 2.0 * p.variable - 1.0; v = low * dsp::dbToGain (-3.0 * t) + (v - low) * dsp::dbToGain (t < 0.0 ? 16.0 * t : 7.0 * t); }
            else { cut[s].set (p.fs, 700.0 * std::pow (0.028, p.variable)); v = cut[s].high (v); }
            y[s] = v;
        }
        return { y[0], y[1] };
    }
};

// 10 --- Dimension: more waves. Four lines, two and two against each other, so that hardly any pitch is heard, and a second, slower wave that
// moves the pairs apart. Each side gets the other pair upside down, which is where the width comes from.
struct ManyWaves
{
    Turner one, two; dsp::DelayLine line; dsp::OnePole cut[2], cross[2];
    void prepare (double fs) { line.prepare ((int) (0.04 * fs)); for (auto& c : cross) c.set (fs, 260.0); }
    void reset() noexcept { one = two = {}; line.reset(); for (int s = 0; s < 2; ++s) { cut[s].reset(); cross[s].reset(); } }
    Pair run (double l, double r, const Panel& p) noexcept
    {
        one.next (p.hz, p.fs); two.next (0.37 * p.hz, p.fs); line.push (0.5 * (l + r)); const double way = p.depth * std::min (0.0021, 0.016 / (kTurn * p.hz)), off = 0.45 * way * wave (two.p), t = wave (one.p), u = wave (one.at (0.21));
        const auto tap = [&] (double base, double w) { return line.read ((base + w) * p.fs); };
        const double a = tap (0.0061, way * t + off), b = tap (0.0104, -way * t - off), c = tap (0.0079, way * u - off), d = tap (0.0127, -way * u + off);
        const double f = 520.0 * std::pow (0.035, p.variable); cut[0].set (p.fs, f); cut[1].set (p.fs, f);
        const double left = 0.62 * (a + d), right = 0.62 * (b + c), y = cut[0].high (left - 0.62 * cross[1].high (right)), z = cut[1].high (right - 0.62 * cross[0].high (left));
        return { y, z };
    }
};

enum Program { autoWah, envelope, flanger, phaser, vibe, rotary, swell, tremolo, harmonic, chorus, dimension };

class ElevenShores : public ModEffect
{
public:
    enum Param { program, rate, depth, blend, variable, volume, divide, ramp_, feedback, software };
    explicit ElevenShores (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.4; }

private:
    bool mayLink() const noexcept override { return false; }                                            // every program has two sides
    void build() override
    {
        overtake_.prepare (fs()); lamp_.prepare (fs()); turning_.prepare (fs()); dawn_.prepare (fs()); oneWave_.prepare (fs()); manyWaves_.prepare (fs());
        out_ = 1.0 / (0.010 * fs()); in_ = 1.0 / (0.016 * fs()); hurry_ = glide (fs(), 0.070);
    }
    void clear() noexcept override { now_ = picked (program); newer_ = picked (software) == 0; fade_ = 1.0; wait_ = 0; panel_.hz = speed_; panel_.depth = deep_; begin(); }
    void begin() noexcept
    {
        mouth_.reset(); touch_.reset(); overtake_.reset(); swoop_.reset(); lamp_.reset(); turning_.reset(); dawn_.reset(); swamp_.reset(); tides_.reset(); oneWave_.reset(); manyWaves_.reset();
    }
    void beforeBlock (int) noexcept override { tempo(); }
    // Rate from 0.1 to 10 Hz, or a note of the tapped tempo: the pedal's own fifteen.
    void tempo() noexcept
    {
        static constexpr double kBeats[] { 0.0, 1.0, 0.75, 0.5, 0.25, 2.0, 4.0, 1.5, 2.0 / 3.0, 0.375, 3.0, 6.0, 1.0 / 6.0, 1.0 / 3.0, 4.0 / 3.0, 8.0 / 3.0 };
        const double beats = kBeats[(size_t) picked (divide)], knob = 0.1 * std::pow (100.0, value (rate) / 10.0);
        speed_ = beats > 0.0 ? std::clamp (songBpm() / 60.0 / beats, 0.02, 20.0) : knob;
        // The programs that turn Rate into something else than an oscillator hear the knob alone.
        panel_.rate = value (rate) / 10.0;
    }
    void dials() noexcept override
    {
        panel_.fs = fs(); deep_ = value (depth) / 10.0; panel_.variable = value (variable) / 10.0; panel_.blend = value (blend) / 10.0; panel_.feedback = value (feedback) / 10.0; panel_.fast = picked (ramp_) == 0;
        tempo(); to (level_, dsp::dbToGain (value (volume)));
        const Blend b (100.0 * panel_.blend); to (dry_, b.dry); to (wet_, b.wet);
    }
    void frame (double& l, double& r) noexcept override
    {
        const int wanted = picked (program); const bool newer = picked (software) == 0;
        if (wanted != now_ || newer != newer_) { fade_ -= out_; if (fade_ <= 0.0) { fade_ = 0.0; now_ = wanted; newer_ = newer; begin(); wait_ = (int) (0.018 * fs()); } } else if (wait_ > 0) --wait_; else if (fade_ < 1.0) fade_ = std::min (1.0, fade_ + in_);   // the lines of a new program fill before it is heard
        panel_.newer = newer_; 
        // A new note of the tempo is reached in a moment, not at once.
        panel_.hz += hurry_ * (speed_ - panel_.hz); Pair w;
        // Where Depth is the way of a line it moves gently, or the knob itself would be heard as a glide.
        const bool line = now_ == flanger || now_ == swell || now_ == chorus || now_ == dimension; panel_.depth += (line ? hurry_ : 1.0) * (deep_ - panel_.depth); double a = l, b = r; bool mixes = true;
        switch (now_)
        {
            case autoWah:   w = mouth_.run (a, b, panel_); break;
            case envelope:  w = touch_.run (a, b, panel_); break;
            case flanger:   w = overtake_.run (a, b, panel_); break;
            case phaser:    w = swoop_.run (a, b, panel_); break;
            case vibe:      w = lamp_.run (a, b, panel_); break;
            case rotary:    w = turning_.run (a, b, panel_); mixes = false; break;
            case swell:     w = dawn_.run (a, b, panel_); break;
            case tremolo:   w = swamp_.run (a, b, panel_); mixes = false; break;
            case harmonic:  w = tides_.run (a, b, panel_); mixes = false; break;
            case chorus:    w = oneWave_.run (a, b, panel_); break;
            default:        w = manyWaves_.run (a, b, panel_); break;
        }
        const double g = level_.next() * fade_ * fade_ * (3.0 - 2.0 * fade_), d = dry_.next(), e = wet_.next();
        l = g * (mixes ? d * a + e * w.l : w.l); r = g * (mixes ? d * b + e * w.r : w.r);
    }

    Panel panel_;
    Mouth mouth_; Touch touch_; Overtake overtake_; Swoop swoop_; Lamp lamp_; Turning turning_; Dawn dawn_; Swamp swamp_; Tides tides_; OneWave oneWave_; ManyWaves manyWaves_;
    Ramp level_, dry_, wet_;
    double fade_ = 1.0, out_ = 0.01, in_ = 0.01, hurry_ = 0.001, speed_ = 1.0, deep_ = 0.5;
    int now_ = chorus, wait_ = 0;
    bool newer_ = true;
};
} // namespace shores

void addElevenShores (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.eleven-shores";
    i.name = "Eleven Shores";
    i.reference = "Wampler Terraform";
    i.method = Method::behavioural;
    i.note = "All eleven programs in the order of the dial, both sides, and the tap switch with its fifteen notes, which here follow the tempo of the song. After the maker's guide of 2023 and its addendum: what each knob does in each program, Rate from 0.1 to 10 Hz, Volume from -6 to +6 dB, Blend with both at full in the middle, the crossover at 100, 700 and 2500 Hz, the side of the tremolo turned by 0, 90 and 180 degrees, a flanger that goes through zero at the end of Depth, and the feedback of the phaser from script over block to beyond. "
             "Software 2023 makes Variable a tone control in Chorus and Phaser; 2019 leaves it as bass and as width, as before. How the programs work inside is not published and is ours, one engine for each. "
             "In Tremolo Blend turns the sides, in Harmonic Tremolo it is the crossover, in Rotary the balance of drum and horn. Fast / Slow is the ramp of the rotary, Phaser Feedback works in the phaser alone and only with the software of 2023, which brought it. Volume comes at -3 dB, because dry and wet together are louder than either. Pre/Post is where the block stands in the chain; the eight presets are the scenes of the app.";
    i.params = {
        choice ("program", "Program", { "Auto-Wah", "Envelope Filter", "Flanger", "Phaser", "U-Vibe", "Rotary", "Auto Swell", "Tremolo", "Harmonic Tremolo", "Chorus", "Dimension" }, 9),
        speedKnob ("rate", "Rate", 4.2f),
        knob ("depth", "Depth", 5.0f),
        knob ("blend", "Blend", 5.0f),
        knob ("variable", "Variable", 5.0f),
        decibels ("volume", "Volume", -6.0f, 6.0f, -3.0f),
        choice ("divide", "Tap Subdivision", { "Off", "Quarter", "Dotted Eighth", "Eighth", "Sixteenth", "Half", "Whole", "Dotted Quarter", "Triplet Quarter", "Dotted Sixteenth", "Dotted Half", "Dotted Whole", "Triplet Sixteenth", "Triplet Eighth", "Triplet Half", "Triplet Whole" }, 0),
        choice ("ramp", "Rotary Speed", { "Fast", "Slow" }, 0),
        knob ("feedback", "Phaser Feedback", 5.0f),
        choice ("software", "Software", { "2023", "2019" }, 0),
    };
    addBlock<shores::ElevenShores> (r, i);
}
} // namespace mr::modulation
