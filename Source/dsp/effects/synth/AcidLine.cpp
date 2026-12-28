// A bass line with one voice: a saw and the square a transistor makes of it, a diode ladder whose four stages load each
// other, two envelopes, an accent that remembers the accents before it, and a player of sixteen steps.
//
// What is taken from published measurements and what is a guess is said at each number.
#include "Instrument.h"
#include "AcidSteps.h"
#include "../../blocks/FileSupport.h"
#include "../../core/Dsp.h"

#include <cstring>

namespace mr::synth
{
namespace
{
using dsp::kPi;

// ---- The filter -----------------------------------------------------------------------------------------------------

// First-order section (s + zero) / (s + pole), corners in rad/s, trapezoidal.
struct Coupling
{
    double c = 1.0, g = 0.0, low = 0.0, z = 0.0;
    void set (double pole, double zero, double rate) noexcept { g = std::tan (0.5 * pole / rate); c = 1.0 / (1.0 + g); low = zero / pole; }
    double gain() const noexcept               { return c + low * (1.0 - c); }
    double ahead (double x) const noexcept     { const double hp = (x - z) * c; return hp + low * (x - hp); }          // what it would give
    double run (double x) noexcept             { const double hp = (x - z) * c; z += 2.0 * g * hp; return hp + low * (x - hp); }
};

// Four pairs of transistors wired as diodes, fed from below by a differential pair. A stage passes current by the
// difference to its neighbour, so none is isolated from the next, unlike in a transistor ladder:
//
//   C1 v1' = I/2 (tanh u - tanh (v1 - v2))      C v2' = I/2 (tanh (v1 - v2) - tanh (v2 - v3))
//   C  v3' = I/2 (tanh (v2 - v3) - tanh (v3 - v4))      C v4' = I/2 (tanh (v3 - v4) - tanh v4)      volts in units of 2 Vt
//
// With C1 = C / 2, as in the original, small signals meet 1 / (s^4 + 2^(11/4) s^3 + 10 sqrt 2 s^2 + 2^(13/4) s + 1):
// Stinchcombe's published polynomial. It rings at sqrt 2 times I / (4 Vt C) and oscillates from a loop gain of 17.
// The way back passes five coupling capacitors, with his corners, inside the loop; all of it is solved together.
class DiodeLadder
{
public:
    void prepare (double rate) noexcept
    {
        back_[0].set (578.1, 0.0, rate); back_[1].set (97.5, 0.0, rate); back_[2].set (20.0, 0.0, rate); back_[3].set (7.41, 0.0, rate); back_[4].set (38.5, 46.5, rate);
        through_ = 1.0; for (const auto& s : back_) through_ *= s.gain();
        reset();
    }
    void reset() noexcept { for (auto& s : back_) s.z = 0.0; std::fill (std::begin (v_), std::end (v_), 0.0); std::fill (std::begin (f_), std::end (f_), 0.0); g_ = 0.0; }

    // The step for a resonance at `hertz`: tan at the ringing frequency, so it rings where it should at any rate.
    static double stepFor (double hertz, double rate) noexcept { return std::tan (kPi * hertz / rate) / std::sqrt (2.0); }

    double process (double x, double feedback, double g) noexcept
    {
        double held = 0.0; for (const auto& s : back_) held = s.ahead (held);
        const double k = feedback * through_, in = x - feedback * held;
        double h[4], v[4], t[5], d[5];
        for (int i = 0; i < 4; ++i) { h[i] = v_[i] + g_ * f_[i]; v[i] = v_[i] + std::clamp (2.0 * g_ * f_[i], -0.5, 0.5); }
        const double g1 = 2.0 * g; turns = 0;
        for (;;)
        {
            const double a[5] { in - k * v[3], v[0] - v[1], v[1] - v[2], v[2] - v[3], v[3] };
            for (int i = 0; i < 5; ++i) { t[i] = bend (a[i]); d[i] = 1.0 - t[i] * t[i]; }
            const double r1 = h[0] + g1 * (t[0] - t[1]) - v[0], r2 = h[1] + g * (t[1] - t[2]) - v[1], r3 = h[2] + g * (t[2] - t[3]) - v[2], r4 = h[3] + g * (t[3] - t[4]) - v[3];
            // Each step is written as a + b (next step) + c (last step), from the first stage to the last.
            const double p1 = 1.0 / (1.0 + g1 * d[1]), a1 = r1 * p1, b1 = g1 * d[1] * p1, c1 = -g1 * d[0] * k * p1;
            const double e1 = g * d[1], e2 = g * d[2], e3 = g * d[3], p2 = 1.0 / (1.0 + e1 + e2 - e1 * b1), a2 = (r2 + e1 * a1) * p2, b2 = e2 * p2, c2 = e1 * c1 * p2;
            const double p3 = 1.0 / (1.0 + e2 + e3 - e2 * b2), a3 = (r3 + e2 * a2) * p3, b3 = (e3 + e2 * c2) * p3;
            double s[4]; s[3] = (r4 + e3 * a3) / (1.0 + e3 + g * d[4] - e3 * b3); s[2] = a3 + b3 * s[3]; s[1] = a2 + b2 * s[2] + c2 * s[3]; s[0] = a1 + b1 * s[1] + c1 * s[3];
            double longest = 0.0; for (int i = 0; i < 4; ++i) { s[i] = std::clamp (s[i], -2.0, 2.0); v[i] += s[i]; longest = std::max (longest, std::abs (s[i])); }
            if (longest < 1.0e-5 || ++turns == 20)
            {   // the last step was tiny: carry the slopes along
                t[0] -= d[0] * k * s[3]; t[1] += d[1] * (s[0] - s[1]); t[2] += d[2] * (s[1] - s[2]); t[3] += d[3] * (s[2] - s[3]); t[4] += d[4] * s[3]; break;
            }
        }
        f_[0] = 2.0 * (t[0] - t[1]); for (int i = 1; i < 4; ++i) f_[i] = t[i] - t[i + 1];
        for (int i = 0; i < 4; ++i) v_[i] = v[i];
        g_ = g; double back = v[3]; for (auto& s : back_) back = s.run (back);
        return v[3];
    }
    int turns = 0;                                                           // of the solver, for the test

private:
    static double bend (double x) noexcept { return x > 19.0 ? 1.0 : x < -19.0 ? -1.0 : 1.0 - 2.0 / (std::exp (2.0 * x) + 1.0); }
    std::array<Coupling, 5> back_ {}; double through_ = 1.0, v_[4] {}, f_[4] {}, g_ = 0.0;
};

// ---- The oscillator -------------------------------------------------------------------------------------------------

// A rising saw. The square is that saw through one overdriven transistor: hard where the saw falls back, an S-shaped
// slope where it passes the threshold, softer in the low notes. Saw 5.5 V and square 4 V from top to bottom (x0xb0x
// building manual); the threshold sits so that the high part is 45 % (86 and 98 % of an even square were measured on
// two machines); the steepness is a guess.
class Oscillator
{
public:
    void reset() noexcept { phase_ = held_ = 0.0; late_[0] = late_[1] = 0.0; }
    // The fall is spread over four samples by the integral of a cubic B-spline, one sample late: what would fold back
    // is gone (sinc to the fourth), and the ladder meets no edge that its bend could tear between two samples.
    double next (double step, double square, double steep) noexcept
    {
        const double p = phase_; phase_ += step; double now = shape (p, square, steep) + late_[0], out = held_; late_[0] = late_[1]; late_[1] = 0.0;
        if (phase_ >= 1.0)
        {
            phase_ -= 1.0; const double after = phase_ / step, before = 1.0 - after, jump = shape (0.0, square, steep) - shape (1.0, square, steep);
            out += jump * outer (before); now += jump * inner (before); late_[0] -= jump * inner (after); late_[1] -= jump * outer (after);
        }
        held_ = now; return out;
    }
private:
    static double shape (double p, double square, double steep) noexcept
    {
        double y = square < 1.0 ? (1.0 - square) * (2.0 * p - 1.0) : 0.0;
        if (square > 0.0) y -= square * 0.73 * (std::tanh ((p - 0.45) * steep) + 0.1);       // 4 V of 5.5, and its middle
        return y;
    }
    static double inner (double d) noexcept { return 0.5 - d * (2.0 / 3.0 - d * d * (1.0 / 3.0 - 0.125 * d)); }     // d samples from the edge
    static double outer (double d) noexcept { const double e = 1.0 - d; return e * e * e * e / 24.0; }                // d + 1 samples
    double phase_ = 0.0, held_ = 0.0, late_[2] {};
};

// ---- The accent -----------------------------------------------------------------------------------------------------

// Whittle's description of the circuit: the main envelope, through the accent pot, a diode and 47 k, comes to one end
// of a second 100 k pot on the resonance knob; the other end has 1 uF to ground; the wiper goes through 100 k to the
// filter. Resonance down: a plain pulse. Resonance up: it comes late, and what is left in the capacitor when the next
// accent comes makes that one higher.
class AccentSweep
{
public:
    enum Mode { original, quick, slow, off };
    void reset() noexcept { stored_ = 0.0; }
    double charge() const noexcept { return stored_; }
    double run (double source, double resonance, int mode, double seconds) noexcept
    {
        const double in = std::max (0.0, source - 0.05);                     // the diode: 0.6 of about 12 V
        if (mode == quick)                                                   // our guess: the capacitor in series
        {
            const double w = std::max (0.0, in - stored_) * 100.0 / 147.0;
            stored_ += seconds * (w / 0.10 - stored_ / 0.30); return w * 1.15;
        }
        constexpr double load = 1.0e5; const double up = 47.0e3 + 1.0e5 * resonance, across = 1.0e5 * (1.0 - resonance) + 200.0;
        const double farads = mode == slow ? 4.7e-6 : 1.0e-6, idle = stored_ * load / (load + across);
        const double w = in > idle ? (in / up + stored_ / across) / (1.0 / up + 1.0 / across + 1.0 / load) : idle;
        stored_ += seconds * (w - stored_) / (across * farads); if (stored_ < 1.0e-9) stored_ = 0.0;
        return mode == slow ? 1.7 * w : w;
    }
private:
    double stored_ = 0.0;
};

// ---- The patterns ---------------------------------------------------------------------------------------------------

// Sixteen steps written for this instrument. Notes in semitones from the root; marks: . plain, a accent, s slides into
// the next step, b both, ~ the note before is held on, - rest.
struct Pattern { const char* name; signed char note[16]; const char* marks; };
constexpr std::array<Pattern, 16> kPatterns {{
    { "First Steps",     {  0,  0, 12,  0,   3,  0,  0, 10,   0,  0, 12,  0,   5,  3,  0, -2 }, "a.s.a-.sa.b.s.a." },
    { "Rubber Floor",    {  0,  0,  0, 12,   0,  0,  0, 12,   0,  0, 10,  0,   0,  7,  0, 10 }, "a-.s.-.ba-.s.s.a" },
    { "Siren Stairs",    {  0,  3,  6,  9,  12,  9,  6,  3,   0,  3,  6, 10,  15, 12,  6,  3 }, "bs.asss.bsa.bss." },
    { "Night Bus",       {  0,  0,  0,  0,   0,  0,  3,  0,  -2,  0,  0,  0,   0, -5, -2,  0 }, "a--.-.s.b~--.-sa" },
    { "Loose Screw",     {  0, 12,  1, 12,   0,  0, 13,  0,   0, 12,  1,  0,  12, 13, 12,  0 }, "asa..-b.s.a-bss." },
    { "Drip",            { 12,  0,  0,  0,  24,  0,  0, 12,   0,  0, 15,  0,   0, 12,  0,  0 }, "a---.--s.-a--.--" },
    { "Two Rooms",       {  0,  0,  7,  0,   0,  0, 10,  7,   5,  5, 12,  5,   5,  5, 15, 12 }, "..a..-bs..a..-bs" },
    { "Long Rope",       {  0,  0,  0,  0,   7,  7,  0, 10,  12, 12, 12, 12,   3,  3,  5,  5 }, "b~~~s~.sb~~~s~b~" },
    { "Octave Hop",      {  0, 12,  0, 12,   0, 12,  0, 12,   3, 15,  3, 15,  -2, 10, -2, 10 }, ".a.s.a.b.a.s.asb" },
    { "Flat Second",     {  0,  0,  1,  0,   0,  1,  0,  0,  12,  0,  1,  0,  13, 12,  1,  0 }, "a.s..b.-a.s.bss." },
    { "Dorian Walk",     {  0,  2,  3,  5,   7,  9, 10,  9,   7,  5,  3,  2,   0,  9, 10, 12 }, "a.s.a.s.b.s.a-sb" },
    { "Minor Argument",  {  0,  0,  3,  3,  -1, -1,  0,  0,   7,  7,  8,  8,   3,  2,  0, -1 }, "aas.aas.aas.bsba" },
    { "Broken Lift",     {  0,  0, -12, 0,   2,  0, -10, 0,   3,  0, -9,  0,   5,  0, -7, -5 }, "b.s-b.s-b.s-b.ss" },
    { "Off the Beat",    {  0,  0,  0,  0,   0,  0, 12,  0,   0,  0,  3,  0,   0, 10, 12,  0 }, "--a.--b.--a.-ss." },
    { "Hot Kettle",      { 12, 12, 15, 12,  12, 17, 12, 12,  19, 12, 15, 12,  12, 22, 24, 12 }, "aaba.bsaabaasbba" },
    { "Whole Tones",     {  0,  4,  8,  2,   6, 10, 12,  8,   4,  0, 10,  6,   2,  8, 14, 12 }, "a.s.b.s-a.s.b.sa" },
}};

// ---- The instrument -------------------------------------------------------------------------------------------------

struct Glide     // a knob on its way
{
    double v = 0.0, to = 0.0;
    void snap() noexcept { v = to; }
    double run (double part) noexcept { return v += (to - v) * part; }
};

AcidPattern asBrought (int p) { AcidPattern a; for (size_t i = 0; i < 16; ++i) { a.note[i] = kPatterns[(size_t) p].note[i]; a.mark[i] = kPatterns[(size_t) p].marks[i]; } return a; }

class AcidLine final : public Instrument, public OwnWork
{
public:
    // The sixteen patterns as they play: the instrument's, and over them what the player has written.
    using Patterns = std::array<AcidPattern, kAcidPatterns>;
    static Patterns brought() { Patterns all; for (int p = 0; p < kAcidPatterns; ++p) all[(size_t) p] = asBrought (p); return all; }
    bool loadData (const std::string& text, std::string& error) override
    {
        AcidEdits e; if (! fromText (text, e, error)) return false; auto next = std::make_unique<Patterns> (brought()); for (size_t p = 0; p < kAcidPatterns; ++p) if (e.changed[p]) (*next)[p] = e.pattern[p]; swap_.reclaim(); swap_.publish (std::move (next)); return true;
    }
    void collectGarbage() override { swap_.reclaim(); }

    enum Param { wave, tuning, cutoff, resonance, envmod, decay, accent, play, pattern, root, length, rate, swing, gate, hard, touch, slide,
                 overdrive, shift, hires, envreach, stretch, accdecay, accreach, sweep, attack, track, bass, volume, count };
    enum Play { keys, song, transposed };

    static std::vector<ParamSpec> params()
    {
        const auto pc = [] (const char* id, const char* name, float def, float lo = 0.0f, float hi = 100.0f) { return ParamSpec { id, name, Unit::percent, lo, hi, def, 1.0f, {}, false }; };
        const auto ms = [] (const char* id, const char* name, float lo, float hi, float def) { return ParamSpec { id, name, Unit::milliseconds, lo, hi, def, 0.4f, {}, false }; };
        const auto ch = [] (const char* id, const char* name, std::vector<std::string> all, float def) { const float top = (float) all.size() - 1.0f; return ParamSpec { id, name, Unit::choice, 0.0f, top, def, 1.0f, std::move (all), false }; };
        std::vector<std::string> names; for (const auto& p : kPatterns) names.emplace_back (p.name);
        std::vector<std::string> steps; for (int i = 1; i <= 16; ++i) steps.push_back (std::to_string (i));
        return {
            ch ("wave", "Waveform", { "Saw", "Square" }, 0),
            { "tuning", "Tuning", Unit::semitones, -12.0f, 12.0f, 0.0f, 1.0f, {}, false },
            { "cutoff", "Cut Off Freq", Unit::hertz, 100.0f, 2500.0f, 400.0f, 0.387f, {}, false },
            pc ("resonance", "Resonance", 70.0f), pc ("envmod", "Env Mod", 50.0f), ms ("decay", "Decay", 200.0f, 2000.0f, 600.0f), pc ("accent", "Accent", 60.0f),
            ch ("play", "Play", { "Keys", "Pattern", "Pattern by Keys" }, 0), ch ("pattern", "Pattern", names, 0),
            ch ("root", "Pattern Root", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0), ch ("length", "Last Step", steps, 15),
            ch ("rate", "Step Length", { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3), pc ("swing", "Swing", 50.0f, 50.0f, 75.0f), pc ("gate", "Gate Length", 58.0f, 10.0f, 98.0f),
            pc ("hard", "Accent Above", 88.0f, 1.0f, 100.0f), pc ("touch", "Touch", 0.0f), ms ("slide", "Slide Time", 10.0f, 360.0f, 60.0f),
            { "overdrive", "Mod: Overdrive", Unit::decibel, -30.0f, 36.5f, 0.0f, 1.0f, {}, false },
            { "shift", "Mod: Cutoff Shift", Unit::semitones, -36.0f, 12.0f, 0.0f, 1.0f, {}, false },
            pc ("hires", "Mod: Resonance", 100.0f, 100.0f, 200.0f), pc ("envreach", "Mod: Env Reach", 100.0f, 0.0f, 300.0f), pc ("stretch", "Mod: Decay Stretch", 100.0f, 15.0f, 400.0f),
            ms ("accdecay", "Mod: Accent Decay", 30.0f, 3000.0f, 200.0f), pc ("accreach", "Mod: Accent Reach", 100.0f, 100.0f, 300.0f),
            ch ("sweep", "Mod: Accent Sweep", { "Original", "Quick", "Slow", "Off" }, 0), ms ("attack", "Mod: Attack", 0.3f, 30.0f, 3.0f), pc ("track", "Mod: Key Track", 0.0f),
            { "bass", "Mod: Full Bass", Unit::onOff, 0.0f, 1.0f, 0.0f, 1.0f, {}, false },
            { "volume", "Volume", Unit::decibel, -40.0f, 6.0f, 0.0f, 1.0f, {}, false },
        };
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; over_ = fs_ < 60000.0 ? 8 : fs_ < 120000.0 ? 4 : 2; high_ = fs_ * over_;
        ladder_.prepare (high_); edge_ = 1.0 - std::exp (-2.0 * kPi * 45000.0 / high_);      // no saw falls in no time: a guess of some microseconds
        into_[0].set (97.5, 0.0, high_); into_[1].set (38.5, 34.0, high_); into_[2].set (4.45, 0.0, high_);
        soft_ = part (0.008); quick_ = part (0.001); slow_ = keep (3.5 / 2.3); times(); reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        keys_.clear(); pedal_ = hanging_ = gate_ = rising_ = biting_ = accented_ = gliding_ = running_ = false; key_ = 36; mode_ = choice (play);
        note_ = aim_ = 36.0; veg_ = meg_ = source_ = lag_ = open_ = fall_ = own_ = 0.0; hold_ = 0; asleep_ = true; g_ = 0.001; last_ = 0; step_ = -1;
        ladder_.reset(); osc_.reset(); fallA_ = fallB_ = 0.0; sweep_.reset(); for (auto& s : into_) s.z = 0.0; for (auto& s : out_) s.z = 0.0; half_.reset(); quarter_.reset(); eighth_.reset();
        level_.to = 1.0; bend_.to = push_.to = wheel_ = pressure_ = breath_ = 0.0; for (Glide* k : { &square_, &tune_, &cut_, &res_, &env_, &drive_, &feed_, &follow_, &full_, &gain_, &acc_, &reach_, &level_, &bend_, &push_ }) k->snap();
    }
    void setParameter (int index, float value) noexcept override
    {
        if (index < 0 || index >= count || ! std::isfinite (value)) return;
        p_[(size_t) index] = value; const auto v = [this] (Param i) { return (double) p_[(size_t) i]; };
        switch (index)
        {
            case wave:      square_.to = v (wave) >= 0.5 ? 1.0 : 0.0; break;
            case tuning:    tune_.to = v (tuning); break;
            case cutoff: case shift: cut_.to = std::log2 (std::max (1.0, v (cutoff))) + v (shift) / 12.0; break;
            case resonance: case hires: res_.to = 0.01 * v (resonance); feed_.to = kFeedback * res_.to * 0.01 * v (hires); break;
            case envmod: case envreach: env_.to = 0.01 * v (envmod); reach_.to = 0.01 * v (envreach); break;
            case accent: case accreach: acc_.to = 1.0e-4 * v (accent) * v (accreach); break;
            case overdrive: drive_.to = v (overdrive) <= -29.9 ? 0.0 : dsp::dbToGain (v (overdrive)); break;
            case track:     follow_.to = 0.01 * v (track); break;
            case bass:      full_.to = v (bass) >= 0.5 ? 1.0 : 0.0; break;
            case volume:    gain_.to = dsp::dbToGain (v (volume)); break;
            default: break;
        }
        times();
    }
    void times() noexcept      // to the tenth part (decay) or to about 95 % (attack, slide), as time constants
    {
        const auto v = [this] (Param i) { return (double) p_[(size_t) i]; };
        falling_ = keep (0.001 * v (decay) * 0.01 * v (stretch) / 2.3); fallingHard_ = keep (0.001 * v (accdecay) / 2.3); rise_ = part (0.001 * v (attack) / 3.0); sliding_ = part (0.001 * v (slide) / 2.73);
    }
    double tailSeconds() const noexcept override { return 1.5; }

    int numReadouts() const noexcept override { return 4; }
    const char* readoutName (int i) const noexcept override { constexpr const char* n[] { "Note", "Filter Hz", "Accent charge", "Step" }; return i >= 0 && i < 4 ? n[i] : ""; }
    float readout (int i) const noexcept override { return i >= 0 && i < 4 ? shown_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

    int turns = 0;                                                           // most the solver ever took, for the test

private:
    static constexpr double kFeedback = 16.4;   // full resonance: just short of the 17 where it would sing by itself. The published 18.7 would, the machine does not.
    static constexpr double kSignal = 0.53;     // saw at the ladder, in units of 2 Vt: 5.5 V through about 1 : 100. A guess.
    static constexpr double kLevel = 4.6;                    // output per unit at the ladder

    double part (double seconds) const noexcept { return 1.0 - std::exp (-1.0 / (fs_ * std::max (1.0e-5, seconds))); }
    double keep (double seconds) const noexcept { return std::exp (-1.0 / (fs_ * std::max (1.0e-4, seconds))); }
    static double rails (double x) noexcept { const double a = std::abs (x); return a <= 1.0 ? x : std::copysign (1.0 + std::tanh (a - 1.0), x); }     // the supply ends somewhere: far above a plain note
    int choice (Param i) const noexcept { return (int) std::lround (p_[(size_t) i]); }
    bool held() const noexcept { return keys_.any() || hanging_; }

    // -- the voice: a gate that opens, a gate that stays and moves, a gate that shuts
    void strike (double note, bool hard_, double level) noexcept
    {
        note_ = aim_ = note; gliding_ = false; accented_ = hard_; gate_ = rising_ = biting_ = true; level_.to = level; if (asleep_) level_.snap(); asleep_ = false;
    }
    void move (double note, bool hard_) noexcept { aim_ = note; gliding_ = true; accented_ = hard_; }
    void letGo() noexcept { if (gate_) { gate_ = rising_ = false; hold_ = (int) (0.008 * fs_); fall_ = 0.0; } }

    void begin (const Block& b) noexcept override
    {
        if (swap_.waiting() && swap_.canRetire()) if (Patterns* next = swap_.take()) { steps_ = *next; swap_.retire (next); }
        beats_ = b.transport.bpm > 0.0 && std::isfinite (b.transport.bpm) ? b.transport.bpm / 60.0 / fs_ : 0.0; rolling_ = b.transport.playing && std::isfinite (b.transport.ppq); ppq_ = b.transport.ppq; done_ = 0;
        if (const int m = choice (play); m != mode_) { mode_ = m; letGo(); running_ = false; step_ = -1; }
    }
    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:
                if (e.value <= 0.0f) { up (e.note); break; }
                { const bool on = gate_ && held(), again = key_ == e.note && ! hanging_; keys_.on (e.note, e.value); key_ = e.note; hanging_ = false;
                  if (mode_ == keys) { const bool h = 100.0f * e.value >= p_[hard] - 0.01f; if (on && ! again) move (e.note, h); else strike (e.note, h, 1.0 - 0.01 * p_[touch] * (1.0 - std::min (1.0f, e.value))); } }
                break;
            case K::off: up (e.note); break;
            case K::sustain:
                pedal_ = e.value >= 0.5f;
                if (! pedal_ && hanging_) { hanging_ = false; leave(); }
                break;
            case K::allOff: keys_.clear(); hanging_ = false; if (mode_ == keys) letGo(); break;
            case K::bend: bend_.to = e.value; break;
            case K::modulation: wheel_ = e.value; push_.to = 2.0 * wheel_ + 1.5 * std::max (pressure_, breath_); break;
            case K::pressure: case K::keyPressure: pressure_ = e.value; push_.to = 2.0 * wheel_ + 1.5 * std::max (pressure_, breath_); break;
            case K::breath: breath_ = e.value; push_.to = 2.0 * wheel_ + 1.5 * std::max (pressure_, breath_); break;
            default: break;
        }
    }
    void up (int note) noexcept
    {
        const bool was = keys_.any(); keys_.off (note);
        if (note != key_ || ! was || hanging_) return;
        if (pedal_) hanging_ = true; else leave();
    }
    // The sounding key is gone: back to the one before it, by a slide, or silence.
    void leave() noexcept
    {
        if (keys_.any()) { key_ = keys_.last(); if (mode_ == keys) move (key_, false); }
        else if (mode_ == keys) letGo();
    }

    // -- the player
    void playSteps() noexcept
    {
        const bool wanted = held() || (mode_ == song && rolling_);
        if (! wanted || beats_ <= 0.0) { if (running_) { running_ = false; step_ = -1; letGo(); } return; }
        const bool onSong = rolling_; if (running_ && onSong != onSong_) running_ = false;
        const bool starts = ! running_; if (starts && ! onSong) own_ = 0.0;
        const double at = (onSong ? ppq_ + done_ * beats_ : own_) + 1.0e-7; if (! onSong) own_ += beats_;
        constexpr double kBeats[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        const double pair = 2.0 * kBeats[std::clamp (choice (rate), 0, 5)], turn = std::floor (at / pair), inside = at / pair - turn, split = std::clamp (0.01 * p_[swing], 0.5, 0.75);
        const bool second = inside >= split; const long long now = 2 * (long long) turn + (second ? 1 : 0); const double phase = second ? (inside - split) / (1.0 - split) : inside / split;
        if (starts)
        {   // by the song the pattern lies on the song's bars; by a key it begins with the key, on the nearest step
            running_ = true; onSong_ = onSong; const bool still = phase < std::min (0.5, 0.008 * p_[gate]); anchor_ = mode_ == song && onSong ? 0 : still ? now : now + 1; last_ = still ? now - 1 : now; step_ = -1;
        }
        const int size = std::clamp (choice (length) + 1, 1, 16); const auto& p = steps_[(size_t) std::clamp (choice (pattern), 0, (int) kPatterns.size() - 1)];
        if (now != last_)
        {
            const bool joined = step_ >= 0 && gate_ && now == last_ + 1 && slides_; last_ = now; step_ = (int) (((now - anchor_) % size + size) % size);
            const char m = p.mark[(size_t) step_]; const double note = p.note[(size_t) step_] + (mode_ == song && onSong ? 36 + choice (root) : key_); const bool hard_ = m == 'a' || m == 'b'; slides_ = m == 's' || m == 'b';
            if (m == '-') letGo();
            else if (m == '~') slides_ = false;
            else if (joined) move (note, hard_);
            else strike (note, hard_, 1.0);
        }
        if (step_ < 0) return;
        const char next = p.mark[(size_t) ((step_ + 1) % size)]; if (gate_ && ! slides_ && next != '~' && phase >= 0.01 * p_[gate]) letGo();
    }

    void render (float* left, float* right, int n) noexcept override
    {
        const double dt = 1.0 / fs_; const int sweepMode = choice (sweep);
        for (int i = 0; i < n; ++i, ++done_)
        {
            if (mode_ != keys) playSteps();
            perKey_.next (fs_);
            for (Glide* k : { &square_, &tune_, &cut_, &res_, &env_, &drive_, &feed_, &follow_, &full_, &gain_, &acc_, &reach_, &push_ }) k->run (soft_);
            bend_.run (soft_); level_.run (quick_); if (gliding_) { note_ += (aim_ - note_) * sliding_; if (std::abs (aim_ - note_) < 1.0e-4) { note_ = aim_; gliding_ = false; } }

            // Volume envelope: up in 3 ms, down over 3.5 s; at the end of the gate 8 ms as before, then 8 ms down to
            // nothing. Main envelope: straight up, down as the knob says, or in 200 ms on accents. Times: Whittle.
            if (rising_) { veg_ += (1.02 - veg_) * rise_; if (veg_ >= 1.0) { veg_ = 1.0; rising_ = false; } } else veg_ *= slow_;
            if (! gate_ && veg_ > 0.0) { if (hold_ > 0) --hold_; else { if (fall_ <= 0.0) fall_ = veg_ / (0.008 * fs_) + 1.0e-12; veg_ = std::max (0.0, veg_ - fall_); } }
            if (biting_) { meg_ += (1.05 - meg_) * (2.0 * quick_); if (meg_ >= 1.0) { meg_ = 1.0; biting_ = false; } } else meg_ *= accented_ ? fallingHard_ : falling_;

            const double wanted = accented_ && sweepMode != AccentSweep::off ? acc_.v * meg_ : 0.0; source_ += (wanted - source_) * quick_;
            const double wow = sweep_.run (source_, res_.v, sweepMode, dt); lag_ += (source_ - lag_) * 0.65 * quick_;      // 47 k into 33 nF: 1.55 ms
            const double cv = veg_ * level_.v + 1.3 * lag_ + 0.8 * wow; open_ += (cv - open_) * std::min (1.0, 2.5 * quick_);
            if (asleep_ || (! gate_ && open_ < 2.0e-6)) { asleep_ = true; open_ = 0.0; continue; }

            // Where it rings, in octaves. The envelope never quite leaves (Whittle), and works around the knob: more of
            // it also lowers the rest. How many octaves is a guess, except that full resonance, half cutoff and least
            // envelope give 500 Hz (the check in the manual of DinSync's copy, said to be Roland's).
            const double least = 0.7, more = 3.6 * env_.v, semis = note_ + tune_.v + bend_.v + perKey_.bend (key_);
            const double octaves = cut_.v + reach_.v * ((least + more) * meg_ - least - 0.3 * more) + 3.0 * wow + push_.v + 2.5 * perKey_.bright (key_) + follow_.v * (note_ - 36.0) / 12.0;
            const double rings = std::clamp (std::exp2 (octaves), 8.0, 18000.0), g = DiodeLadder::stepFor (rings, high_), hz = std::min (hertz (semis), 0.45 * fs_), step = hz / high_;
            const double steep = 40.0 / (1.0 + 45.0 / hz), dg = (g - g_) / over_, x = kSignal * drive_.v;
            double y[8];
            for (int k = 0; k < over_; ++k)
            {
                g_ += dg; double s = x * osc_.next (step, square_.v, steep); s = fallA_ += (s - fallA_) * edge_; s = fallB_ += (s - fallB_) * edge_; for (auto& c : into_) s = c.run (s);
                y[k] = ladder_.process (s, feed_.v, g_); turns = std::max (turns, ladder_.turns);
            }
            if (over_ == 8) for (int k = 0; k < 4; ++k) y[k] = eighth_.down (y[2 * k], y[2 * k + 1]);
            if (over_ >= 4) for (int k = 0; k < 2; ++k) y[k] = quarter_.down (y[2 * k], y[2 * k + 1]);
            double v = half_.down (y[0], y[1]);
            // The capacitors after the filter; Full Bass moves them out of the way.
            const double less = 1.0 - 0.9 * full_.v; out_[0].set (578.1 * less, 109.9 * less + 468.2 * less * full_.v, fs_); out_[1].set (20.0 * less, 0.0, fs_); for (auto& c : out_) v = c.run (v);

            // Overdrive makes it louder until the ladder is full; taking back a part of it keeps the knob usable.
            const float o = (float) (gain_.v * rails (1.06 * kLevel * v * open_ * std::pow (1.0 + 0.35 * drive_.v, -0.75))); left[i] += o; right[i] += o;
            if ((done_ & 31) == 0) { shown_[0].store ((float) semis, std::memory_order_relaxed); shown_[1].store ((float) rings, std::memory_order_relaxed); shown_[2].store ((float) sweep_.charge(), std::memory_order_relaxed); shown_[3].store ((float) (step_ + 1), std::memory_order_relaxed); }
        }
    }
    double edge_ = 1.0, fallA_ = 0.0, fallB_ = 0.0, fs_ = 48000.0, high_ = 384000.0, soft_ = 1.0, quick_ = 1.0, falling_ = 0.0, fallingHard_ = 0.0, rise_ = 1.0, sliding_ = 1.0, slow_ = 0.99998; int over_ = 8;
    std::array<float, count> p_ {};
    Glide square_, tune_, cut_, res_, env_, drive_, feed_, follow_, full_, gain_, acc_, reach_, level_, bend_, push_; double wheel_ = 0.0, pressure_ = 0.0, breath_ = 0.0;
    Keys keys_; bool pedal_ = false, hanging_ = false, gate_ = false, rising_ = false, biting_ = false, accented_ = false, gliding_ = false, asleep_ = true; int key_ = 36, hold_ = 0;
    double note_ = 36.0, aim_ = 36.0, veg_ = 0.0, meg_ = 0.0, source_ = 0.0, lag_ = 0.0, open_ = 0.0, fall_ = 0.0, g_ = 0.001;
    int mode_ = 0, step_ = -1; bool running_ = false, onSong_ = false, rolling_ = false, slides_ = false; long long last_ = 0, anchor_ = 0; double beats_ = 0.0, ppq_ = 0.0, own_ = 0.0; int done_ = 0;
    Oscillator osc_; DiodeLadder ladder_; AccentSweep sweep_; std::array<Coupling, 3> into_ {}; std::array<Coupling, 2> out_ {}; dsp::HalfBand<12> half_ { 0.02 }; dsp::HalfBand<5> quarter_ { 0.13 }; dsp::HalfBand<4> eighth_ { 0.18 };
    std::array<std::atomic<float>, 4> shown_ {}; Patterns steps_ = brought(); file::Swap<Patterns> swap_;
};
} // namespace

AcidPattern acidPattern (int p) { return asBrought (std::clamp (p, 0, kAcidPatterns - 1)); }

void addAcidLine (mr::Registry& r)
{
    EffectInfo i; i.id = "synth.acid-line"; i.name = "Acid Line"; i.category = "Instrument"; i.reference = "Roland TB-303"; i.method = Method::behavioural; i.instrument = true;
    i.note = "A one-voice bass line after published analyses: diode ladder with its coupling capacitors in the loop, accents that add up, slides of constant time, sixteen patterns of our own. "
             "The depth of the envelope, the level into the filter and the edges of the square are guesses; what is named Mod was not on the original.";
    i.params = AcidLine::params(); r.add ({ std::move (i), [] { return std::make_unique<AcidLine>(); } });
}
} // namespace mr::synth
