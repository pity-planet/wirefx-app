// Three oscillators into one ladder, one voice. After the Minimoog Model D: its published panel, ranges and times.
#include "Instrument.h"

namespace mr::synth
{
namespace
{
enum P { cutoff, emphasis, contour, filterMod, track1, track2, fAttack, fDecay, fSustain, aAttack, aDecay, aSustain,
         tune, glide, modMix, range1, wave1, range2, detune2, wave2, range3, detune3, wave3, keys3, oscMod,
         level1, level2, level3, levelNoise, noiseColour, feedback, glideOn, decayOn, wheel, priority, trigger, touch, drift, volume, count_ };

constexpr double kPi = 3.14159265358979323846;
constexpr int kTick = 16;                                                    // samples between two looks at the slow things

struct Bent { double y, dy; };
// tanh as a continued fraction broken off after the seventh term; exact to 1e-4 and flat beyond.
inline Bent bent (double x) noexcept
{
    x = std::clamp (x, -4.97, 4.97); const double q = x * x;
    const double y = std::clamp (x * (135135.0 + q * (17325.0 + q * (378.0 + q))) / (135135.0 + q * (62370.0 + q * (3150.0 + q * 28.0))), -1.0, 1.0);
    return { y, 1.0 - y * y };
}

// Four transistor pairs on top of each other: dVk/dt = w (tanh Vk-1 - tanh Vk), in units of twice the thermal voltage.
// The input pair sees the signal less the fourth voltage, which comes back through a coupling capacitor. Trapezoidal
// rule, all four solved together, so that the loop has no delay and the pitch of the whistle stays right.
class Ladder
{
public:
    void reset() noexcept { for (int k = 0; k < 4; ++k) v_[k] = d_[k] = 0.0; slow_ = 0.0; }
    void couple (double g) noexcept { gc_ = g; }
    double step (double x, double loop, double g) noexcept
    {
        const double hold = 1.0 / (1.0 + gc_), back = loop * hold; double s[4], v[4];
        for (int k = 0; k < 4; ++k) { s[k] = v_[k] + g * d_[k]; v[k] = v_[k]; }
        Bent in {}, t[4] {};
        for (int turn = 0; turn < 8; ++turn)
        {
            in = bent (x - back * (v[3] - slow_)); for (int k = 0; k < 4; ++k) t[k] = bent (v[k]);
            // every step is p + q times the step of the last stage
            double p = 0.0, q = 0.0, sp[4], sq[4];
            for (int k = 0; k < 4; ++k)
            {
                const double above = k == 0 ? in.y : t[k - 1].y, pull = g * (k == 0 ? in.dy : t[k - 1].dy), miss = s[k] + g * (above - t[k].y) - v[k], over = 1.0 / (1.0 + g * t[k].dy);
                p = (miss + (k == 0 ? 0.0 : pull * p)) * over; q = (k == 0 ? -pull * back : pull * q) * over; sp[k] = p; sq[k] = q;
            }
            const double last = p / (1.0 - q); double far = 0.0;
            for (int k = 0; k < 4; ++k) { const double go = std::clamp (sp[k] + sq[k] * last, -2.0, 2.0); v[k] += go; far = std::max (far, std::abs (go)); }
            if (far < 1.0e-5) break;
        }
        double above = bent (x - back * (v[3] - slow_)).y; for (int k = 0; k < 4; ++k) { const double y = bent (v[k]).y; d_[k] = above - y; v_[k] = v[k]; above = y; }
        const double u = (v[3] - slow_) * gc_ * hold; slow_ += 2.0 * u; return v[3];
    }
private:
    double v_[4] {}, d_[4] {}, slow_ = 0.0, gc_ = 0.0;
};

// Rises towards a point above the top and turns there; falls to the sustain level; runs out at the same rate or at once.
class Contour
{
public:
    void reset() noexcept { v_ = 0.0; stage_ = 0; }
    void strike() noexcept { top_ = 1.0 + 0.12 * std::min (v_, 1.0); stage_ = 1; }        // struck again while it still sounds it goes a little higher
    void letGo() noexcept { if (stage_ != 0) stage_ = 3; }
    void times (double attackMs, double decayMs, bool longEnd, double rate) noexcept
    {
        const auto per = [rate] (double ms) { return 1.0 - std::exp (-1000.0 / (std::max (ms, 0.05) * rate)); };
        up_ = per (attackMs / std::log (kAim / (kAim - 1.0))); down_ = per (decayMs / 3.0); out_ = longEnd ? down_ : per (7.0);
    }
    double next (double sustain) noexcept
    {
        if (stage_ == 1) { v_ += up_ * (top_ * kAim - v_); if (v_ >= top_) { v_ = top_; stage_ = 2; } }
        else if (stage_ == 2) v_ += down_ * (sustain - v_);
        else if (stage_ == 3) { v_ -= out_ * v_; if (v_ < 1.0e-6) { v_ = 0.0; stage_ = 0; } }
        return v_;
    }
    bool resting() const noexcept { return stage_ == 0; }
private:
    static constexpr double kAim = 1.35; double v_ = 0.0, top_ = 1.0, up_ = 0.1, down_ = 0.001, out_ = 0.01; int stage_ = 0;
};

// A step spread over the two samples around it.
inline double soften (double t, double dt) noexcept
{
    if (t < dt) { const double x = t / dt; return x + x - x * x - 1.0; }
    if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return x * x + x + x + 1.0; }
    return 0.0;
}

// One oscillator: a ramp, and the shapes that are cut from it.
struct Oscillator
{
    double phase = 0.0; int shape = 2, before = 2; double fade = 1.0;
    double form (int s, double dt, bool third) const noexcept
    {
        const double t = phase, ramp = 2.0 * t - 1.0 - soften (t, dt), tri = 1.0 - 4.0 * std::abs (t - 0.5);
        if (s == 0) return tri;
        if (s == 1) return third ? -ramp : 0.62 * (tri + ramp);                           // the fin of a shark; the third one has the falling ramp here
        if (s == 2) return ramp;
        const double w = s == 3 ? 0.48 : s == 4 ? 0.29 : 0.17; double u = t - w; if (u < 0.0) u += 1.0;
        return (t < w ? 1.0 : -1.0) + soften (t, dt) - soften (u, dt) - (2.0 * w - 1.0);  // without its steady part, which no capacitor lets through
    }
    double next (double dt, double fadeStep, bool third) noexcept
    {
        dt = std::min (dt, 0.45); double y = form (shape, dt, third); if (fade < 1.0) { y = fade * y + (1.0 - fade) * form (before, dt, third); fade = std::min (1.0, fade + fadeStep); }
        phase += dt; if (phase >= 1.0) phase -= 1.0; return y;
    }
    void choose (int s) noexcept { if (s != shape && fade >= 1.0) { before = shape; shape = s; fade = 0.0; } }
};

// From the high rate down to that of the block: a windowed sinc, 80 dB down where it would fold into what is heard.
class Down
{
public:
    void prepare (int times)
    {
        times_ = times; const int n = 32 * times; h_.assign ((size_t) n, 1.0f); z_.assign ((size_t) (2 * n), 0.0f); at_ = 0; if (times == 1) { h_.assign (1, 1.0f); z_.assign (2, 0.0f); return; }
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= x / (2.0 * k); s += t * t; } return s; }; double sum = 0.0; std::vector<double> h ((size_t) n);
        for (int i = 0; i < n; ++i) { const double x = i - 0.5 * (n - 1), r = 2.0 * x / (n - 1), a = kPi * x / times; h[(size_t) i] = (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a) * bessel (8.0 * std::sqrt (std::max (0.0, 1.0 - r * r))); sum += h[(size_t) i]; }
        for (int i = 0; i < n; ++i) h_[(size_t) i] = (float) (h[(size_t) i] / sum);
    }
    void reset() noexcept { std::fill (z_.begin(), z_.end(), 0.0f); }
    void push (double x) noexcept { const int n = (int) h_.size(); z_[(size_t) at_] = z_[(size_t) (at_ + n)] = (float) x; at_ = at_ + 1 == n ? 0 : at_ + 1; }
    double take() const noexcept
    {
        const int n = (int) h_.size(); const float* z = z_.data() + at_; const float* h = h_.data(); if (n < 8) return z[0]; float s[8] {};
        for (int i = 0; i < n; i += 8) for (int k = 0; k < 8; ++k) s[k] += h[i + k] * z[i + k];
        return s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + s[7];
    }
private:
    std::vector<float> h_, z_; int at_ = 0, times_ = 1;
};

class ThreeOsc final : public Instrument
{
public:
    void prepare (double sampleRate, int) override
    {
        rate_ = sampleRate; times_ = sampleRate < 60000.0 ? 8 : sampleRate < 120000.0 ? 4 : 2; high_ = rate_ * times_; down_.prepare (times_); ladder_.couple (std::tan (kPi * 10.0 / high_));
        pole_ = 1.0 - std::exp (-2.0 * kPi * 6.0 / high_); quick_ = 1.0 - std::exp (-1000.0 / (4.0 * rate_)); fadeStep_ = 1.0 / (0.004 * high_);
        hissPole_ = 1.0 - std::exp (-2.0 * kPi * 16000.0 / high_); hissGain_ = 0.85 * std::sqrt ((2.0 - hissPole_) / hissPole_);      // hiss as far as it is heard, at the same strength for every rate
        // Pink: pairs of a pole and a zero, each a factor of 4 apart, fall by half the power for each octave.
        for (int k = 0; k < kPink; ++k) { const double fp = 12.0 * std::pow (4.0, k), fz = 2.0 * fp, a = std::exp (-2.0 * kPi * fp / high_), b = std::exp (-2.0 * kPi * std::min (fz, high_ * 0.45) / high_); pinkA_[k] = a; pinkB_[k] = b; }
        reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        fingers_ = 0; held_ = gate_ = pedal_ = false; clock_ = 0; ladder_.reset(); down_.reset(); fEnv_.reset(); aEnv_.reset(); seed_ = 0x2545f491u; note_ = 57; hard_ = 0.8; bend_ = bendTo_ = 0.0; wheelTo_ = 0.0;
        for (int k = 0; k < 3; ++k) { osc_[k] = {}; osc_[k].phase = 0.13 + 0.31 * k; osc_[k].shape = osc_[k].before = (int) std::lround (p_[k == 0 ? wave1 : k == 1 ? wave2 : wave3]); slow_[k] = 1.1 * gauss(); wander_[k] = slow_[k]; }
        for (auto& x : pinkX_) x = 0.0; for (auto& y : pinkY_) y = 0.0; red_ = hissLow_ = couple_ = out_ = backLow_ = third_ = 0.0; pitch_ = note_; slowThings(); for (int k = 0; k < kSmooth; ++k) now_[k] = to_[k]; fLast_ = aLast_ = 0.0; idle_ = true;
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < count_ && std::isfinite (v)) p_[i] = v; }
    double tailSeconds() const noexcept override { return 1.0 + 0.001 * std::max (p_[aDecay], p_[fDecay]); }

protected:
    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind; const int n = std::min<int> (e.note, 127);
        switch (e.kind)
        {
            case K::on: { const bool fresh = fingers_ == 0; lift (n); if (fingers_ == 32) { std::move (down1_ + 1, down1_ + 32, down1_); --fingers_; } down1_[fingers_++] = { n, e.value }; held_ = false; choose(); if (fresh || p_[trigger] > 0.5f) { hard_ = e.value; fEnv_.strike(); aEnv_.strike(); } gate_ = true; idle_ = false; } break;
            case K::off: lift (n); if (fingers_ > 0) choose(); else if (pedal_) held_ = gate_; else close(); break;
            case K::sustain: pedal_ = e.value >= 0.5f; if (! pedal_ && held_) { held_ = false; close(); } break;
            case K::allOff: fingers_ = 0; held_ = false; close(); break;
            case K::bend: bendTo_ = std::clamp (e.value, -48.0f, 48.0f); break;
            case K::modulation: wheelTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (clock_++ % kTick == 0) slowThings();
            perKey_.next (rate_);
            pitch_ += glide_ * (note_ - pitch_); bend_ += quick_ * (bendTo_ - bend_); for (int k = 0; k < kSmooth; ++k) now_[k] += quick_ * (to_[k] - now_[k]);
            const double fe = fEnv_.next (now_[sFilterSustain]), ae = aEnv_.next (now_[sLoudSustain]), voice = pitch_ + bend_ + perKey_.bend ((int) note_) + p_[tune];
            const double free3 = p_[keys3] > 0.5f ? voice : 60.0; double inc[3];
            for (int k = 0; k < 3; ++k) inc[k] = std::min (0.45, hertz ((k == 2 ? free3 : voice) + offset_[k] + wander_[k] * 0.01) / high_);
            if (idle_) { for (int k = 0; k < 3; ++k) { auto& p = osc_[k].phase; p += inc[k] * times_; p -= std::floor (p); } fLast_ = fe; aLast_ = ae; cut_ = toneAt (fe, voice); continue; }

            const double cutTo = toneAt (fe, voice), step = 1.0 / times_, amount = now_[sWheel], mix = now_[sModMix]; const bool bendsPitch = p_[oscMod] > 0.5f && amount > 1e-5, bendsTone = p_[filterMod] > 0.5f && amount > 1e-5, pink = p_[noiseColour] > 0.5f;
            const double cutStep = (cutTo - cut_) * step, aStep = (ae - aLast_) * step; const bool noisy = now_[sNoise] > 1e-5 || ((bendsPitch || bendsTone) && mix > 1e-5);
            for (int s = 0; s < times_; ++s)
            {
                cut_ += cutStep; aLast_ += aStep; third_ = osc_[2].next (inc[2], fadeStep_, true);
                double hiss = 0.0, slowHiss = 0.0; if (noisy) { const double raw = white(), p = pinkOf (raw); hissLow_ += hissPole_ * (raw - hissLow_); const double w = hissGain_ * hissLow_; red_ += 0.002 * (raw * 14.0 - red_); hiss = pink ? p : w; slowHiss = pink ? red_ : p; }
                const double mod = (bendsPitch || bendsTone) ? amount * ((1.0 - mix) * third_ + mix * 1.4 * slowHiss) : 0.0, by = bendsPitch ? std::exp2 (mod) : 1.0;
                const double one = osc_[0].next (inc[0] * by, fadeStep_, false), two = osc_[1].next (inc[1] * by, fadeStep_, false);
                // The mixer: everything through one stage that bends, the lower half a little later than the upper.
                const double sum = now_[sLevel1] * one + now_[sLevel2] * two + now_[sLevel3] * third_ + now_[sNoise] * hiss + now_[sBack] * out_;
                const double bentSum = (bent (kDrive * sum + 0.14).y - kRest) / kDrive; couple_ += pole_ * (bentSum - couple_);
                const double f = std::min (std::exp2 (bendsTone ? cut_ + 2.5 * mod : cut_), std::min (24000.0, 0.42 * high_)), a = kPi * f / high_, a2 = a * a, g = a * (1.0 + a2 * (1.0 / 3.0 + a2 * (2.0 / 15.0 + a2 * (17.0 / 315.0 + a2 * 0.0219))));
                const double y = ladder_.step (1.1 * (bentSum - couple_) + 1.0e-18, now_[sLoop], g), loud = bent (0.75 * y).y / 0.75 * aLast_;
                backLow_ += pole_ * (loud - backLow_); out_ = loud - backLow_; down_.push (out_);
            }
            const float y = (float) (down_.take() * now_[sVolume]); left[i] += y; right[i] += y; fLast_ = fe;
        }
    }

private:
    enum S { sLevel1, sLevel2, sLevel3, sNoise, sBack, sCut, sLoop, sContour, sFilterSustain, sLoudSustain, sModMix, sWheel, sVolume, kSmooth };
    static constexpr int kPink = 6; static constexpr double kDrive = 0.9, kRest = 0.139092; // how far one oscillator bends the mixer; tanh 0.14

    double toneAt (double envelope, double voice) const noexcept { return std::max (3.0, 3.0 * perKey_.bright ((int) note_) + now_[sCut] + now_[sContour] * envelope + ((p_[track1] > 0.5f ? 1.0 : 0.0) + (p_[track2] > 0.5f ? 2.0 : 0.0)) * (voice - kLowest) / 36.0); }
    void lift (int n) noexcept { for (int i = 0; i < fingers_; ++i) if (down1_[i].note == n) { std::move (down1_ + i + 1, down1_ + fingers_, down1_ + i); --fingers_; return; } }
    void choose() noexcept { const int how = (int) std::lround (p_[priority]); int n = down1_[fingers_ - 1].note; for (int i = 0; i < fingers_; ++i) if (how == 0) n = std::min (n, down1_[i].note); else if (how == 1) n = std::max (n, down1_[i].note); note_ = n; }
    void close() noexcept { gate_ = false; fEnv_.letGo(); aEnv_.letGo(); }
    double white() noexcept { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return (double) seed_ / 2147483648.0 - 1.0; }
    double gauss() noexcept { return (white() + white() + white() + white()) * 0.866; }
    double pinkOf (double x) noexcept { for (int k = 0; k < kPink; ++k) { const double y = pinkA_[k] * pinkY_[k] + x - pinkB_[k] * pinkX_[k]; pinkX_[k] = x; pinkY_[k] = y; x = y; } return 0.38 * x; }

    void slowThings() noexcept
    {
        static constexpr double feet[] { -72.0, -24.0, -12.0, 0.0, 12.0, 24.0 }; const double tick = kTick / rate_, much = p_[drift] * 0.01;
        for (int k = 0; k < 3; ++k) { slow_[k] += -slow_[k] * tick / 7.0 + std::sqrt (2.0 * tick / 7.0) * 2.2 * gauss(); wander_[k] = much * slow_[k]; }
        offset_[0] = feet[index (range1, 5)]; offset_[1] = feet[index (range2, 5)] + p_[detune2]; offset_[2] = feet[index (range3, 5)] + p_[detune3] * (p_[keys3] > 0.5f ? 1.0 : 5.0);
        osc_[0].choose (index (wave1, 5)); osc_[1].choose (index (wave2, 5)); osc_[2].choose (index (wave3, 5));
        const auto pot = [this] (P i) { const double x = std::clamp (p_[i] * 0.01, 0.0, 1.0); return x * std::sqrt (x); }; const double strength = 1.0 - p_[touch] * 0.01 * (1.0 - hard_), w = std::min (1.0, wheelTo_ + p_[wheel] * 0.01);
        to_[sLevel1] = pot (level1); to_[sLevel2] = pot (level2); to_[sLevel3] = pot (level3); to_[sNoise] = 1.3 * pot (levelNoise); to_[sBack] = 7.0 * pot (feedback); to_[sCut] = std::log2 (std::max (p_[cutoff], 5.0f)); to_[sLoop] = 4.44 * p_[emphasis] * 0.01;
        to_[sContour] = p_[contour] * (0.35 + 0.65 * strength); to_[sFilterSustain] = p_[fSustain] * 0.01; to_[sLoudSustain] = p_[aSustain] * 0.01; to_[sModMix] = p_[modMix] * 0.01; to_[sWheel] = w * w * w; to_[sVolume] = 0.6 * std::pow (10.0, p_[volume] / 20.0) * strength;
        fEnv_.times (p_[fAttack], p_[fDecay], p_[decayOn] > 0.5f, rate_); aEnv_.times (p_[aAttack], p_[aDecay], p_[decayOn] > 0.5f, rate_);
        glide_ = p_[glideOn] > 0.5f && p_[glide] > 0.5f ? 1.0 - std::exp (-3000.0 / (p_[glide] * rate_)) : 1.0;
        if (! idle_ && ! gate_ && aEnv_.resting()) { idle_ = true; down_.reset(); out_ = 0.0; }
    }
    int index (P i, int top) const noexcept { return std::clamp ((int) std::lround (p_[i]), 0, top); }

    static constexpr double kLowest = 41.0;                                  // the lowest of its 44 keys: there the tracking adds nothing
    struct Key { int note = 0; float hard = 0.0f; };
    double rate_ = 48000.0, high_ = 192000.0, pole_ = 0.0, quick_ = 0.01, fadeStep_ = 0.001, glide_ = 1.0; int times_ = 4; float p_[count_] {}; double now_[kSmooth] {}, to_[kSmooth] {};
    Oscillator osc_[3]; Ladder ladder_; Contour fEnv_, aEnv_; Down down_; double offset_[3] {}, slow_[3] {}, wander_[3] {}; double pinkA_[kPink] {}, pinkB_[kPink] {}, pinkX_[kPink] {}, pinkY_[kPink] {};
    double pitch_ = 57.0, bend_ = 0.0, bendTo_ = 0.0, wheelTo_ = 0.0, hard_ = 0.8, red_ = 0.0, hissLow_ = 0.0, hissPole_ = 0.1, hissGain_ = 1.0, couple_ = 0.0, out_ = 0.0, backLow_ = 0.0, third_ = 0.0, cut_ = 10.0, fLast_ = 0.0, aLast_ = 0.0;
    Key down1_[33] {}; int fingers_ = 0, note_ = 57; bool held_ = false, gate_ = false, pedal_ = false, idle_ = true; unsigned clock_ = 0, seed_ = 1;
};
} // namespace

void addThreeOsc (mr::Registry& r)
{
    const std::vector<std::string> range { "LO", "32'", "16'", "8'", "4'", "2'" }, wave { "Triangle", "Shark fin", "Sawtooth", "Square", "Wide pulse", "Narrow pulse" }, wave3s { "Triangle", "Falling sawtooth", "Sawtooth", "Square", "Wide pulse", "Narrow pulse" };
    const auto percent = [] (const char* id, const char* name, float def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::percent; s.min = 0.0f; s.max = 100.0f; s.def = def; return s; };
    const auto time = [] (const char* id, const char* name, float lo, float hi, float def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::milliseconds; s.min = lo; s.max = hi; s.def = def; s.skew = 0.25f; return s; };
    const auto pick = [] (const char* id, const char* name, std::vector<std::string> c, int def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::choice; s.min = 0.0f; s.max = (float) c.size() - 1.0f; s.def = (float) def; s.choices = std::move (c); return s; };
    const auto flip = [] (const char* id, const char* name, bool def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::onOff; s.min = 0.0f; s.max = 1.0f; s.def = def ? 1.0f : 0.0f; return s; };
    const auto plain = [] (const char* id, const char* name, Unit u, float lo, float hi, float def, float skew = 1.0f) { ParamSpec s; s.id = id; s.name = name; s.unit = u; s.min = lo; s.max = hi; s.def = def; s.skew = skew; return s; };

    EffectDef d; d.info.id = "synth.three-osc"; d.info.name = "Three Towers"; d.info.category = "Instrument"; d.info.reference = "Moog Minimoog Model D"; d.info.method = Method::behavioural; d.info.instrument = true;
    d.info.note = "One voice with three oscillators, a mixer that bends and a transistor ladder solved without delay, with the published ranges, times, low-note priority and single trigger. Pulse widths, drive levels, the reach of the wheel and the size of the drift are estimates; with its keyboard control off, the frequency dial of oscillator 3 reaches five times as far.";
    d.info.params = {
        plain ("cutoff", "Cutoff", Unit::hertz, 10.0f, 20000.0f, 700.0f, 0.25f), percent ("emphasis", "Emphasis", 25.0f), plain ("contour", "Amount of contour, octaves", Unit::none, 0.0f, 4.0f, 2.4f), flip ("filter_mod", "Filter modulation", true), flip ("track1", "Keyboard control 1 (1/3)", true), flip ("track2", "Keyboard control 2 (2/3)", false),
        time ("f_attack", "Filter attack", 1.0f, 10000.0f, 3.0f), time ("f_decay", "Filter decay", 4.0f, 35000.0f, 900.0f), percent ("f_sustain", "Filter sustain", 25.0f), time ("a_attack", "Loudness attack", 1.0f, 10000.0f, 2.0f), time ("a_decay", "Loudness decay", 4.0f, 35000.0f, 1200.0f), percent ("a_sustain", "Loudness sustain", 80.0f),
        plain ("tune", "Tune", Unit::semitones, -2.5f, 2.5f, 0.0f), time ("glide", "Glide", 1.0f, 10000.0f, 90.0f), percent ("mod_mix", "Modulation mix, osc 3 to noise", 0.0f),
        pick ("osc1_range", "Oscillator 1 range", range, 3), pick ("osc1_wave", "Oscillator 1 waveform", wave, 2), pick ("osc2_range", "Oscillator 2 range", range, 3), plain ("osc2_freq", "Oscillator 2 frequency", Unit::semitones, -7.0f, 7.0f, 0.06f), pick ("osc2_wave", "Oscillator 2 waveform", wave, 2),
        pick ("osc3_range", "Oscillator 3 range", range, 2), plain ("osc3_freq", "Oscillator 3 frequency", Unit::semitones, -7.0f, 7.0f, -0.04f), pick ("osc3_wave", "Oscillator 3 waveform", wave3s, 0), flip ("osc3_keys", "Oscillator 3 keyboard control", true), flip ("osc_mod", "Oscillator modulation", false),
        percent ("osc1_level", "Oscillator 1 volume", 75.0f), percent ("osc2_level", "Oscillator 2 volume", 65.0f), percent ("osc3_level", "Oscillator 3 volume", 50.0f), percent ("noise_level", "Noise volume", 0.0f), pick ("noise", "Noise", { "White", "Pink" }, 0), percent ("feedback", "Feedback from the output", 0.0f),
        flip ("glide_on", "Glide switch", false), flip ("decay_on", "Decay switch", false), percent ("wheel", "Modulation without the wheel", 0.0f), pick ("priority", "Key priority", { "Low", "High", "Last" }, 0), pick ("trigger", "Trigger", { "Single", "Multiple" }, 0), percent ("touch", "Touch", 50.0f), percent ("drift", "Drift", 50.0f), plain ("volume", "Volume", Unit::decibel, -30.0f, 12.0f, 0.0f)
    };
    d.create = [] { return std::make_unique<ThreeOsc>(); }; r.add (std::move (d));
}
} // namespace mr::synth
