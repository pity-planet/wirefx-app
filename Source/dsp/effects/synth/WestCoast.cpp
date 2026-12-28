// A complex oscillator, a folder, a gate with a slow light in it and a clock of its own: the instrument that is played
// from its timbre and not from a filter. Everything that is heard runs at four times the host rate (twice above 50 kHz).
//
// With cables of the player's (WestPatch.h) the same loop also sums what they carry; without them it is the wiring it comes with.
#include "Instrument.h"
#include "WestPatch.h"
#include "../../blocks/FileSupport.h"
#include "../../core/Dsp.h"

namespace mr::synth
{
namespace
{
// A sine from its place in the turn, any real number. The series is off by less than 1e-7.
inline double turn (double p) noexcept
{
    double q = p - std::floor (p + 0.5); if (q > 0.25) q = 0.5 - q; else if (q < -0.25) q = -0.5 - q;
    const double x = 6.283185307179586 * q, y = x * x;
    return x * (1.0 + y * (-1.0 / 6.0 + y * (1.0 / 120.0 + y * (-1.0 / 5040.0 + y * (1.0 / 362880.0 - y / 39916800.0)))));
}
inline double wrap (double p) noexcept { return p - std::floor (p); }

// What rounds a step at the start of the turn: two samples wide, whichever way the turn is going.
inline double step (double p, double w) noexcept
{
    if (w <= 1.0e-9) return 0.0;
    if (p < w) { const double t = p / w; return t + t - t * t - 1.0; }
    if (p > 1.0 - w) { const double t = (p - 1.0) / w; return t * t + t + t + 1.0; }
    return 0.0;
}
// Sawtooth, square, triangle, mixed: a switch between them is a short crossfade.
inline double shapes (const double* mix, double p, double w) noexcept
{
    double y = 0.0; w = std::min (std::abs (w), 0.4);
    if (mix[0] > 1.0e-4) y += mix[0] * (2.0 * p - 1.0 - step (p, w));
    if (mix[1] > 1.0e-4) y += mix[1] * ((p < 0.5 ? 1.0 : -1.0) + step (p, w) - step (p < 0.5 ? p + 0.5 : p - 0.5, w));
    if (mix[2] > 1.0e-4) y += mix[2] * (p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
    return y;
}

// Five cells beside a straight path. A cell passes nothing until the signal is past its threshold, and from there on
// turns the direction round. `order` says how far it turns: a little gives a rounded square with few harmonics,
// all the way gives full folds, where the strongest harmonics are high ones. The output is the mean of the curve
// between two samples (first-order antiderivative), which takes away most of what the corners would fold down.
class Folder
{
public:
    static constexpr int kCells = 5;
    static constexpr double kAt[kCells] { 1.0, 2.8, 4.9, 7.2, 9.6 };
    static void weights (double order, double* w) noexcept { const double turned = 0.14 + 0.86 * order; w[0] = -(1.0 + turned); for (int k = 1; k < kCells; ++k) w[k] = (k & 1 ? 2.0 : -2.0) * turned; }
    void reset() noexcept { was_ = 0.0; area_.fill (0.0); }
    double process (double u, const double* w) noexcept
    {
        const double mag = std::abs (u), d = u - was_; std::array<double, kCells> now; double y = 0.0;
        for (size_t k = 0; k < kCells; ++k) { const double over = std::max (mag - kAt[k], 0.0); now[k] = 0.5 * over * over; }
        if (std::abs (d) > 1.0e-5) { for (size_t k = 0; k < kCells; ++k) y += w[k] * (now[k] - area_[k]); y = y / d + 0.5 * (u + was_); }
        else { const double m = 0.5 * (u + was_), a = std::abs (m); for (size_t k = 0; k < kCells; ++k) y += w[k] * std::max (a - kAt[k], 0.0); y = m + (m < 0.0 ? -y : y); }
        area_ = now; was_ = u; return y;
    }
private:
    double was_ = 0.0; std::array<double, kCells> area_ {};
};

// The photocell of the gate, as a conductance. Lit, it follows within 2.5 ms. Dark, its resistance climbs with time to
// the power 0.814: the one law through both points of the VTL5C3's data sheet, 100 kilohm after 35 ms and 10 megohm
// after 10 s. So it falls fast from bright and lingers in the dim, and a new flash on a cell that is not dark yet
// starts from where it is.
class LightCell
{
public:
    static constexpr double kOpen = 1.0 / 15.0e3;                                           // siemens at full light
    void prepare (double fs) noexcept { dt_ = 1.0 / fs; rise_ = 1.0 - std::exp (-dt_ / 0.0025); }
    void reset() noexcept { g_ = 0.0; }
    double value() const noexcept { return g_; }
    double process (double light, double memory) noexcept
    {
        const double to = kOpen * light;
        if (to >= g_) g_ += rise_ * (to - g_);
        else if (g_ > 1.0e-10) g_ = std::max (to, g_ / (1.0 + dt_ * g_ * 2.326e6 * std::pow (g_ * 1.0e5, 0.2285) / memory));
        else g_ = to;
        return g_;
    }
private:
    double dt_ = 1.0 / 48000.0, rise_ = 0.01, g_ = 0.0;
};

// Two cells in a row, a capacitor from between them to the output, one from the end to ground, a follower behind: twelve
// decibels an octave. With the load switched in, less light is also less level. Solved with the trapezoidal rule, the
// cells may move every sample.
class LightGate
{
public:
    void prepare (double fs) noexcept { const double t = 0.5 / fs; a_ = t / 1.0e-9; b_ = t / 220.0e-12; load_ = kLoad * b_; }
    void reset() noexcept { s1_ = s2_ = 0.0; }
    // gate, pass, both: how much of each is heard
    double process (double x, double g, const double* mode) noexcept
    {
        double y = 0.0;
        if (mode[0] > 1.0e-4) y += mode[0] * kMakeUp * x * g / (g + 2.0 * kLoad);
        if (mode[1] + mode[2] > 1.0e-4)
        {
            const double loaded = mode[2] / (mode[1] + mode[2]), a = g * a_, b = g * b_, c = 1.0 / (1.0 + loaded * load_);
            const double d = (s1_ + a * (x - s2_ * c)) / (1.0 + 2.0 * a + a * b * c), v = (s2_ + b * d) * c;
            s1_ = 2.0 * d - s1_; s2_ = 2.0 * v - s2_; y += (mode[1] + mode[2] * kMakeUp) * v;
        }
        return y;
    }
private:
    static constexpr double kLoad = 1.0 / 47.0e3, kMakeUp = 1.5; double a_ = 0, b_ = 0, load_ = 0, s1_ = 0, s2_ = 0;
};

constexpr double kRatios[] { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 7.0 };   // over 12 turns all of them come round
double nearestRatio (double r) noexcept { double best = 1.0, off = 1.0e9; for (const double k : kRatios) if (const double d = std::abs (std::log (r / k)); d < off) { off = d; best = k; } return best; }

class WestCoast final : public Instrument, public OwnWork
{
public:
    enum Param { timbre, symmetry, order, wave, waveMix, tune, fine, modFreq, modTrack, modWave, modType, modIndex, envIndex, envTimbre, attack, sustain, decay, envMode,
                 gateMode, gateLevel, memory, strength, trigger, period, periodRandom, pitchRandom, pitchSteps, timbreRandom, touch, glide, voices, level, kCount };
    double tailSeconds() const noexcept override { return 12.0; }
    int numReadouts() const noexcept override { return 4; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Gate" : i == 1 ? "Step" : i == 2 ? "Envelope" : "Pulser"; }
    float readout (int i) const noexcept override { return i == 0 ? shown_.load (std::memory_order_relaxed) : showed_[(size_t) std::clamp (i - 1, 0, 2)].load (std::memory_order_relaxed); }      // 0..1, the light; 1..5; 0..1; 0..1

    bool loadData (const std::string& text, std::string& error) override { auto next = std::make_unique<west::Patch>(); if (! west::fromText (text, *next, error)) return false; swap_.reclaim(); swap_.publish (std::move (next)); return true; }
    void collectGarbage() override { swap_.reclaim(); }

    void prepare (double rate, int) override
    {
        fs_ = rate; over_ = rate < 50000.0 ? 4 : 2; for (auto& v : voice_) { v.cell.prepare (rate); v.gate.prepare (rate * over_); }
        near_ = 1.0 - std::exp (-1.0 / (0.006 * rate)); block_ = 6.283185307 * 7.0 / (rate * over_); reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        keys_.clear(); pedal_ = false; wheel_ = press_ = breath_ = bend_ = 0.0f; dice_ = dsp::Noise (0x51F0A7u); clock_ = 1.0; stretch_ = 1.0; stamp_ = 0; lastNote_ = 60.0; for (auto& v : voice_) v = fresh (v);
        d1_.reset(); d2_.reset(); fresh_ = true; shown_.store (0.0f, std::memory_order_relaxed); at_ = 0; stepped_ = started_ = false; heard_ = 0.0; for (auto& c : cords_) c.now = c.aim; for (size_t i = 0; i < plug_.size(); ++i) plug_[i] = plugTo_[i];
    }
    void setParameter (int i, float v) noexcept override
    {
        if (i < 0 || i >= kCount) return;
        if (i == voices && std::lround (v) != std::lround (p_[(size_t) i])) { keys_.clear(); for (auto& w : voice_) w.on = w.pedal = w.latch = false; }
        if (i == trigger && v < 1.5f) for (auto& w : voice_) w.latch = false;
        p_[(size_t) i] = v;
    }

protected:
    struct Voice
    {
        int key = -1; bool on = false, pedal = false, latch = false, live = false, kill = false; float hard = 0.8f, press = 0.0f; unsigned stamp = 0;
        double note = 60.0, to = 60.0, jump = 0.0, colour = 0.0, luck = 0.0;             // where the key is, and what the random voltages add; luck: the first of them as it was thrown
        double lastSine = 0.0, lastShape = 0.0, lastFold = 0.0, lastMod = 0.0, lastGate = 0.0;      // what the sound cables carry back
        int stage = 0; double e = 0.0, left = 0.0;                                       // 0 rest, 1 rise, 2 stay, 3 fall
        double base = 0.0, bent = 0.0, mod = 0.0, dc = 0.0, fade = 1.0, amp = 0.95, touch = 0.0, strike = 0.8;
        Folder folder; LightCell cell; LightGate gate;
        bool held() const noexcept { return on || pedal || latch; }
    };
    static Voice fresh (const Voice& old) noexcept { Voice v; v.cell = old.cell; v.gate = old.gate; v.cell.reset(); v.gate.reset(); v.folder.reset(); return v; }
    int chosen (int i) const noexcept { return (int) std::lround (p_[(size_t) i]); }
    double get (int i) const noexcept { return p_[(size_t) i]; }
    bool single() const noexcept { return chosen (voices) == 0; }

    KeyTouch perKey_;
    // Another patch: cables that are gone fade out, new ones fade in, and nothing else is touched.
    void begin (const Block&) noexcept override
    {
        if (! swap_.waiting() || ! swap_.canRetire()) return; west::Patch* next = swap_.take(); if (next == nullptr) return;
        for (auto& c : cords_) c.aim = 0.0;
        for (const auto& n : next->cables)
        {
            Cord* at = nullptr; for (auto& c : cords_) if (c.used && c.sound == n.sound && c.from == n.from && c.to == n.to) at = &c; if (at == nullptr) for (auto& c : cords_) if (! c.used) { at = &c; *at = { true, n.sound, n.from, n.to, 0.0, 0.0 }; break; }
            if (at != nullptr) at->aim = 0.1 * n.amount;
        }
        for (size_t i = 0; i < plug_.size(); ++i) plugTo_[i] = next->plugged[i] ? 1.0 : 0.0; steps_ = next->steps; at_ = std::min (at_, steps_.count - 1); patched_ = patched_ || ! next->plain(); swap_.retire (next);
        if (fresh_) { for (auto& c : cords_) c.now = c.aim; for (size_t i = 0; i < plug_.size(); ++i) plug_[i] = plugTo_[i]; }
    }

    void event (const NoteEvent& n) noexcept override
    {
        perKey_.event (n);
        using K = NoteEvent::Kind;
        switch (n.kind)
        {
            case K::on: { if (n.value <= 0.0f) { lift (n.note); break; } const bool first = ! anyHeld(); if (! anyOn()) for (auto& v : voice_) v.latch = false; press (n.note, n.value, first); break; }
            case K::off: lift (n.note); break;
            case K::bend: bend_ = n.value; break;
            case K::pressure: press_ = n.value; break;
            case K::keyPressure: for (auto& v : voice_) if (v.key == n.note) v.press = n.value; break;
            case K::modulation: wheel_ = n.value; break;
            case K::breath: breath_ = n.value; break;
            case K::sustain: pedal_ = n.value >= 0.5f; if (! pedal_) for (auto& v : voice_) v.pedal = false; break;
            case K::allOff: keys_.clear(); press_ = breath_ = 0.0f; for (auto& v : voice_) { v.on = v.pedal = v.latch = false; v.kill = true; if (v.stage != 0) v.stage = 3; } break;
            default: break;
        }
    }
    bool anyHeld() const noexcept { for (auto& v : voice_) if (v.held()) return true; return false; }
    bool anyOn() const noexcept { for (auto& v : voice_) if (v.on) return true; return false; }

    void press (int key, float hard, bool first) noexcept
    {
        Voice* v = &voice_[0];
        if (single()) keys_.on (key, hard);
        else
        {
            double best = 1.0e9; for (auto& w : voice_) { if (w.key == key && w.held()) { v = &w; break; } const double worth = ! w.live ? -1.0 : w.held() ? 10.0 + w.stamp * 1.0e-6 : w.cell.value() / LightCell::kOpen; if (worth < best) { best = worth; v = &w; } }
        }
        v->key = key; v->hard = hard; v->to = key; v->press = 0.0f; v->on = true; v->pedal = v->latch = v->kill = false; v->stamp = ++stamp_;
        if (! v->live) { const double phase = v->base; *v = fresh (*v); v->base = phase; v->key = key; v->hard = hard; v->to = key; v->on = v->live = true; v->stamp = stamp_; v->note = get (glide) > 0.5 ? lastNote_ : (double) key; v->strike = hard; v->touch = std::max (press_, breath_); }
        lastNote_ = key; if (steps_.byKeys && patched_) { at_ = stepped_ ? (at_ + 1) % steps_.count : 0; stepped_ = true; }
        if (chosen (trigger) == 0) fire (*v); else if (first) clock_ = 1.0;                                 // the first key starts the clock on its own beat
    }
    void lift (int key) noexcept
    {
        if (single()) { keys_.off (key); auto& v = voice_[0]; if (keys_.any()) { if (v.on) { v.key = keys_.last(); v.to = v.key; } return; } if (v.on) let (v); return; }
        for (auto& v : voice_) if (v.on && v.key == key) let (v);
    }
    void let (Voice& v) noexcept { v.on = false; if (chosen (trigger) == 2) v.latch = true; else if (pedal_) v.pedal = true; }

    void fire (Voice& v) noexcept
    {
        v.stage = 1; v.left = get (sustain) * fs_; v.kill = false;
        v.luck = dice_.next(); const double r = v.luck * get (pitchRandom), c = dice_.next(); v.jump = snapped (plug_[west::nRandomPitch] < 0.5 ? 0.0 : r); v.colour = c;
    }
    double snapped (double r) const noexcept
    {
        static constexpr int five[] { 0, 3, 5, 7, 10, 12 }; const double oct = std::floor (r / 12.0), in = r - 12.0 * oct;
        switch (chosen (pitchSteps)) { case 1: return std::round (r); case 2: { double b = 0.0, d = 99.0; for (const int k : five) if (std::abs (in - k) < d) { d = std::abs (in - k); b = k; } return 12.0 * oct + b; } case 3: return 12.0 * oct + (in < 3.5 ? 0.0 : in < 9.5 ? 7.0 : 12.0); default: return r; }
    }
    void envelope (Voice& v, bool gate, double longer) noexcept
    {
        const int mode = chosen (envMode); const double dt = 1.0 / fs_;
        if (v.stage == 1) { v.e += dt / std::max (0.002, get (attack)); if (v.e >= 1.0) { v.e = 1.0; v.stage = 2; } else if (mode == 0 && ! gate && v.e > 0.05) v.stage = 3; }
        else if (v.stage == 2) { v.left -= 1.0; if (v.left <= 0.0 && (mode != 0 || ! gate)) v.stage = 3; }
        else if (v.stage == 3) { v.e -= dt / std::max (0.002, get (decay) * longer); if (v.e <= 0.0) { v.e = 0.0; v.stage = 0; if (mode == 2 && gate) fire (v); } }
        else if (mode == 2 && gate && chosen (trigger) == 0) fire (v);
    }

    void render (float* l, float* r, int n) noexcept override { if (patched_) play<true> (l, r, n); else play<false> (l, r, n); }

    // What the control cables carry of one voice, summed for everything they go to; a full cable from a full voltage is 1.
    void controls (const Voice& v, double hit, double* to) const noexcept
    {
        std::fill (to, to + west::numTo, 0.0);
        for (const auto& c : cords_)
        {
            if (! c.used || c.sound) continue; double x = 0.0;
            switch (c.from)
            {
                case west::envelope: x = v.e * hit; break;                        case west::sequence: x = 0.1 * steps_.volts[(size_t) at_]; break;      case west::randomA: x = v.luck; break;                 case west::randomB: x = v.colour; break;
                case west::pulser:   x = 1.0 - std::min (1.0, clock_); break;     case west::pressure: x = v.touch; break;                              case west::wheel: x = wheel_; break;                   case west::keyboard: x = (v.note - 60.0) / 60.0; break;
                case west::strike:   x = v.strike; break;                         default: x = v.lastMod; break;
            }
            // The steps play notes of the scale that the random voltage keeps to.
            if (c.to == west::toPitch && c.from == west::sequence) to[c.to] += snapped (60.0 * c.now * x) / 60.0; else to[c.to] += c.now * x;
        }
    }

    template <bool kPatched> void play (float* l, float* r, int n) noexcept
    {
        bool any = false; for (auto& v : voice_) any = any || v.live;
        glideTargets(); if (fresh_ || ! any) { s_ = t_; fresh_ = false; if constexpr (kPatched) { for (auto& c : cords_) c.now = c.aim; plug_ = plugTo_; } } if (! any) { shown_.store (0.0f, std::memory_order_relaxed); showed_[1].store (0.0f, std::memory_order_relaxed); return; }
        double sums[west::numTo] {}; using namespace west; std::array<const Cord*, 2 * kMostCables> loud_; int louds = 0; if constexpr (kPatched) for (const auto& c : cords_) if (c.used && c.sound) loud_[(size_t) louds++] = &c;      // those that carry sound in this block
        const int how = chosen (trigger), track = chosen (modTrack); const double pull = 1.0 - std::exp (-1.0 / (std::max (0.001, 0.00035 * get (glide)) * fs_)), tick = 1.0 / (fs_ * over_), lockPull = 1.0 / (0.012 * fs_);
        const double asleep = std::exp (-1.0 / (0.5 * fs_)), killed = std::exp (-1.0 / (0.05 * fs_)), ratio = nearestRatio (get (modFreq) / 261.6256);
        for (int i = 0; i < n; ++i)
        {
            perKey_.next (fs_);
            for (size_t k = 0; k < s_.size(); ++k) s_[k] += near_ * (t_[k] - s_[k]);
            double in0 = 0.0, in1 = 0.0, slower = 1.0; if constexpr (kPatched)
            {
                for (auto& c : cords_) if (c.used) { c.now += near_ * (c.aim - c.now); if (c.aim == 0.0 && std::abs (c.now) < 1.0e-6) c.used = false; } for (size_t k = 0; k < plug_.size(); ++k) plug_[k] += near_ * (plugTo_[k] - plug_[k]);
                in0 = heard_; in1 = heard_ = std::clamp (0.5 * ((double) l[i] + r[i]) * 4.0, -2.0, 2.0); slower = std::exp2 (5.0 * std::clamp (sums[toPeriod], -2.0, 2.0));
            }
            bool beat = false;
            if (how != 0 && anyHeld()) { if (clock_ >= 1.0) { clock_ = 0.0; beat = true; stretch_ = std::exp2 (0.02 * get (periodRandom) * dice_.next()); } clock_ += 1.0 / (std::max (0.002, get (period) * slower) * stretch_ * fs_); }
            if constexpr (kPatched) { if (beat && ! steps_.byKeys) { at_ = started_ ? (at_ + 1) % steps_.count : 0; started_ = true; } if (! anyHeld()) started_ = false; }
            double bus[4] {}, weights[Folder::kCells]; Folder::weights (s_[sOrder], weights);
            for (auto& v : voice_)
            {
                if (! v.live) continue;
                if constexpr (kPatched) { if (beat && v.held() && steps_.pulse[(size_t) at_]) fire (v); envelope (v, v.held() && (how == 0 || (clock_ < 0.5 && steps_.pulse[(size_t) at_])), std::exp2 (5.0 * std::clamp (sums[toDecay], -2.0, 2.0))); }
                else { if (beat && v.held()) fire (v); envelope (v, v.held() && (how == 0 || clock_ < 0.5), 1.0); }
                v.touch += near_ * (std::max ({ press_, breath_, v.press }) - v.touch); v.strike += near_ * ((double) v.hard - v.strike); v.note += pull * (v.to + v.jump - v.note);
                double strong = s_[sStrength], envTimbre_ = s_[sEnvTimbre], envIndex_ = s_[sEnvIndex], touch_ = s_[sTouch], colour_ = s_[sColour], wheel__ = wheel_, note_ = v.note, gate_ = s_[sGate];
                if constexpr (kPatched) { strong *= plug_[nStrikeGate]; envTimbre_ *= plug_[nEnvTimbre]; envIndex_ *= plug_[nEnvIndex]; touch_ *= plug_[nPressTimbre]; colour_ *= plug_[nRandomTimbre]; wheel__ *= plug_[nWheelIndex]; note_ += (1.0 - plug_[nKeyPitch]) * (60.0 - v.to); gate_ *= plug_[nEnvGate]; }
                const double hit = 1.0 - strong * (1.0 - v.strike); if constexpr (kPatched) controls (v, hit, sums);
                const double light = std::clamp (gate_ * v.e * hit + sums[toGate], 0.0, 1.0);
                const double g0 = v.cell.value(), g1 = v.cell.process (light > 0.0 ? std::pow (light, 2.6) : 0.0, get (memory));
                double colour = s_[sTimbre] + envTimbre_ * v.e * hit + touch_ * v.touch + colour_ * v.colour + 3.0 * strong * (v.strike - 0.8) + 4.0 * perKey_.bright (v.key); if constexpr (kPatched) { colour += 10.0 * sums[toTimbre]; if (sums[toOrder] != 0.0) Folder::weights (std::clamp (s_[sOrder] + sums[toOrder], 0.0, 1.0), weights); } colour = std::clamp (colour, 0.0, 10.0);
                const double amp = 0.95 * std::exp2 (0.35336 * colour), was = v.amp; v.amp = amp;                 // 0.95 is a plain sine, 11 is past the last cell
                const double depth = std::clamp (s_[sIndex] + envIndex_ * v.e * hit + 0.6 * wheel__ + sums[toIndex], 0.0, 1.0);
                if constexpr (kPatched) note_ += 60.0 * std::clamp (sums[toPitch], -1.5, 1.5);
                const double hz = std::min (440.0 * std::exp2 ((note_ + bend_ + perKey_.bend (v.key) + s_[sTune] - 69.0) / 12.0), 0.22 * fs_), inc = hz * tick;
                double other = track == 0 ? std::exp2 (s_[sModFreq]) : track == 1 ? std::exp2 (s_[sModFreq]) * hz / 261.6256 : ratio * hz; if constexpr (kPatched) other *= std::exp2 (5.0 * std::clamp (sums[toModPitch], -2.0, 2.0)); other = std::min (other, 0.45 * fs_); const double winc = other * tick;
                if (track == 2 && sums[toModPitch] == 0.0) { double e = v.base * ratio - v.mod; e -= std::floor (e + 0.5); v.mod += lockPull * e; v.bent -= std::floor (v.bent + 0.5); v.bent -= v.bent * lockPull * 0.1; }
                double fm = 4.0 * depth * depth * s_[sType], am = depth * s_[sType + 1], ring = depth * s_[sType + 2], inside = 2.0 * depth * s_[sType + 3], lean = s_[sSymmetry] * (0.5 + 0.25 * amp);
                if constexpr (kPatched) { fm *= plug_[nModPitch]; am *= plug_[nModPitch]; ring *= plug_[nModPitch]; inside *= plug_[nModPitch]; if (sums[toSymmetry] != 0.0) lean = std::clamp (s_[sSymmetry] + sums[toSymmetry], -1.0, 1.0) * (0.5 + 0.25 * amp); }
                if (v.held() || v.stage != 0) v.fade += 0.01 * (1.0 - v.fade); else if (g1 < 5.0e-7) v.fade *= asleep;
                if (v.kill) v.fade *= killed;
                const double part = 1.0 / over_;
                for (int o = 0; o < over_; ++o)
                {
                    const double at = (o + 1) * part;
                    if constexpr (kPatched)
                    {
                        // Sound cables: every source as it stood one step before, every goal the sum of what comes in.
                        double go[numIn] {}; const double hiss = noise_.next(); const double from[numOut] { v.lastSine, v.lastShape, v.lastFold, v.lastMod, v.lastGate, in0 + at * (in1 - in0), hiss };
                        for (int k = 0; k < louds; ++k) go[loud_[(size_t) k]->to] += loud_[(size_t) k]->now * from[loud_[(size_t) k]->from];
                        v.mod += winc * (1.0 + 4.0 * std::clamp (go[modPitchIn], -8.0, 8.0)); v.mod -= std::floor (v.mod); const double m = shapes (&s_[sModWave], v.mod, winc);
                        const double turned = inc * (1.0 + fm * m + 4.0 * std::clamp (go[pitchIn], -8.0, 8.0)); v.base += inc; if (v.base >= 12.0) v.base -= 12.0; v.bent += turned - inc;
                        const double p = wrap (v.base + v.bent), loud = was + at * (amp - was), a = loud * (1.0 + inside * m), pure = turn (p);
                        const double fold = v.folder.process (std::clamp (a * pure * plug_[nSineFolder] + lean + loud * go[folderIn], -14.0, 14.0), weights); double y = fold; const double shape = shapes (&s_[sWave], p, turned);
                        if (s_[sMix] > 1.0e-4) y += s_[sMix] * (shape - y);
                        y = std::clamp (y * plug_[nFolderGate] + go[gateIn], -8.0, 8.0);
                        y *= (1.0 - am * 0.5 * (1.0 - m)) * (1.0 - ring + ring * m);
                        v.dc += block_ * (y - v.dc);
                        const double out = v.gate.process (y - v.dc, g0 + at * (g1 - g0), &s_[sGateMode]);
                        bus[o] += v.fade * (out * plug_[nGateOut] + std::clamp (go[mainOut], -4.0, 4.0));
                        v.lastSine = pure; v.lastShape = shape; v.lastFold = std::clamp (fold, -4.0, 4.0); v.lastMod = m; v.lastGate = std::clamp (out, -4.0, 4.0);
                        continue;
                    }
                    v.mod += winc; v.mod -= std::floor (v.mod); const double m = shapes (&s_[sModWave], v.mod, winc);
                    const double turned = inc * (1.0 + fm * m); v.base += inc; if (v.base >= 12.0) v.base -= 12.0; v.bent += turned - inc;
                    const double p = wrap (v.base + v.bent), a = (was + at * (amp - was)) * (1.0 + inside * m);
                    double y = v.folder.process (a * turn (p) + lean, weights);
                    if (s_[sMix] > 1.0e-4) y += s_[sMix] * (shapes (&s_[sWave], p, turned) - y);
                    y *= (1.0 - am * 0.5 * (1.0 - m)) * (1.0 - ring + ring * m);
                    v.dc += block_ * (y - v.dc);
                    bus[o] += v.fade * v.gate.process (y - v.dc, g0 + at * (g1 - g0), &s_[sGateMode]);
                }
                if (! v.held() && v.stage == 0 && v.fade < 1.0e-6) { v.live = v.kill = false; v.key = -1; }
            }
            if (over_ == 4) { bus[0] = d2_.down (bus[0], bus[1]); bus[1] = d2_.down (bus[2], bus[3]); }                    // one after the other: the filter remembers
            double y = d1_.down (bus[0], bus[1]);
            y *= s_[sLevel]; if (const double a = std::abs (y); a > 0.9) y = std::copysign (0.9 + 0.9 * std::tanh ((a - 0.9) / 0.9), y);     // four voices at full level, not one
            l[i] += (float) y; r[i] += (float) y;
        }
        double top = 0.0; for (auto& v : voice_) if (v.live) top = std::max (top, v.cell.value()); shown_.store ((float) (top / LightCell::kOpen), std::memory_order_relaxed);
        const Voice* last = nullptr; for (auto& v : voice_) if (v.live && (last == nullptr || v.stamp > last->stamp)) last = &v; showed_[0].store ((float) (at_ + 1), std::memory_order_relaxed); showed_[1].store (last != nullptr ? (float) last->e : 0.0f, std::memory_order_relaxed); showed_[2].store ((float) (1.0 - std::min (1.0, clock_)), std::memory_order_relaxed);
    }

private:
    struct Cord { bool used = false, sound = false; int from = 0, to = 0; double now = 0.0, aim = 0.0; };
    static constexpr std::array<double, west::numNormal> kAllIn = [] { std::array<double, west::numNormal> a {}; for (auto& x : a) x = 1.0; return a; }();
    std::array<Cord, 2 * west::kMostCables> cords_ {}; std::array<double, west::numNormal> plug_ = kAllIn, plugTo_ = kAllIn; west::Steps steps_; int at_ = 0; bool patched_ = false, started_ = false, stepped_ = false; double heard_ = 0.0; dsp::Noise noise_ { 0x2B7Eu }; file::Swap<west::Patch> swap_; std::array<std::atomic<float>, 3> showed_ {};
    enum Smooth { sTimbre, sSymmetry, sOrder, sMix, sTune, sModFreq, sIndex, sEnvIndex, sEnvTimbre, sGate, sStrength, sColour, sTouch, sLevel, sWave, sModWave = sWave + 3, sType = sModWave + 3, sGateMode = sType + 4, kSmooth = sGateMode + 3 };
    void glideTargets() noexcept
    {
        auto& t = t_; t[sTimbre] = get (timbre); t[sSymmetry] = 0.1 * get (symmetry); t[sOrder] = 0.1 * get (order); t[sMix] = 0.1 * get (waveMix); t[sTune] = get (tune) + 0.01 * get (fine); t[sModFreq] = std::log2 (std::max (0.05, get (modFreq)));
        t[sIndex] = 0.1 * get (modIndex); t[sEnvIndex] = 0.1 * get (envIndex); t[sEnvTimbre] = get (envTimbre); t[sGate] = 0.1 * get (gateLevel); t[sStrength] = 0.1 * get (strength); t[sColour] = 0.5 * get (timbreRandom); t[sTouch] = get (touch); t[sLevel] = 0.2 * dsp::dbToGain (get (level));
        for (int k = 0; k < 3; ++k) { t[(size_t) (sWave + k)] = chosen (wave) == k; t[(size_t) (sModWave + k)] = chosen (modWave) == k; t[(size_t) (sGateMode + k)] = chosen (gateMode) == k; } for (int k = 0; k < 4; ++k) t[(size_t) (sType + k)] = chosen (modType) == k;
    }
    std::array<float, kCount> p_ {}; std::array<double, kSmooth> s_ {}, t_ {}; std::array<Voice, 4> voice_; Keys keys_; dsp::Noise dice_; dsp::HalfBand<12> d1_ { 0.02 }; dsp::HalfBand<5> d2_ { 0.13 };
    double fs_ = 48000.0, near_ = 0.003, block_ = 0.0, clock_ = 1.0, stretch_ = 1.0, lastNote_ = 60.0; int over_ = 4; unsigned stamp_ = 0; bool pedal_ = false, fresh_ = true; float wheel_ = 0, press_ = 0, breath_ = 0, bend_ = 0; std::atomic<float> shown_ { 0.0f };
};

ParamSpec ten (const char* id, const char* name, float def, float min = 0.0f) { return { id, name, mr::Unit::none, min, 10.0f, def }; }
ParamSpec pick (const char* id, const char* name, std::vector<std::string> what, int def) { ParamSpec p { id, name, mr::Unit::choice, 0.0f, (float) what.size() - 1.0f, (float) def }; p.choices = std::move (what); return p; }
ParamSpec span (const char* id, const char* name, float def) { return { id, name, mr::Unit::seconds, 0.002f, 10.0f, def, 0.25f }; }
} // namespace

void addWestCoast (Registry& r)
{
    EffectInfo i; i.id = "synth.west-coast"; i.name = "West Coast"; i.category = "Instrument"; i.reference = "Buchla 200 / Music Easel"; i.method = Method::behavioural; i.instrument = true;
    i.note = "Two oscillators, a folder of five cells, a gate with the slow light of a photocell and a pulser with random voltages, after published ranges, circuit descriptions and the photocell's data sheet. "
             "Thresholds of the folder and values of the gate are our own; the frequency modulation keeps the pitch and runs through zero; the spring is left out, four voices and noise are an addition. Its cables can be pulled and others added; the five steps are heard once a cable leads from them. Mod Frequency is what middle C gives when it follows the keys; locked, it takes the nearest simple ratio.";
    i.params = { ten ("timbre", "Timbre", 3.0f), ten ("symmetry", "Symmetry", 0.0f), ten ("order", "Order", 5.0f), pick ("wave", "Waveshape", { "Sawtooth", "Square", "Triangle" }, 0), ten ("wavemix", "Waveshape Mix", 0.0f),
                 { "tune", "Pitch", mr::Unit::semitones, -24.0f, 24.0f, 0.0f }, { "fine", "Fine", mr::Unit::cents, -100.0f, 100.0f, 0.0f }, { "modfreq", "Mod Frequency", mr::Unit::hertz, 0.17f, 1760.0f, 523.25f, 0.25f }, pick ("modtrack", "Mod Tuning", { "Free", "Follows Keys", "Locked" }, 2),
                 pick ("modwave", "Mod Waveshape", { "Sawtooth", "Square", "Triangle" }, 2), pick ("modtype", "Modulation", { "FM", "AM", "Balanced", "Timbre" }, 0), ten ("index", "Mod Index", 1.5f), ten ("envindex", "Envelope to Index", 1.5f, -10.0f), ten ("envtimbre", "Envelope to Timbre", 2.0f, -10.0f),
                 span ("attack", "Attack", 0.002f), span ("sustain", "Sustain", 0.03f), span ("decay", "Decay", 0.35f), pick ("envmode", "Envelope", { "Sustained", "Transient", "Cycle" }, 0),
                 pick ("gatemode", "Gate Mode", { "Gate", "Low-pass", "Both" }, 2), ten ("gate", "Gate Level", 9.0f), { "memory", "Light Memory", mr::Unit::ratio, 0.25f, 4.0f, 1.0f, 0.5f }, ten ("strength", "Key Strength", 6.0f),
                 pick ("trigger", "Trigger", { "Keys", "Pulser", "Pulser, Latched" }, 0), span ("period", "Pulse Period", 0.25f), { "periodrandom", "Random Period", mr::Unit::percent, 0.0f, 100.0f, 0.0f }, { "pitchrandom", "Random Pitch", mr::Unit::semitones, 0.0f, 24.0f, 0.0f },
                 pick ("pitchsteps", "Random Steps", { "Free", "Semitones", "Five Notes", "Fifths" }, 2), ten ("timbrerandom", "Random Timbre", 0.0f), ten ("touch", "Pressure to Timbre", 4.0f), { "glide", "Glide", mr::Unit::milliseconds, 0.0f, 2000.0f, 0.0f, 0.4f },
                 pick ("voices", "Voices", { "One", "Four" }, 0), { "level", "Level", mr::Unit::decibel, -24.0f, 6.0f, 0.0f } };
    i.params[WestCoast::period].tempoSync = true;
    r.add ({ i, [def = i.params] { auto e = std::make_unique<WestCoast>(); for (size_t k = 0; k < def.size(); ++k) e->setParameter ((int) k, def[k].def); return e; } });
}
} // namespace mr::synth
