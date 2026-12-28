// Six Currents: a modulation machine with one oscillator, six programs of three types each, and a worn-out signal chain behind all of them.
//
//   oscillator (Shape, Sym, Warble) -> program -> Drive -> Noise -> Age -> Space -> Skip -> out
//
// What is its own here is what the programs have in common. The oscillator has a movable middle: Sym lets the first half of a turn take longer than the
// second or the other way round, so a triangle becomes a saw. Warble shakes it: up to noon the turn hurries and hesitates and its height sinks, from
// there on it is drawn towards places nobody knows beforehand. And everything that is worn is one dial, Lo-Fi, over six amounts.
//
//   Chorus   a head that runs after the oscillator, but never faster than Lag allows: Lag is the most a voice may be out of tune. One voice; two, one
//            behind the other, the second at a pace and depth of its own; three beside each other
//   Phaser   a pair of poles that turns, two such pairs that come together and part again, or four single turns far apart through which the wave runs one
//            after the other. All of it is made of rotations, in which nothing is gained or lost however fast they are moved; nothing is fed back around it.
//            X draws the pairs together: the hollow gets narrow and a peak grows beside it
//   Tremolo  loudness; lows against highs; or fifteen patterns of sixteen steps
//   Vibrato  the oscillator; a record, whose speed under the needle comes from its hole beside the middle and from a tone arm that a warp sets swinging;
//            a tape with a capstan that is not quite round
//   Rotary   a horn and a drum behind the slats of a cabinet. The openings stand still, each with its own way to two microphones; the beam of the horn
//            sweeps over them, its treble narrower than its middle. Type lets one of the two stand still, Warble makes the motor uneven
//   Filter   low-pass, high-pass or band-pass; Env opens it here instead of the tone
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <array>
#include <cassert>
#include <utility>

namespace mr::modulation
{
namespace
{
using dsp::kPi;
constexpr int kStep = 16;                                   // samples between two places of anything that moves
enum Program { chorus, phaser, tremolo, vibrato, rotary, filter };
enum Param { rateP, depthP, lofiP, shapeP, typeP, programP, toneP, symP, xP, envP, driveP, spaceP, ageP, noiseP, warbleP, spinP, skipP, volumeP, kParams };

inline double kept (double x) noexcept { return (x + 1.0e-18) - 1.0e-18; }
inline double turned (double p) noexcept { return p - std::floor (p); }
inline double hill (double x) noexcept { return x * x * (3.0 - 2.0 * x); }

// From one step to the next in a straight line.
struct Line { double from = 0.0, to = 0.0; void go (double v) noexcept { from = to; to = v; } void snap (double v) noexcept { from = to = v; } double at (double f) const noexcept { return from + f * (to - from); } };
// A dial that glides, looked at once a step.
struct Dial { double now = 0.0, k = 1.0; void prepare (double fs, double ms) noexcept { k = 1.0 - std::exp (-1000.0 * kStep / (ms * fs)); } void go (double v, bool jump) noexcept { now = jump ? v : now + k * (v - now); } };

class Current
{
public:
    void prepare (double fs) noexcept { fs_ = fs; clear(); }
    void clear() noexcept { p_ = 0.0; luck_ = dsp::Noise (0x6A09E667u); for (auto& w : wander_) w = {}; for (auto& s : soft_) s = 0.0; fresh_ = true; }
    void aim (double hz, int shape, double sym, double warble) noexcept { hz_ = hz; shape_ = shape; middle_ = 0.5 + 0.47 * (2.0 * sym - 1.0); gentle_ = std::min (1.0, 2.0 * warble); wild_ = std::max (0.0, 2.0 * warble - 1.0); }
    void step() noexcept
    {
        p_ += hz_ * kStep / fs_; if (p_ >= 1.0) p_ -= std::floor (p_);
        constexpr double pace[4] { 0.61, 0.37, 1.83, 1.27 }; for (int k = 0; k < 4; ++k) { auto& w = wander_[k]; w.at += std::max (0.08, hz_) * pace[k] * kStep / fs_; if (w.at >= 1.0 || fresh_) { w.at -= std::floor (w.at); w.from = w.to; w.to = luck_.next(); } }
        fresh_ = false;
    }
    double phase() const noexcept { return p_; }
    double wander (int k) const noexcept { const auto& w = wander_[k]; return w.from + (w.to - w.from) * hill (w.at); }
    // -1..1, `off` turns ahead; `curvy`: the three shapes as three bends of a sine, as a motor makes them. `voice`: whose edge is kept from clicking.
    double at (double off, int voice, bool curvy = false) noexcept
    {
        const double p = turned (p_ + off + 0.20 * gentle_ * wander (0)), u = p < middle_ ? 0.5 * p / middle_ : 0.5 + 0.5 * (p - middle_) / (1.0 - middle_), s = -std::cos (2.0 * kPi * u); double v = s;
        if (curvy) { if (shape_ == 1) v = (s + 0.30 * s * std::abs (s)) / 1.30; else if (shape_ == 2) v = 1.36 * s / std::sqrt (1.0 + 0.85 * s * s); }
        else if (shape_ == 1) v = u < 0.5 ? 4.0 * u - 1.0 : 3.0 - 4.0 * u; else if (shape_ == 2) v = u < 0.5 ? 1.0 : -1.0;
        v *= 1.0 - 0.45 * gentle_ * (0.5 + 0.5 * wander (1)); v = std::clamp (v + wild_ * (1.25 * wander (2 + (off > 0.0 ? 1 : 0)) - v), -1.0, 1.0); auto& e = soft_[voice]; const double k = 1.0 - std::exp (-kStep / (0.0022 * fs_)); e += k * (v - e); return shape_ == 2 && ! curvy ? e : (e = v);
    }
private:
    struct Wander { double at = 0.0, from = 0.0, to = 0.0; };
    double fs_ = 48000.0, p_ = 0.0, hz_ = 1.0, middle_ = 0.5, gentle_ = 0.0, wild_ = 0.0; int shape_ = 0; bool fresh_ = true; Wander wander_[4]; double soft_[8] {}; dsp::Noise luck_;
};

// A reading head that is told where to go and may not go faster than `most` samples in a sample. It leaves and arrives softly.
struct Head
{
    double place = 200.0, speed = 0.0; Line line;
    void snap (double v) noexcept { place = v; speed = 0.0; line.snap (v); }
    void go (double want, double most, double fs) noexcept { const double wish = std::clamp ((want - place) / (0.006 * fs), -most, most); speed += (1.0 - std::exp (-kStep / (0.003 * fs))) * (wish - speed); place = std::max (4.0, place + speed * kStep); line.go (place); }
};

// Two rotations, one inside the other: a pair of poles that passes everything equally loud and turns its phase once round. `angle`: where the half turn lies;
// `wide`: how wide it is there. Being rotations they keep their energy at any speed of the sweep.
struct Turning { double k1 = 0.0, c1 = 1.0, k2 = 0.0, c2 = 1.0; void set (double angle, double wide) noexcept { k1 = -std::cos (angle); c1 = std::sin (angle); const double w = std::tan (std::min (0.5 * wide, 1.45)); k2 = (1.0 - w) / (1.0 + w); c2 = std::sqrt (std::max (0.0, 1.0 - k2 * k2)); } };
struct Pair
{
    double near = 0.0, deep = 0.0;
    void clear() noexcept { near = deep = 0.0; }
    // `beside`: what goes round inside, a quarter turn away from what the half turn takes out. It lifts one side of the hollow.
    double run (double x, const Turning& t, double& beside) noexcept
    {
        const double in = t.c2 * x - t.k2 * near, out = t.k2 * x + t.c2 * near; beside += deep * t.c2 / (1.0 + t.k2);
        near = kept (t.k1 * in + t.c1 * deep); deep = kept (t.c1 * in - t.k1 * deep); return out;
    }
};
// One rotation alone: a quarter turn at its corner, and half a turn at the end.
struct Single { double s = 0.0; double run (double x, double k, double c) noexcept { const double y = k * x + c * s; s = kept (c * x - k * s); return y; } };

// A record under a needle. What the needle hears is a speed: the hole beside the middle lets it rise and fall once a turn, and two warps throw the arm up,
// which then swings on its own spring, some nine times a second, until it has come to rest. The place in the groove is what these speeds add up to.
struct Needle
{
    double arm = 0.0, push = 0.0, place = 0.0; Line line, tilt;
    void clear() noexcept { arm = push = place = 0.0; }
    static double warp (double p) noexcept { const auto hump = [p] (double at, double wide) { double d = p - at; d -= std::round (d); d /= wide; return std::exp (-d * d); }; return hump (0.21, 0.030) - 0.62 * hump (0.68, 0.052); }
    void step (double p, double off, double depth, double fs, bool jump) noexcept
    {
        constexpr double w = 2.0 * kPi * 9.2, damp = 0.16; const double dt = kStep / fs; push += dt * (w * w * (warp (p) - arm) - 2.0 * damp * w * push); arm += dt * push;
        const double speed = depth * (0.030 * off + 0.00042 * push); place += dt * speed; place -= place * dt / 1.6; if (jump) line.snap (0.0165 * fs); else line.go (fs * std::clamp (0.0165 + place, 0.0012, 0.045)); const double v = 1.0 - 0.10 * depth * arm; if (jump) tilt.snap (v); else tilt.go (v);
    }
};
// A scratch lies across many grooves: it comes back with every turn, a little further on each time, grows and is gone again.
struct Scratch { double at = 0.0, creeps = 0.0, size = 0.0; int turns = 0, lasts = 1; };

struct Pole2                                                // a state-variable pair, its corner given as tan (pi f / fs)
{
    double a = 0.0, b = 0.0; void clear() noexcept { a = b = 0.0; }
    void run (double x, double g, double k, double& low, double& band, double& high) noexcept { high = (x - (g + k) * a - b) / (1.0 + g * (g + k)); band = g * high + a; low = g * band + b; a = kept (g * high + band); b = kept (g * band + low); }
};

// A small reverb: four lines, and what comes back from them is one number of four parts that is multiplied by another one of length one.
class Nook
{
public:
    void prepare (double fs) { fs_ = fs; for (auto& l : line_) l.prepare ((int) (0.075 * fs)); for (auto& t : tap_) t.prepare ((int) (0.024 * fs)); clear(); }
    void clear() noexcept { for (auto& l : line_) l.reset(); for (auto& t : tap_) t.reset(); for (double& v : dull_) v = 0.0; }
    void aim (double seconds, double size) noexcept { constexpr double ms[4] { 23.9, 31.3, 38.7, 46.1 }; for (int k = 0; k < 4; ++k) { const double want = std::round (0.001 * ms[k] * size * fs_); if (len_[k] < 1.0) len_[k] = want; else len_[k] += std::clamp (want - len_[k], -0.6, 0.6); keep_[k] = std::pow (10.0, -3.0 * len_[k] / fs_ / seconds); } soft_ = 1.0 - std::exp (-2.0 * kPi * 3600.0 / fs_); }
    void settle() noexcept { for (double& l : len_) l = 0.0; }
    void run (double l, double r, double& outL, double& outR) noexcept
    {
        double q[4]; for (int k = 0; k < 4; ++k) { const double x = line_[k].read (len_[k]); dull_[k] = kept (dull_[k] + soft_ * (x - dull_[k])); q[k] = keep_[k] * (0.35 * x + 0.65 * dull_[k]); }
        // Twelve bare echoes, none of them twice the time of another, before anything goes round.
        tap_[0].push (l); tap_[1].push (r); constexpr double ms[12] { 3.1, 4.7, 6.1, 7.9, 9.3, 11.1, 12.7, 14.3, 16.7, 18.1, 20.3, 22.1 }; double in[4] {}; for (int k = 0; k < 12; ++k) in[k % 4] += ((k * 5) % 7 < 3 ? -0.42 : 0.42) * tap_[k & 1].tap ((int) (0.001 * ms[k] * fs_));
        constexpr double w = 0.38, x = 0.56, y = -0.61, z = 0.41; constexpr double n = 0.99959;                       // n: one over the length of the four
        line_[0].push (in[0] + n * (w * q[0] - x * q[1] - y * q[2] - z * q[3])); line_[1].push (in[1] + n * (w * q[1] + x * q[0] + y * q[3] - z * q[2])); line_[2].push (in[2] + n * (w * q[2] - x * q[3] + y * q[0] + z * q[1])); line_[3].push (in[3] + n * (w * q[3] + x * q[2] - y * q[1] + z * q[0]));
        outL = in[0] - in[2] + q[0] + q[1] - q[3]; outR = in[1] - in[3] + q[2] - q[1] + q[3];
    }
private:
    double fs_ = 48000.0, len_[4] {}, keep_[4] {}, dull_[4] {}, soft_ = 0.4; dsp::DelayLine line_[4], tap_[2];
};

// Fifteen patterns of our own, sixteen steps each, how loud from 0 to 9.
constexpr const char* kPatterns[3][5] {
    { "9999000099990000", "9900990099009900", "9990999099909990", "9000900090009000", "9999999900000000" },
    { "9009009009009000", "9909909909909900", "9000009000900000", "9909000099090000", "9090009090900090" },
    { "9753975397539753", "3579357935793579", "9630963096309999", "9080706050403020", "9292925292925252" } };

class SixCurrents : public Effect
{
public:
    SixCurrents() { constexpr float def[kParams] { 0.8f, 5, 0, 0, 0, 0, 7, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; for (int i = 0; i < kParams; ++i) value_[i] = def[i]; }
    void prepare (double fs, int) override
    {
        fs_ = fs; current_.prepare (fs); second_.prepare (fs); hollow_ = std::tan (kPi * 118.0 / fs); honk_ = std::tan (kPi * 1050.0 / fs); shut_ = std::tan (kPi * 5600.0 / fs); cross_ = std::tan (kPi * 800.0 / fs); beam_ = 1.0 - std::exp (-2.0 * kPi * 2600.0 / fs); soft_ = 1.0 - std::exp (-2.0 * kPi * std::min (11000.0, 0.4 * fs) / fs); nook_.prepare (fs); for (auto& row : line_) for (auto& l : row) l.prepare ((int) (0.075 * fs)); { size_t n = 256; while ((double) n < 0.012 * fs) n <<= 1; for (auto& o : slat_) o.past.assign (n, 0.0f); } for (auto& p : past_) { size_t n = 1024; while ((double) n < 1.7 * fs) n <<= 1; p.assign (n, 0.0f); }
        for (auto& o : over_) o.setFactor (fs > 80000.0 ? 2 : 4); for (auto* d : { &depth_, &lofi_, &tone_, &sym_, &x_, &env_, &drive_, &space_, &noise_, &warble_, &volume_, &age_ }) d->prepare (fs, 18.0);
        for (int c = 0; c < 2; ++c) { split_[c].set (fs, 740.0); rest_[c].set (fs, 9.0); rumble_[c].set (fs, 70.0); } reset();
    }
    void reset() noexcept override
    {
        current_.clear(); second_.clear(); count_ = 0.0; before_ = hum_ = 0.0; for (double& g : grain_) g = 0.0; for (double& b : beat_) b = 0.0; for (auto& p : past_) std::fill (p.begin(), p.end(), 0.0f); program_ = (int) value_[programP]; type_ = (int) value_[typeP]; goal_ = 1.0; pass_.now = 1.0; share_.snap (1.0); follow_ = 0.0; at_ = 0; past_at_ = 0; skip_ = -1; skipping_ = 0.0; luck_ = dsp::Noise (0xBB67AE85u); pop_[0] = pop_[1] = 0.0; wipe(); step (true); step (true);
    }
    void setParameter (int i, float v) noexcept override { if (i < 0 || i >= kParams) return; const auto& r = kRange[i]; value_[i] = v > r[0] ? (v < r[1] ? v : r[1]) : r[0]; if (i == programP || i == typeP || i == shapeP || i == ageP || i == spinP) value_[i] = std::round (value_[i]); }
    double tailSeconds() const noexcept override { return 0.4 + (value_[spaceP] * value_[lofiP] > 0.0f ? 0.05 * value_[spaceP] * value_[lofiP] : 0.0); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (at_ == 0) step (false);
            const double f = (at_ + 1.0) / kStep; double x[2] { b.left[i], b.right[i] }, y[2]; const double loud = std::max (std::abs (x[0]), std::abs (x[1])); follow_ += (loud > follow_ ? rise_ : fall_) * (loud - follow_);
            switch (program_) { case chorus: voices (x, y, f); break; case phaser: stages (x, y, f); break; case tremolo: loudness (x, y, f); break; case vibrato: motors (x, y, f); break; case rotary: cabinet (x, y, f); break; default: corners (x, y, f); break; }
            worn (y, f); if (skip_ >= 0 || skipping_ > 0.0 || value_[skipP] >= 0.5f) again (y);
            if (skip_ < 0) { past_[0][past_at_] = (float) y[0]; past_[1][past_at_] = (float) y[1]; past_at_ = (past_at_ + 1) & (past_[0].size() - 1); }
            const double p = share_.at (f), g = gain_.at (f); b.left[i] = (float) (g * (x[0] + p * (y[0] - x[0]))); b.right[i] = (float) (g * (x[1] + p * (y[1] - x[1]))); at_ = (at_ + 1) % kStep;
        }
    }

private:
    static constexpr float kRange[kParams][2] { { 0.05f, 12 }, { 0, 10 }, { 0, 10 }, { 0, 2 }, { 0, 2 }, { 0, 5 }, { 0, 10 }, { 0, 10 }, { 0, 10 }, { 0, 10 }, { 0, 10 }, { 0, 10 }, { 0, 4 }, { 0, 10 }, { 0, 10 }, { 0, 2 }, { 0, 1 }, { 0, 4 } };
    double part (int i) const noexcept { return 0.1 * value_[i]; }

    // Everything a program remembers.
    void wipe() noexcept
    {
        for (auto& row : line_) for (auto& l : row) l.reset(); for (auto& row : pair_) for (auto& p : row) p.clear(); for (auto& row : single_) for (auto& s : row) s.s = 0.0; back1_[0] = back1_[1] = 0.0; for (auto& n : needle_) n.clear(); for (auto& s : scratch_) s = {}; for (auto& o : slat_) { std::fill (o.past.begin(), o.past.end(), 0.0f); o.dull = 0.0; } treble_ = 0.0; out_ = 0; for (auto& p : pole_) p.clear(); for (auto& t : top_) t = 0.0; for (auto& t : cap_) t = 0.0; for (auto& p : box_) p.clear(); for (auto& s : split_) s.reset(); for (auto& s : rest_) s.reset(); for (auto& s : rumble_) s.reset();
        for (auto& p : band_) p.clear(); halves_.clear(); for (auto& o : over_) o.reset(); nook_.clear(); nook_.settle(); quick_[0] = quick_[1] = 0.31; for (int k = 0; k < 2; ++k) { turn_[k] = 0.1 + 0.37 * k; pace_[k] = -1.0; } fresh_ = true;
    }

    void step (bool now) noexcept
    {
        if (! now)
        {
            if (((int) value_[programP] != program_ || (int) value_[typeP] != type_) && goal_ > 0.0) goal_ = 0.0;
            if (goal_ == 0.0 && pass_.now <= 0.0) { program_ = (int) value_[programP]; type_ = (int) value_[typeP]; wipe(); goal_ = 1.0; }
        }
        pass_.now = now ? goal_ : std::clamp (pass_.now + (goal_ > 0.5 ? 1.0 : -1.0) * kStep / (0.028 * fs_), 0.0, 1.0); share_.go (hill (pass_.now)); const bool jump = now || fresh_;
        depth_.go (part (depthP), jump); lofi_.go (part (lofiP), jump); tone_.go (part (toneP), jump); sym_.go (part (symP), jump); x_.go (part (xP), jump); env_.go (part (envP), jump); drive_.go (part (driveP), jump); space_.go (part (spaceP), jump); noise_.go (part (noiseP), jump); warble_.go (part (warbleP), jump); volume_.go (value_[volumeP], jump); age_.go (value_[ageP], jump);
        rise_ = 1.0 - std::exp (-1.0 / (0.004 * fs_)); fall_ = 1.0 - std::exp (-1.0 / (0.14 * fs_)); gain_.go (dsp::dbToGain (volume_.now));
        const double worn = lofi_.now, d = depth_.now, x = x_.now, open = env_.now * worn * (1.0 - std::exp (-7.0 * follow_));
        double hz = value_[rateP]; if (program_ == vibrato && type_ == 1) hz = (hz < 0.35 ? 33.0 + 1.0 / 3.0 : hz < 2.4 ? 45.0 : 78.0) / 60.0;
        current_.aim (hz, (int) value_[shapeP], program_ == rotary || (program_ == tremolo && type_ == 2) ? 0.5 : sym_.now, warble_.now * worn); current_.step();
        // Tone: a corner over what the program makes. On Filter it is where the filter stands, on both the playing may lift it.
        const double t = program_ == filter ? 1.0 : std::min (1.0, tone_.now + 0.9 * open); tones_.go (1.0 - std::exp (-2.0 * kPi * std::min (420.0 * std::pow (46.0, t), 0.45 * fs_) / fs_));
        switch (program_)
        {
            case chorus:
            {
                const double base = 0.0032 + 0.0105 * x, swing = d * (0.0011 + 0.0078 * x), most = std::exp2 ((3.0 + 62.0 * x * x) / 1200.0) - 1.0;
                const int n = type_ == 0 ? 1 : type_ == 1 ? 2 : 3;
                if (type_ == 1) { second_.aim (1.37 * hz, (int) value_[shapeP], sym_.now, warble_.now * worn); second_.step(); }
                for (int c = 0; c < 2; ++c) for (int k = 0; k < n; ++k)
                {
                    const double v = type_ == 1 && k == 1 ? second_.at (c == 0 ? 0.0 : 0.21, c) : current_.at (type_ == 2 ? k / 3.0 : c == 0 ? 0.0 : 0.21, type_ == 2 ? k : c), at = fs_ * (base * (type_ == 2 ? 1.0 + 0.29 * k : k == 1 ? 0.73 : 1.0) + swing * (k == 1 && type_ == 1 ? 0.62 : 1.0) * (0.5 + 0.5 * v));
                    if (jump) head_[c][k].snap (at); else head_[c][k].go (at, most, fs_);
                }
                break;
            }
            case phaser:
            {
                const auto place = [&] (double hz2) { return 2.0 * kPi * std::clamp (hz2, 18.0, 0.42 * fs_) / fs_; };
                if (type_ < 2)
                {
                    // Two pairs do not run side by side: the upper one follows a ninth of a turn later and less far, so they draw together and part.
                    const double wide = 2.5 * std::exp2 (-3.4 * x), v = current_.at (0.0, 0), w = type_ == 0 ? 0.0 : current_.at (-0.11, 1), a = type_ == 0 ? 590.0 * std::exp2 (2.0 * d * v) : 330.0 * std::exp2 (1.95 * d * v), b = 1180.0 * std::exp2 (1.35 * d * w);
                    const double f[2] { place (a), place (b) }; for (int k = 0; k < 2; ++k) { spot_[k].go (f[k]); girth_[k].go (std::min (2.8, wide * f[k])); } lean_.go (0.5 * wide); beside_.go ((type_ == 0 ? 2.3 : 1.8) * std::max (0.0, 1.0 - 0.9 * wide)); calm_.go (1.0 / (1.0 + (type_ == 0 ? 0.95 : 0.90) * x));
                }
                else
                {
                    // Four single turns where the capacitors of the Univibe put them. The wave reaches them one after the other and lies low for most of its way.
                    constexpr double spot[4] { 262.0, 18.0, 8400.0, 840.0 }; for (int k = 0; k < 4; ++k) { const double v = current_.at (-0.035 * k, k), throb = v + 0.38 * (v * v - 1.0), g = std::tan (0.5 * place (spot[k] * std::exp2 (0.35 + 2.2 * d * throb))); knee_[k].go ((g - 1.0) / (g + 1.0)); }
                    joint_.go (0.80 * x);
                }
                break;
            }
            case tremolo:
                for (int c = 0; c < 2; ++c)
                {
                    const double off = c == 0 ? 0.0 : 0.5 * x;
                    if (type_ == 2) { const auto* p = kPatterns[(int) value_[shapeP]][std::clamp ((int) std::lround (4.0 * sym_.now), 0, 4)]; const double u = 16.0 * turned (0.25 * count_ + 0.75 * off); const double want = 1.0 - d * (1.0 - (p[(int) u & 15] - '0') / 9.0); beat_[c] = jump ? want : beat_[c] + (1.0 - std::exp (-kStep / (0.0021 * fs_))) * (want - beat_[c]); up_[c].go (beat_[c]); }
                    else { const double v = 0.5 + 0.5 * current_.at (off, c); up_[c].go (type_ == 0 ? 1.0 - d * (1.0 - std::pow (v, 1.35)) : 1.0 - d * (1.0 - v)); down_[c].go (1.0 - d * v); }
                }
                count_ += hz * (1.0 + 0.6 * warble_.now * worn * current_.wander (0)) * kStep / fs_; count_ -= 4.0 * std::floor (0.25 * count_); break;
            case vibrato:
                for (int c = 0; c < 2; ++c)
                {
                    const double off = type_ == 2 || c == 0 ? 0.0 : 0.5 * x; double at;
                    if (type_ == 0) at = 0.0062 + std::min (0.0050, 0.0070 * d / std::max (0.6, hz)) * current_.at (off, c);
                    else if (type_ == 1) { needle_[c].step (turned (current_.phase() + off), current_.at (off, c, true), d, fs_, jump); if (c == 0) grooves(); continue; }
                    else { if (c == 0) for (int k = 0; k < 2; ++k) { quick_[k] += (k == 0 ? 8.7 : 23.0) * (1.0 + 0.07 * current_.wander (k)) * kStep / fs_; quick_[k] -= std::floor (quick_[k]); }
                           at = 0.0100 + std::min (0.0062, 0.0062 * d / std::max (0.8, hz)) * current_.at (0.0, c, true) + x * (0.000085 * std::sin (2.0 * kPi * quick_[0]) + 0.000022 * std::sin (2.0 * kPi * quick_[1]) + 0.00006 * current_.wander (2)); }
                    if (jump) head_[c][0].line.snap (fs_ * at); else head_[c][0].line.go (fs_ * at);
                }
                break;
            case rotary: turnRotors (hz, d, x, jump); break;
            default:
            {
                const double v = current_.at (0.0, 0), f = 75.0 * std::pow (95.0, tone_.now) * std::exp2 (2.1 * d * v + 4.2 * open); knee_[0].go (std::tan (kPi * std::clamp (f, 25.0, std::min (17000.0, 0.42 * fs_)) / fs_)); back_.go (1.0 / (0.62 + 8.5 * x * x)); break;
            }
        }
        // Age: five pairs of corners, further and further back; Lo-Fi says how far of the way.
        constexpr double low[5] { 8.0, 55.0, 130.0, 270.0, 520.0 }, high[5] { 30000.0, 9500.0, 6000.0, 4100.0, 2700.0 }; const int k = std::min (3, (int) age_.now); const double part = age_.now - k, lo = low[k] * std::pow (low[k + 1] / low[k], part), hi = high[k] * std::pow (high[k + 1] / high[k], part);
        old_.go (age_.now > 0.001 ? std::min (1.0, 4.0 * worn) * std::min (1.0, age_.now) : 0.0); under_.go (std::tan (kPi * 8.0 * std::pow (lo / 8.0, worn) / fs_)); over2_.go (std::tan (kPi * std::min (0.42 * fs_, 24000.0 * std::pow (hi / 24000.0, worn)) / fs_)); horn_.go (0.10 * std::max (0.0, age_.now - 1.0) * worn);
        crunch_.go (drive_.now * worn); room_.go (space_.now * worn); hiss_.go (noise_.now * noise_.now * worn); nook_.aim (program_ == rotary ? 0.20 + 0.45 * space_.now : 0.35 + 2.6 * space_.now * space_.now, program_ == rotary ? 0.40 + 0.35 * sym_.now : 1.0); fresh_ = false;
    }

    static double tidy (double& state, double x, double k) noexcept { state = kept (state + k * (x - state)); return state; }

    void voices (const double* x, double* y, double f) noexcept
    {
        const double k = tones_.at (f);
        for (int c = 0; c < 2; ++c)
        {
            line_[c][0].push (x[c]); const double one = tidy (top_[c], line_[c][0].read (head_[c][0].line.at (f)), k);
            if (type_ == 0) y[c] = 0.74 * x[c] + 0.74 * one;
            else if (type_ == 1) { const double first = 0.72 * x[c] + 0.72 * one; line_[c][1].push (first); y[c] = 0.72 * first + 0.72 * tidy (top_[2 + c], line_[c][1].read (head_[c][1].line.at (f)), k); }
            else { const double a = c == 0 ? one : tidy (top_[2 + c], line_[c][0].read (head_[c][2].line.at (f)), k), m = tidy (cap_[c], line_[c][0].read (head_[c][1].line.at (f)), k); y[c] = 0.66 * x[c] + 0.62 * a - 0.50 * m; }
        }
    }
    void stages (const double* x, double* y, double f) noexcept
    {
        const double k = tones_.at (f);
        if (type_ < 2)
        {
            if ((at_ & 3) == 0) for (int p = 0; p <= type_; ++p) turning_[p].set (spot_[p].at (f), girth_[p].at (f));      // a rotation may be moved in steps: it stays one
            // Far from the hollow what goes round inside would tilt the sound: half of that is taken off again.
            const double aside = beside_.at (f), calm = calm_.at (f), lean = lean_.at (f) * (type_ + 1); for (int c = 0; c < 2; ++c) { double beside = 0.0, v = pair_[c][0].run (x[c], turning_[0], beside); if (type_ == 1) v = pair_[c][1].run (v, turning_[1], beside); y[c] = 0.72 * calm * (x[c] + tidy (top_[c], v + aside * (2.0 * beside - lean * (x[c] + v)), k)); }
        }
        else
        {
            double t[4], u[4]; for (int s = 0; s < 4; ++s) { t[s] = knee_[s].at (f); u[s] = std::sqrt (std::max (0.0, 1.0 - t[s] * t[s])); }
            // X: the four are put inside one more rotation. That gives nothing back that would be louder; it lets the phase linger and then hurry.
            const double j = joint_.at (f), h = std::sqrt (1.0 - j * j); for (int c = 0; c < 2; ++c) { double v = h * x[c] - j * back1_[c]; const double out = j * x[c] + h * back1_[c]; for (int s = 0; s < 4; ++s) v = single_[c][s].run (v, t[s], u[s]); back1_[c] = kept (v); y[c] = 0.74 * (x[c] + tidy (top_[c], out, k)); }
        }
    }
    void loudness (const double* x, double* y, double f) noexcept
    {
        const double k = tones_.at (f);
        for (int c = 0; c < 2; ++c) { double v = x[c] * up_[c].at (f); if (type_ == 1) { const double low = split_[c].low (x[c]); v = 1.12 * (low * down_[c].at (f) + (x[c] - low) * up_[c].at (f)); } y[c] = tidy (top_[c], v, k); }
    }
    void motors (const double* x, double* y, double f) noexcept
    {
        const double k = tones_.at (f); if (type_ == 1) { for (int c = 0; c < 2; ++c) { line_[c][0].push (x[c]); y[c] = needle_[c].tilt.at (f) * tidy (top_[c], line_[c][0].read (needle_[c].line.at (f)), k); } return; }
        for (int c = 0; c < 2; ++c) { line_[c][0].push (x[c]); y[c] = tidy (top_[c], line_[c][0].read (std::max (3.0, head_[c][0].line.at (f))), k); }
    }
    void corners (const double* x, double* y, double f) noexcept
    {
        const double g = knee_[0].at (f), k = back_.at (f), even = std::sqrt (std::min (1.0, k)); for (int c = 0; c < 2; ++c) { double low, band, high; pole_[c].run (x[c], g, k, low, band, high); y[c] = type_ == 0 ? even * low : type_ == 1 ? 1.2 * even * high : 1.7 * band * std::sqrt (k); }
    }

    // The cabinet has five openings above, for the horn, and three below, for the drum. They stand still; what turns is where the sound is thrown. An opening
    // gets the more the straighter the beam looks at it, and gets it a little sooner when the mouth is near: so the pitch moves differently in every one of them.
    // From each opening it is a fixed way to either microphone, which Sym takes from close by into the room.
    static constexpr int kAbove = 5, kSlats = 8;
    static constexpr double kLooks[kSlats] { 0.0, 1.08, -1.08, 2.25, -2.25, 0.0, 1.75, -1.75 }, kDull[kSlats] { 1.0, 0.86, 0.80, 0.55, 0.60, 0.20, 0.18, 0.18 }, kOpen[kSlats] { 1.0, 0.62, 0.62, 0.22, 0.22, 1.0, 0.75, 0.75 };      // where they are, how bright, how large
    void turnRotors (double hz, double width, double cab, bool jump) noexcept
    {
        const int spin = (int) value_[spinP]; const double shaky = 1.0 + 0.45 * warble_.now * lofi_.now * current_.wander (0), tune = std::pow (2.0, std::clamp (std::log2 (hz / 0.8) * 0.28, -0.75, 0.75)), want[2] { spin == 2 ? 0.0 : (spin == 1 ? 6.7 : 0.82) * tune, spin == 2 ? 0.0 : (spin == 1 ? 5.7 : 0.67) * tune };
        for (int k = 0; k < 2; ++k)
        {
            // The motor works against the air, which grows with the square of the speed; switched off, the air and a little rubbing stop the rotor.
            const double inert = k == 0 ? 0.75 : 1.9; double& w = pace_[k]; if (jump || w < 0.0) w = want[k]; else { w += kStep / fs_ * ((want[k] * want[k] - w * w) / (inert * 6.0) + (w < want[k] ? 0.5 * want[k] / inert : -(0.9 * w + 0.4) / inert)); if ((want[k] - w) * (want[k] - last_[k]) < 0.0 || std::abs (want[k] - w) < 0.004) w = want[k]; w = std::max (0.0, w); } last_[k] = w;
            if ((k == 0 && type_ != 2) || (k == 1 && type_ != 1)) { turn_[k] += (k == 0 ? 1.0 : -1.0) * shaky * w * kStep / fs_; turn_[k] -= std::floor (turn_[k]); }
        }
        const double far = 0.30 + 1.30 * sym_.now * sym_.now, reach = 0.07 + 0.20 * width, narrow = 1.0 + 1.6 * width; cab_.go (cab);
        for (int j = 0; j < kSlats; ++j)
        {
            auto& o = slat_[(size_t) j]; const bool above = j < kAbove; const double a = 2.0 * kPi * (above ? turn_[0] : turn_[1]) - kLooks[j], look = std::cos (a), face = 0.5 + 0.5 * look, r = above ? reach : 0.14;
            // In front of the mouth the treble is a narrow beam and the middle a wide one; behind the horn there is only what goes round it.
            const double mid = above ? 0.20 + 0.80 * std::pow (face, narrow) : 0.42 + 0.58 * face, high = above ? 0.05 + 1.05 * std::pow (face, 2.6 * narrow) : 0.0, d = fs_ * (0.0010 + r * (1.0 - look) / 343.0);
            if (jump) { o.way.snap (d); o.mid.snap (mid); o.high.snap (high); } else { o.way.go (d); o.mid.go (mid); o.high.go (high); }
            for (int c = 0; c < 2; ++c)
            {
                const double ear = (c == 0 ? -1.0 : 1.0) * 0.95, box = 0.27, way = std::sqrt (box * box + (far + box) * (far + box) - 2.0 * box * (far + box) * std::cos (kLooks[j] - ear)), sees = 0.28 + 0.72 * (0.5 + 0.5 * std::cos (kLooks[j] - ear)), g = sees * (far + 0.12) / (way + 0.12) * (above ? 0.92 : 0.74) * kOpen[j], e = std::min (fs_ * way / 343.0, (double) o.past.size() - 4.0);
                if (jump) { o.to[c].snap (g); o.late[c].snap (e); } else { o.to[c].go (g); o.late[c].go (e); }
            }
        }
    }
    void cabinet (const double* x, double* y, double f) noexcept
    {
        // One amplifier for both sides, as there is one cabinet; what is only on one side of a stereo sound stays a little on it.
        const double mid = 0.5 * (x[0] + x[1]), k = tones_.at (f), box = cab_.at (f); double low, band, high; halves_.run (mid, cross_, 2.0, low, band, high); const double body = tidy (treble_, -high, beam_); line_[0][0].push (body); line_[1][0].push (-high - body); line_[0][1].push (low);
        const size_t mask = slat_[0].past.size() - 1; double v[2] {};
        for (int j = 0; j < kSlats; ++j)
        {
            auto& o = slat_[(size_t) j]; const double at = o.way.at (f); double s = j < kAbove ? o.mid.at (f) * line_[0][0].read (at) + o.high.at (f) * line_[1][0].read (at) : o.mid.at (f) * line_[0][1].read (at); s = tidy (o.dull, s, kDull[j] * soft_); o.past[out_] = (float) s;
            for (int c = 0; c < 2; ++c) { const double e = o.late[c].at (f); const auto whole = (size_t) e; const double part = e - (double) whole, p = o.past[(out_ - whole) & mask], q = o.past[(out_ - whole - 1) & mask]; v[c] += o.to[c].at (f) * (p + part * (q - p)); }
        }
        out_ = (out_ + 1) & mask;
        for (int c = 0; c < 2; ++c)
        {
            // The box: a hollow wooden body, a louder middle, no bottom and no top.
            double l1, b1, h1, l2, b2, h2; box_[c].run (v[c], hollow_, 0.55, l1, b1, h1); box_[2 + c].run (v[c], honk_, 0.50, l2, b2, h2); double wood = v[c] + 0.62 * b1 + 0.55 * b2; wood -= rumble_[c].low (wood); double l3, b3, h3; box_[4 + c].run (wood, shut_, 1.1, l3, b3, h3); const double s = v[c] + box * (0.92 * l3 - v[c]); y[c] = tidy (top_[c], s, k) + 0.12 * (x[c] - mid);
        }
    }

    void worn (double* y, double f) noexcept
    {
        const double crunch = crunch_.at (f), hiss = hiss_.at (f), old = old_.at (f), room = room_.at (f);
        if (crunch > 1.0e-4) { const double g = 1.0 + 26.0 * crunch * crunch, mix = std::min (1.0, 5.0 * crunch); for (int c = 0; c < 2; ++c) { double v = over_[c].process (y[c], [g] (double u) noexcept { const double a = g * u + 0.10, b = a > 0.0 ? a / (1.0 + a / 0.55) : a / (1.0 - a / 0.42 + 0.5 * a * a); return b; }); v = rest_[c].high (v) * 1.5 / std::pow (g, 0.62); y[c] += mix * (v - y[c]); } }
        if (hiss > 1.0e-6) for (int c = 0; c < 2; ++c) y[c] += hiss * dust (c);
        if (old > 1.0e-4) { const double u = under_.at (f), o = over2_.at (f), h = horn_.at (f); for (int c = 0; c < 2; ++c) { double l, b, t; band_[c].run (y[c], u, 1.3, l, b, t); band_[2 + c].run (t, o, 1.25, l, b, t); y[c] += old * (l + 1.5 * h * b - y[c]); } }
        if (room > 1.0e-5) { double l, r; nook_.run (y[0], y[1], l, r); y[0] += 0.62 * room * l; y[1] += 0.62 * room * r; }
    }
    // What is heard of the machine itself: a record has clicks, one of them once a turn, and a rumble; a tape has hiss; the rest an old chip's grain.
    double dust (int c) noexcept
    {
        const double n = luck_.next();
        if (program_ == vibrato && type_ == 1)
        {
            if (c == 0 && std::abs (luck_.next()) < (1.5 + 2.5 * age_.now) / fs_) { const double s = 0.5 * luck_.next(); pop_[0] += s; pop_[1] += s * (0.6 + 0.4 * luck_.next()); }
            pop_[c] *= -0.72; return 0.30 * pop_[c] + 0.010 * n + 0.14 * tidy (grain_[c], n, 0.0045);
        }
        if (program_ == vibrato && type_ == 2) return 0.050 * (n - tidy (grain_[c], n, 0.20));
        if (program_ == tremolo || program_ == rotary) return 0.028 * n + 0.012 * std::sin (2.0 * kPi * (hum_ = turned (hum_ + 30.0 / fs_)) * 2.0);
        return 0.034 * tidy (grain_[c], n, 0.42);
    }
    // Once a step: has the needle come over a scratch? The older the record the more of them there are at a time.
    void grooves() noexcept
    {
        const double p = current_.phase(), was = std::exchange (before_, p); const int many = 2 + (int) age_.now;
        for (int k = 0; k < many; ++k)
        {
            auto& s = scratch_[k]; if (s.turns >= s.lasts || s.size == 0.0) { s.at = 0.5 + 0.5 * luck_.next(); s.creeps = 0.006 * luck_.next(); s.size = 0.35 + 0.6 * std::abs (luck_.next()); s.lasts = 5 + (int) (9.0 * std::abs (luck_.next())); s.turns = 0; continue; }
            const bool over = was <= p ? s.at > was && s.at <= p : s.at > was || s.at <= p; if (! over) continue;
            const double v = s.size * std::sin (kPi * (s.turns + 0.5) / s.lasts); pop_[0] += v; pop_[1] += (k & 1) != 0 ? 0.55 * v : 1.1 * v; s.at = turned (s.at + s.creeps); ++s.turns;
        }
    }
    // The needle sticks: the last turn of the oscillator over and over, as long as the switch is held. A speaker does not do that.
    void again (double* y) noexcept
    {
        const bool on = value_[skipP] >= 0.5f && program_ != rotary; const auto n = (int) past_[0].size();
        if (on && skip_ < 0) { length_ = (int) std::clamp (fs_ / std::max (0.05, (double) value_[rateP]), 0.045 * fs_, 0.75 * fs_); start_ = (int) past_at_ - length_; skip_ = 0; } if (! on && skipping_ <= 0.0) { skip_ = -1; return; }
        // Towards its end the turn goes over into what stood in front of its beginning, so that the end meets the beginning.
        skipping_ = std::clamp (skipping_ + (on ? 1.0 : -1.0) / (0.004 * fs_), 0.0, 1.0); const int seam = (int) (0.006 * fs_), k = skip_; const double u = k >= length_ - seam ? hill ((double) (k - length_ + seam) / seam) : 0.0;
        for (int c = 0; c < 2; ++c) { double v = held (c, start_ + k, n); if (u > 0.0) v += u * (held (c, start_ + k - length_, n) - v); y[c] += hill (skipping_) * (v - y[c]); }
        if (++skip_ >= length_) skip_ = 0;
    }
    double held (int c, int at, int n) const noexcept { return past_[c][(size_t) ((at % n + n) % n)]; }

    struct Slat { Line way, mid, high, to[2], late[2]; double dull = 0.0; std::vector<float> past; };
    double fs_ = 48000.0; float value_[kParams] {}; Current current_, second_; dsp::DelayLine line_[2][2]; Head head_[2][3]; Pair pair_[2][2]; Turning turning_[2]; Single single_[2][4]; Needle needle_[2]; Scratch scratch_[6]; Pole2 pole_[2], box_[6], band_[4], halves_; Nook nook_; dsp::Oversampler over_[2]; dsp::OnePole split_[2], rest_[2], rumble_[2]; dsp::Noise luck_; std::array<Slat, kSlats> slat_;
    Dial depth_, lofi_, tone_, sym_, x_, env_, drive_, space_, noise_, warble_, volume_, age_, pass_; Line share_, gain_, tones_, knee_[4], back_, spot_[2], girth_[2], beside_, calm_, lean_, joint_, up_[2], down_[2], old_, under_, over2_, horn_, crunch_, room_, hiss_, cab_;
    double goal_ = 1.0, follow_ = 0.0, rise_ = 0.1, fall_ = 0.01, top_[4] {}, cap_[4] {}, beat_[2] {}, quick_[2] {}, turn_[2] {}, pace_[2] {}, back1_[2] {}, last_[2] {}, treble_ = 0.0, beam_ = 0.2, soft_ = 0.5, cross_ = 0.05, count_ = 0.0, hollow_ = 0.01, honk_ = 0.05, shut_ = 0.3, pop_[2] {}, before_ = 0.0, grain_[2] {}, hum_ = 0.0, skipping_ = 0.0;
    std::vector<float> past_[2]; size_t past_at_ = 0, out_ = 0; int program_ = 0, type_ = 0, at_ = 0, skip_ = -1, start_ = 0, length_ = 1; bool fresh_ = true;
};
} // namespace

void addSixCurrents (Registry& r)
{
    EffectInfo i; i.id = "modulation.six-currents"; i.name = "Six Currents"; i.category = "Modulation"; i.reference = "Walrus Audio Mako M1 High-Fidelity Modulation"; i.method = Method::behavioural;
    i.note = "After the maker's manual: the six programs with their three types, what X, Tone, Sym and Shape do in each, the six Lo-Fi amounts under one dial, the three speeds of the record on Rate, the skipping needle and the output from 0 to +4 dB. "
             "How the programs are made is not published: ranges, corners, the fifteen patterns, the order of the Lo-Fi parts and how far Lag lets a voice go out of tune are ours, and so are the phaser made of rotations, the arm of the record and the slats of the cabinet. Division belongs to Rate, which can follow the tempo of the app; presets are the app's own.";
    const auto dial = [] (const char* id, const char* name, float def) { return ParamSpec { id, name, Unit::none, 0.0f, 10.0f, def }; }; const auto pick = [] (const char* id, const char* name, std::vector<std::string> list, int def) { const auto last = (float) list.size() - 1.0f; return ParamSpec { id, name, Unit::choice, 0.0f, last, (float) def, 1.0f, std::move (list) }; };
    i.params = { { "rate", "Rate", Unit::hertz, 0.05f, 12.0f, 0.8f, 0.255f, {}, true }, dial ("depth", "Depth", 5.0f), dial ("lofi", "Lo-Fi", 0.0f), pick ("shape", "Shape", { "Sine", "Triangle", "Square" }, 0), pick ("type", "Type", { "I", "II", "III" }, 0),
                 pick ("program", "Prog", { "Chorus", "Phaser", "Tremolo", "Vibrato", "Rotary", "Filter" }, chorus), dial ("tone", "Tone", 7.0f), dial ("sym", "Sym", 5.0f), dial ("x", "X", 5.0f), dial ("env", "Env", 0.0f), dial ("drive", "Drive", 0.0f), dial ("space", "Space", 0.0f),
                 pick ("age", "Age", { "Modern", "Tape deck", "Cassette", "Old record", "AM radio" }, 0), dial ("noise", "Noise", 0.0f), dial ("warble", "Warble", 0.0f), pick ("spin", "Rotor (Rotary)", { "Slow", "Fast", "Brake" }, 0), { "skip", "Skip", Unit::onOff, 0.0f, 1.0f, 0.0f }, { "volume", "Output", Unit::decibel, 0.0f, 4.0f, 0.0f } };
    [[maybe_unused]] const bool added = r.add ({ i, [] { return std::make_unique<SixCurrents>(); } }); assert (added);
}
} // namespace mr::modulation
