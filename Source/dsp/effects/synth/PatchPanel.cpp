// Two oscillators, a high-pass and a low-pass that both whistle, and a panel of cords. After the Korg MS-20: its published
// ranges and voltages, and the two filter circuits as T. E. Stinchcombe has analysed them (2006).
#include "Instrument.h"

#include <bit>
#include <cstdint>

namespace mr::synth
{
namespace
{
enum P { version, lpCut, lpPeak, lpMg, lpEg, hpCut, hpPeak, hpMg, hpEg, wave1, width, scale1, wave2, pitch2, scale2, porta, freqMg, freqEg, level1, level2,
         mgShape, mgRate, delay1, attack1, release1, hold2, attack2, decay2, sustain2, release2, inLevel, inHigh, from1, to1, from2, to2, from3, to3, from4, to4, count_ };
enum From { none, mgTriangle, mgPulse, contour1, contour1Back, contour2Back, pinkNoise, whiteNoise, sampled, modAmp, wheelOut, velocity, pressure, keyPitch, inputAmp, inputBand, inputEnvelope, inputPitch, inputTrigger, sources_ };
enum To { totalExt, freqIn, hpIn, lpIn, keyBoth, keySecond, initialGain, filterIn, holdSignal, holdClock, modSignal, modControl, trigBoth, trigFirst, places_ };

constexpr double kPi = 3.14159265358979323846;

// e to the x, exact to 1e-9 over what a diode sees.
inline double grown (double x) noexcept
{
    x = std::clamp (x, -300.0, 300.0) * 1.4426950408889634; const double whole = std::floor (x + 0.5), r = (x - whole) * 0.6931471805599453;
    return std::bit_cast<double> ((std::int64_t) ((std::int64_t) whole + 1023) << 52) * (1.0 + r * (1.0 + r * (0.5 + r * (1.0 / 6.0 + r * (1.0 / 24.0 + r * (1.0 / 120.0 + r * (1.0 / 720.0 + r * (1.0 / 5040.0))))))));
}

// Both filters of both makes are one network: two capacitors, two controlled resistances that charge them, and an amplifier
// whose gain is held down by diodes across its feedback resistor. The first capacitor stands on what the amplifier gives
// back. In the early make the signal itself goes through that amplifier, 58 times larger and against a single pair of
// diodes; in the late one only what is fed back does, 4 times larger and against three pairs in a row. As a high-pass the
// input lifts the foot of the second capacitor, which leaves a slope of 6 dB.
//
//   dx1/dt = w (in - V2 - l (V2 - V3))     V2 = x1 + k Vo      Vo = V3 + u
//   dx2/dt = w (V2 - V3)                   V3 = x2 (+ in)      V3 = u Rg / Rf + 2 Is Rg sinh (u / m)
//
// Trapezoidal rule; what is left is one equation for the voltage u across the diodes.
class TwoPole
{
public:
    void reset() noexcept { x1_ = x2_ = d1_ = d2_ = out_ = u_ = 0.0; }
    double step (double in, double peak, double g, bool high, bool late) noexcept
    {
        constexpr double diode = 2.52e-9, slope = 1.752 * 0.02585;                       // 1N4148
        const double load = late ? 0.0 : 1.0 / 3.0, small = late ? 3.3 / 10.0 : 4.7 / 270.0, grow = 2.0 * diode * (late ? 3300.0 : 4700.0), m = late ? 3.0 * slope : slope, k = peak * (late ? 1.0 / 1.82 : 1.2 / 26.5);
        if (! late) g *= 1.0 - 0.08 * std::clamp (out_ * 2.0, -1.0, 1.0);                // the signal works on the resistances too: it rings slower and less above zero than below
        const double volts = in * (late ? kLate : kEarly) + 1.0e-18, s1 = x1_ + g * d1_, s2 = x2_ + g * d2_, b = 1.0 + (1.0 + load) * g, a = (1.0 + g) * b / g - load * g, foot = high ? volts : 0.0, side = high ? 0.0 : volts;
        const double right = s1 + g * side + (s2 + foot) * b / g, c = a - k, straight = c * small - k;
        // Newton from where it was. After a jump to the other side it starts from the nearer of two lines beyond the answer, and comes in from there.
        double u = u_; const double bend = 0.5 * c * grow, wall = std::abs (right) / straight; if (u * right <= 0.0 || std::abs (u) > wall) u = std::copysign (wall < 3.0 * m ? wall : std::min (wall, m * std::log (1.0 + std::abs (right) / bend)), right);
        for (int turn = 0; turn < 12; ++turn) { const double e = grown (u / m), i = 1.0 / e, go = std::clamp ((u * straight + bend * (e - i) - right) / (straight + bend * (e + i) / m), -2.0 * m, 2.0 * m); u -= go; if (std::abs (go) < 1.0e-5) break; }
        u_ = u;
        const double v3 = (right + k * u) / c, vo = v3 + u, v2 = ((1.0 + g) * v3 - s2 - foot) / g;
        d1_ = side - v2 - load * (v2 - v3); d2_ = v2 - v3; x1_ = v2 - k * vo; x2_ = v3 - foot; out_ = late ? v3 : vo; return late ? v3 / kLate : vo / (kEarly * (1.0 + 270.0 / 4.7));
    }
private:
    static constexpr double kEarly = 0.010, kLate = 0.42;                                // volts of one oscillator at the input
    double x1_ = 0.0, x2_ = 0.0, d1_ = 0.0, d2_ = 0.0, out_ = 0.0, u_ = 0.0;
};

// What a step leaves behind when it is drawn with a cubic spline, x samples away from it.
inline double leftover (double x) noexcept
{
    const double a = std::abs (x); if (a >= 2.0) return 0.0;
    const double y = a >= 1.0 ? (2.0 - a) * (2.0 - a) * (2.0 - a) * (2.0 - a) / 24.0 : 0.5 - a * (2.0 / 3.0 - a * a * (1.0 / 3.0 - a * 0.125)); return x < 0.0 ? y : -y;
}
inline double edge (double t, double dt) noexcept { return t < 0.5 ? leftover (t / dt) : leftover ((t - 1.0) / dt); }

struct Vco
{
    double phase = 0.0;
    void go (double dt) noexcept { phase += dt; if (phase >= 1.0) phase -= 1.0; }
    double saw (double dt) const noexcept { return 2.0 * phase - 1.0 - 2.0 * edge (phase, dt); }
    double triangle() const noexcept { return 1.0 - 4.0 * std::abs (phase - 0.5); }
    double pulse (double w, double dt) const noexcept { double u = phase - w; if (u < 0.0) u += 1.0; return (phase < w ? 1.0 : -1.0) + 2.0 * edge (phase, dt) - 2.0 * edge (u, dt); }
};

// Delay, attack, release: up as long as the trigger lasts.
class FirstContour
{
public:
    double value = 0.0;
    void set (double delayMs, double attackMs, double releaseMs, double rate) noexcept { wait_ = delayMs * 0.001 * rate; up_ = 1.155 / std::max (1.2, attackMs * 0.001 * rate); down_ = 1.0 - std::exp (-3000.0 / (std::max (releaseMs, 1.0) * rate)); }
    void next (bool gate) noexcept { if (gate && ! was_) left_ = wait_; was_ = gate; if (! gate) { value -= down_ * value; if (value < 1.0e-6) value = 0.0; } else if (left_ > 0.0) left_ -= 1.0; else value = std::min (1.0, value + up_ * (1.6 - 1.2 * value)); }
private:
    double wait_ = 0.0, left_ = 0.0, up_ = 0.01, down_ = 0.01; bool was_ = false;
};

// Hold, attack, decay, sustain, release: the hold lengthens the trigger.
class SecondContour
{
public:
    double value = 0.0;
    void set (double holdMs, double attackMs, double decayMs, double releaseMs, double rate) noexcept { hold_ = holdMs * 0.001 * rate; up_ = 1.155 / std::max (1.2, attackMs * 0.001 * rate); down_ = per (decayMs, rate); out_ = per (releaseMs, rate); }
    void next (bool gate, double sustain) noexcept
    {
        if (gate && ! was_) rising_ = true;
        was_ = gate; if (gate) left_ = hold_; else if (left_ > 0.0) left_ -= 1.0;
        if (! gate && left_ <= 0.0) { rising_ = false; value -= out_ * value; if (value < 1.0e-6) value = 0.0; }
        else if (rising_) { value += up_ * (1.6 - 1.2 * value); if (value >= 1.0) { value = 1.0; rising_ = false; } }
        else value += down_ * (sustain - value);
    }
    void stop() noexcept { left_ = 0.0; }
    bool open() const noexcept { return was_ || left_ > 0.0; }
private:
    static double per (double ms, double rate) noexcept { return 1.0 - std::exp (-3000.0 / (std::max (ms, 3.0) * rate)); }
    double hold_ = 0.0, left_ = 0.0, up_ = 0.01, down_ = 0.01, out_ = 0.01; bool was_ = false, rising_ = false;
};

// What comes into the block, made into voltages: amplifier, band, envelope, trigger, and the time between two crossings.
class SignalProcessor
{
public:
    double amp = 0.0, band = 0.0, envelope = 0.0, note = 60.0; bool trigger = false;
    void prepare (double rate) noexcept { rate_ = rate; low_ = 1.0 - std::exp (-2.0 * kPi * 50.0 / rate); up_ = 1.0 - std::exp (-1000.0 / (1.5 * rate)); down_ = 1.0 - std::exp (-1000.0 / (70.0 * rate)); near_ = 1.0 - std::exp (-1000.0 / (4.0 * rate)); }
    void reset() noexcept { amp = band = envelope = 0.0; note = 60.0; trigger = armed_ = false; foot_ = a_ = b_ = c_ = peak_ = before_ = 0.0; since_ = 1.0e9; goal_ = 60.0; for (double& x : last_) x = 0.0; }
    void set (double gain, double highCut) noexcept { gain_ = gain; high_ = 1.0 - std::exp (-2.0 * kPi * std::min (highCut * 1.6, rate_ * 0.4) / rate_); }
    void next (double x) noexcept
    {
        amp = std::clamp (x * gain_, -1.6, 1.6); amp -= amp * amp * amp * (4.0 / 27.0) / 2.56; foot_ += low_ * (amp - foot_);
        a_ += high_ * (amp - foot_ - a_); b_ += high_ * (a_ - b_); c_ += high_ * (b_ - c_); band = c_;
        const double r = std::abs (band); peak_ += (r > peak_ ? up_ : down_) * (r - peak_); envelope += near_ * (std::min (1.0, peak_ * 1.15) - envelope);
        if (! trigger && envelope > 0.10) trigger = true; else if (trigger && envelope < 0.05) trigger = false;
        since_ += 1.0; if (band < -0.3 * peak_) armed_ = true;
        if (armed_ && before_ < 0.0 && band >= 0.0)
        {
            armed_ = false; const double part = band / (band - before_ + 1.0e-12), period = since_ - part; since_ = part;
            if (peak_ > 0.02 && period > rate_ / 2000.0 && period < rate_ / 25.0) { last_[0] = last_[1]; last_[1] = last_[2]; last_[2] = period; const double mid = std::max (std::min (last_[0], last_[1]), std::min (std::max (last_[0], last_[1]), last_[2])); if (mid > 0.0) goal_ = 69.0 + 12.0 * std::log2 (rate_ / mid / 440.0); }
        }
        before_ = band; note += near_ * (goal_ - note);
    }
private:
    double rate_ = 48000.0, low_ = 0.0, high_ = 0.1, up_ = 0.1, down_ = 0.01, near_ = 0.01, gain_ = 1.0, foot_ = 0.0, a_ = 0.0, b_ = 0.0, c_ = 0.0, peak_ = 0.0, before_ = 0.0, since_ = 1.0e9, goal_ = 60.0, last_[3] {}; bool armed_ = false;
};

// Back to the rate of the block: a long window over the fast samples, one value for every `times` of them.
class Gather
{
public:
    void prepare (int times)
    {
        times_ = times; half_ = 16 * times; w_.resize ((size_t) half_); past_.assign ((size_t) (4 * half_), 0.0f); double sum = 0.0;
        for (int i = 0; i < half_; ++i) { const double x = i + 0.5, a = kPi * x / times, u = kPi * x / half_, win = 0.35875 + 0.48829 * std::cos (u) + 0.14128 * std::cos (2.0 * u) + 0.01168 * std::cos (3.0 * u), y = std::sin (a) / a * win; w_[(size_t) i] = (float) y; sum += 2.0 * y; }
        for (float& x : w_) x = (float) (x / sum);
        at_ = 0;
    }
    void reset() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); }
    void push (double x) noexcept { const int n = 2 * half_; past_[(size_t) at_] = past_[(size_t) (at_ + n)] = (float) x; if (++at_ == n) at_ = 0; }
    double take() const noexcept
    {
        const float *up = past_.data() + at_ + half_, *down = up - 1, *w = w_.data(); float s[4] {};
        for (int i = 0; i < half_; i += 4) for (int k = 0; k < 4; ++k) s[k] += w[i + k] * (up[i + k] + down[-i - k]);
        return s[0] + s[1] + s[2] + s[3];
    }
private:
    std::vector<float> w_, past_; int at_ = 0, half_ = 16, times_ = 1;
};

class PatchPanel final : public Instrument
{
public:
    void prepare (double sampleRate, int) override
    {
        rate_ = sampleRate; times_ = sampleRate < 60000.0 ? 8 : sampleRate < 120000.0 ? 4 : 2; high_ = rate_ * times_; gather_.prepare (times_); in_.prepare (rate_);
        quick_ = 1.0 - std::exp (-1000.0 / (4.0 * rate_)); hissPole_ = 1.0 - std::exp (-2.0 * kPi * 16000.0 / high_); hissGain_ = 0.8 * std::sqrt ((2.0 - hissPole_) / hissPole_); pole_ = 1.0 - std::exp (-2.0 * kPi * 8.0 / high_); reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        fingers_ = 0; keyGate_ = held_ = pedal_ = again_ = struck_ = false; clock_ = 0; seed_ = 0x1f3a77b5u; hp_.reset(); lp_.reset(); gather_.reset(); in_.reset(); one_ = {}; two_ = {}; first_ = {}; second_ = {}; one_.phase = 0.21; two_.phase = 0.64; mg_ = 0.0; note_ = 57; pitch_ = pitchTwo_ = 57.0; hard_ = 0.8;
        bend_ = bendTo_ = wheel_ = wheelTo_ = press_ = pressTo_ = caught_ = hiss_ = low_ = 0.0; for (double& x : pink_) x = 0.0; for (double& x : from_) x = 0.0; for (double& x : ext_) x = 0.0; clockHigh_ = trigHigh_ = trigOneHigh_ = false; late_ = p_[version] > 0.5f; swap_ = 1.0; wire(); slowThings();
        for (int k = 0; k < kSmooth; ++k) now_[k] = to_[k]; gHp_ = tanOf (now_[sHp]); gLp_ = tanOf (now_[sLp]); vca_ = 0.0; idle_ = true;
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < count_ && std::isfinite (v)) p_[i] = v; }
    double tailSeconds() const noexcept override { return 1.0 + 0.001 * (p_[hold2] + p_[release2]); }

protected:
    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind; const int n = std::min<int> (e.note, 127);
        switch (e.kind)
        {
            case K::on: { const bool fresh = fingers_ == 0; lift (n); if (fingers_ < 128) down_[fingers_++] = n; choose(); if (fresh) { hard_ = e.value; again_ = keyGate_; struck_ = true; } keyGate_ = true; held_ = false; } break;   // the highest key plays, only the first one triggers
            case K::off: lift (n); if (fingers_ > 0) choose(); else if (pedal_) held_ = keyGate_; else keyGate_ = false; break;
            case K::sustain: pedal_ = e.value >= 0.5f; if (! pedal_ && held_) { held_ = false; keyGate_ = false; } break;
            case K::allOff: fingers_ = 0; held_ = keyGate_ = struck_ = false; second_.stop(); break;
            case K::bend: bendTo_ = std::clamp (e.value, -48.0f, 48.0f); break;
            case K::modulation: wheelTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::pressure: case K::keyPressure: case K::breath: pressTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (clock_++ % 16 == 0) { wire(); slowThings(); perKey_.glide (0.08); }
            for (int k = 0; k < kSmooth; ++k) now_[k] += quick_ * (to_[k] - now_[k]);
            bend_ += quick_ * (bendTo_ - bend_); wheel_ += quick_ * (wheelTo_ - wheel_); press_ += quick_ * (pressTo_ - press_);
            if (listens_) in_.next (0.5 * ((double) left[i] + right[i]));
            voltages();
            const bool sounding = second_.value > 0.0 || second_.open() || where_[initialGain] != none || where_[trigBoth] != none;
            const double both = where_[keyBoth] == none ? note_ : asNote (where_[keyBoth]), second = where_[keySecond] == none ? both : asNote (where_[keySecond]);
            pitch_ += glide_ * (both - pitch_); pitchTwo_ += glide_ * (second - pitchTwo_);
            const double wide = where_[totalExt] == none ? from_[mgTriangle] : from_[where_[totalExt]], eg = where_[freqIn] == none ? from_[contour1] : from_[where_[freqIn]];
            const double shift = bend_ + perKey_.bend ((int) note_) + 60.0 * (now_[sFreqMg] * wide + now_[sFreqEg] * eg) + (wheelTaken_ ? 0.0 : wheel_ * wheel_ * 1.2 * from_[mgTriangle]);
            const double dt1 = std::min (0.2, hertz (std::min (150.0, pitch_ + shift + feet1_ + wander_[0])) / high_), dt2 = std::min (0.2, hertz (std::min (150.0, pitchTwo_ + shift + feet2_ + wander_[1])) / high_);
            if (! sounding) { if (! idle_) { idle_ = true; gather_.reset(); vca_ = 0.0; } one_.phase += dt1 * times_; one_.phase -= std::floor (one_.phase); two_.phase += dt2 * times_; two_.phase -= std::floor (two_.phase); for (double& x : ext_) x = 0.0; continue; }
            idle_ = false;

            const double hpTo = tanOf (now_[sHp] + 10.0 * (now_[sHpMg] * wide + now_[sHpEg] * (where_[hpIn] == none ? second_.value : from_[where_[hpIn]])));
            const double lpTo = tanOf (now_[sLp] + 3.0 * perKey_.bright ((int) note_) + 10.0 * (now_[sLpMg] * wide + now_[sLpEg] * (where_[lpIn] == none ? second_.value : from_[where_[lpIn]])));
            const bool lateNow = p_[version] > 0.5f; swap_ = std::clamp (swap_ + (lateNow == late_ ? 1.0 : -1.0) / (0.003 * rate_), 0.0, 1.0); if (swap_ <= 0.0 && lateNow != late_) { late_ = lateNow; hp_.reset(); lp_.reset(); }
            const double vcaTo = std::clamp (second_.value + (where_[initialGain] == none ? 0.0 : std::max (0.0, from_[where_[initialGain]])), 0.0, 1.2) * (touchTaken_ ? 1.0 : 0.5 + 0.5 * hard_) * swap_;
            const double step = 1.0 / times_, hpStep = (hpTo - gHp_) * step, lpStep = (lpTo - gLp_) * step, vStep = (vcaTo - vca_) * step, w = now_[sWidth];
            ext_[0] = ext_[1]; ext_[1] = ext_[2]; ext_[2] = ext_[3]; ext_[3] = where_[filterIn] == none ? 0.0 : 1.5 * from_[where_[filterIn]]; const int a = shape1_, b = shape2_; const bool outside = where_[filterIn] != none;
            for (int s = 0; s < times_; ++s)
            {
                gHp_ += hpStep; gLp_ += lpStep; vca_ += vStep; double x = 0.0;
                if (a == 3) { hiss_ += hissPole_ * (white() - hiss_); x = hissGain_ * hiss_; } else x = a == 0 ? one_.triangle() : a == 1 ? one_.saw (dt1) : 0.85 * (one_.pulse (w, dt1) - (2.0 * w - 1.0));
                const double y = b == 0 ? two_.saw (dt2) : b == 1 ? 0.85 * two_.pulse (0.5, dt2) : b == 2 ? 0.85 * (two_.pulse (0.12, dt2) + 0.76) : 0.85 * one_.pulse (w, dt1) * two_.pulse (0.5, dt2);
                one_.go (dt1); two_.go (dt2); double mix = now_[sLevel1] * x + now_[sLevel2] * y;
                if (outside) { const double t = s * step, p = ext_[0], q = ext_[1], r = ext_[2], u = ext_[3]; mix += q + 0.5 * t * (r - p + t * (2.0 * p - 5.0 * q + 4.0 * r - u + t * (3.0 * (q - r) + u - p))); }
                const double h = hp_.step (mix, now_[sHpPeak], gHp_, true, late_), l = lp_.step (h, now_[sLpPeak], gLp_, false, late_) * vca_;
                low_ += pole_ * (l - low_); gather_.push (l - low_);
            }
            const float y = (float) ((late_ ? 0.36 : 0.6) * gather_.take()); left[i] += y; right[i] += y;
        }
    }

private:
    enum S { sHp, sLp, sHpPeak, sLpPeak, sHpMg, sHpEg, sLpMg, sLpEg, sFreqMg, sFreqEg, sLevel1, sLevel2, sWidth, sSustain, kSmooth };

    void lift (int n) noexcept { for (int i = 0; i < fingers_; ++i) if (down_[i] == n) { std::move (down_ + i + 1, down_ + fingers_, down_ + i); --fingers_; return; } }
    void choose() noexcept { int n = 0; for (int i = 0; i < fingers_; ++i) n = std::max (n, down_[i]); note_ = n; }
    double white() noexcept { seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return (double) seed_ / 2147483648.0 - 1.0; }
    double tanOf (double octave) const noexcept { const double a = kPi * std::clamp (std::exp2 (octave), 8.0, std::min (21000.0, 0.4 * rate_)) / high_, q = a * a; return a * (1.0 + q * (1.0 / 3.0 + q * (2.0 / 15.0 + q * (17.0 / 315.0)))); }
    double asNote (int source) const noexcept { return source == inputPitch ? in_.note : std::clamp (60.0 + 60.0 * from_[source], 0.0, 135.0); } // a volt is an octave
    double at (int place, double normal) const noexcept { return where_[place] == none ? normal : from_[where_[place]]; }

    // Every voltage there is on the panel, 1 standing for 5 V. A cord reads what its source gave one sample earlier.
    void voltages() noexcept
    {
        mg_ += p_[mgRate] / rate_; if (mg_ >= 1.0) mg_ -= 1.0;
        const double rise = std::clamp (p_[mgShape] * 0.01, 0.005, 0.995); from_[mgTriangle] = 0.5 * (mg_ < rise ? 2.0 * mg_ / rise - 1.0 : 1.0 - 2.0 * (mg_ - rise) / (1.0 - rise)); from_[mgPulse] = mg_ < rise ? 1.0 : 0.0;
        const auto high = [this] (int place, bool& was) { const double v = from_[where_[place]]; was = v > (was ? 0.15 : 0.3); return was; };
        const bool gate = where_[trigBoth] == none ? (keyGate_ || struck_) && ! again_ : high (trigBoth, trigHigh_), gateOne = where_[trigFirst] == none ? gate : high (trigFirst, trigOneHigh_); if (! again_) struck_ = false; again_ = false;            // a key counts even if it is let go in the same sample
        first_.next (gateOne); second_.next (gate, now_[sSustain]); from_[contour1] = first_.value - 1.0; from_[contour1Back] = 1.0 - first_.value; from_[contour2Back] = 1.0 - second_.value;
        const double w = white(); pink_[0] += 0.0045 * (w - pink_[0]); pink_[1] += 0.032 * (w - pink_[1]); pink_[2] += 0.22 * (w - pink_[2]); from_[whiteNoise] = 0.5 * w; from_[pinkNoise] = 3.6 * pink_[0] + 1.45 * pink_[1] + 0.62 * pink_[2] + 0.13 * w;
        const bool tick = at (holdClock, from_[mgPulse]) > 0.3; if (tick && ! clockHigh_) caught_ = at (holdSignal, std::clamp (from_[pinkNoise], -0.5, 0.5)); clockHigh_ = tick; from_[sampled] = caught_;
        from_[modAmp] = at (modSignal, from_[mgTriangle]) * std::clamp (where_[modControl] == none ? first_.value : from_[where_[modControl]], 0.0, 1.0);
        from_[wheelOut] = wheel_; from_[velocity] = hard_; from_[pressure] = press_; from_[keyPitch] = (note_ - 60) / 60.0; from_[inputAmp] = in_.amp; from_[inputBand] = in_.band; from_[inputEnvelope] = in_.envelope; from_[inputPitch] = (in_.note - 60.0) / 60.0; from_[inputTrigger] = in_.trigger ? 1.0 : 0.0;
    }

    // Which cord is in which jack. The first one plugged into a jack stays; a jack without one has its normal connection.
    void wire() noexcept
    {
        for (int& x : where_) x = none; listens_ = wheelTaken_ = touchTaken_ = false;
        for (int c = 0; c < 4; ++c) { const int from = index (from1 + 2 * c, sources_ - 1), to = index (to1 + 2 * c, places_ - 1); if (from == none || where_[to] != none) continue; where_[to] = from; listens_ = listens_ || from >= inputAmp; wheelTaken_ = wheelTaken_ || from == wheelOut; touchTaken_ = touchTaken_ || from == velocity; }
        if (! listens_) in_.reset();
    }

    void slowThings() noexcept
    {
        static constexpr double feet[] { -24.0, -12.0, 0.0, 12.0, 24.0 }; const double tick = 16.0 / rate_; for (double& x : wander_) x += -x * tick / 5.0 + std::sqrt (2.0 * tick / 5.0) * loose_ * white();
        if (clock_ <= 1) for (double& x : wander_) x = loose_ * white();
        feet1_ = feet[index (scale1, 3)]; feet2_ = feet[index (scale2, 3) + 1] + p_[pitch2]; shape1_ = index (wave1, 3); shape2_ = index (wave2, 3);
        const auto part = [this] (P i) { return std::clamp (p_[i] * 0.01, 0.0, 1.0); }; const auto pot = [&] (P i) { const double x = part (i); return x * x; };
        to_[sHp] = std::log2 (std::max (p_[hpCut], 20.0f)); to_[sLp] = std::log2 (std::max (p_[lpCut], 20.0f)); to_[sHpPeak] = part (hpPeak); to_[sLpPeak] = part (lpPeak); to_[sHpMg] = pot (hpMg); to_[sHpEg] = pot (hpEg); to_[sLpMg] = pot (lpMg); to_[sLpEg] = pot (lpEg);
        to_[sFreqMg] = pot (freqMg); to_[sFreqEg] = pot (freqEg); to_[sLevel1] = pot (level1); to_[sLevel2] = pot (level2); to_[sWidth] = 0.5 - 0.492 * part (width); to_[sSustain] = part (sustain2);
        first_.set (p_[delay1], p_[attack1], p_[release1], rate_); second_.set (p_[hold2], p_[attack2], p_[decay2], p_[release2], rate_); glide_ = p_[porta] > 0.5f ? 1.0 - std::exp (-3000.0 / (p_[porta] * rate_)) : 1.0; in_.set (std::pow (10.0, p_[inLevel] / 20.0), p_[inHigh]);
    }
    int index (int i, int top) const noexcept { return std::clamp ((int) std::lround (p_[i]), 0, top); }

    double rate_ = 48000.0, high_ = 384000.0, quick_ = 0.01, hissPole_ = 0.1, hissGain_ = 1.0, pole_ = 0.0, glide_ = 1.0; int times_ = 8; float p_[count_] {}; double now_[kSmooth] {}, to_[kSmooth] {}, from_[sources_] {}; int where_[places_] {};
    Vco one_, two_; TwoPole hp_, lp_; FirstContour first_; SecondContour second_; SignalProcessor in_; Gather gather_; double wander_[2] {}, pink_[3] {}, ext_[4] {};
    double mg_ = 0.0, pitch_ = 57.0, pitchTwo_ = 57.0, hard_ = 0.8, bend_ = 0.0, bendTo_ = 0.0, wheel_ = 0.0, wheelTo_ = 0.0, press_ = 0.0, pressTo_ = 0.0, caught_ = 0.0, hiss_ = 0.0, low_ = 0.0, gHp_ = 0.01, gLp_ = 0.01, vca_ = 0.0, swap_ = 1.0, loose_ = 0.022, feet1_ = 0.0, feet2_ = 0.0;
    int down_[128] {}, fingers_ = 0, note_ = 57, shape1_ = 1, shape2_ = 0; bool keyGate_ = false, held_ = false, pedal_ = false, again_ = false, struck_ = false, clockHigh_ = false, trigHigh_ = false, trigOneHigh_ = false, listens_ = false, wheelTaken_ = false, touchTaken_ = false, late_ = false, idle_ = true; unsigned clock_ = 0, seed_ = 1;
};
} // namespace

void addPatchPanel (mr::Registry& r)
{
    const auto percent = [] (const char* id, const char* name, float def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::percent; s.min = 0.0f; s.max = 100.0f; s.def = def; return s; };
    const auto time = [] (const char* id, const char* name, float lo, float hi, float def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::milliseconds; s.min = lo; s.max = hi; s.def = def; s.skew = 0.25f; return s; };
    const auto pick = [] (const std::string& id, const std::string& name, std::vector<std::string> c, int def) { ParamSpec s; s.id = id; s.name = name; s.unit = Unit::choice; s.min = 0.0f; s.max = (float) c.size() - 1.0f; s.def = (float) def; s.choices = std::move (c); return s; };
    const auto plain = [] (const char* id, const char* name, Unit u, float lo, float hi, float def, float skew = 1.0f) { ParamSpec s; s.id = id; s.name = name; s.unit = u; s.min = lo; s.max = hi; s.def = def; s.skew = skew; return s; };
    const std::vector<std::string> sources { "No cord", "Generator, triangle", "Generator, pulse", "Contour 1", "Contour 1 reversed", "Contour 2 reversed", "Pink noise", "White noise", "Sample and hold", "Modulation amplifier", "Wheel", "Key velocity", "Pressure or breath", "Key pitch", "Input, amplified", "Input, band", "Input, envelope", "Input, pitch", "Input, trigger" },
        places { "Total (all MG dials)", "Pitch (EG1 dial)", "High-pass cutoff (EG2 dial)", "Low-pass cutoff (EG2 dial)", "Key pitch, both oscillators", "Key pitch, oscillator 2", "Loudness", "Filter input", "Sample and hold, signal", "Sample and hold, clock", "Modulation amplifier, signal", "Modulation amplifier, control", "Trigger, both contours", "Trigger, contour 1" };

    EffectDef d; d.info.id = "synth.patch-panel"; d.info.name = "Loose Cables"; d.info.category = "Instrument"; d.info.reference = "Korg MS-20"; d.info.method = Method::behavioural; d.info.instrument = true;
    d.info.note = "One voice through a high-pass and a low-pass that whistle and distort, each solved from the published analysis of its early and its late circuit, with four cords that replace the fixed wiring and a listener for the sound that comes in. Levels, dial tapers and the resistances' reach are estimates; a wheel without a cord adds vibrato, which the original leaves open.";
    d.info.params = {
        pick ("filter", "Filter circuit", { "Early", "Late" }, 0), plain ("lp_cutoff", "Low-pass cutoff", Unit::hertz, 50.0f, 15000.0f, 900.0f, 0.3f), percent ("lp_peak", "Low-pass peak", 45.0f), percent ("lp_mg", "Low-pass from MG / total", 0.0f), percent ("lp_eg", "Low-pass from EG2", 45.0f),
        plain ("hp_cutoff", "High-pass cutoff", Unit::hertz, 50.0f, 15000.0f, 50.0f, 0.3f), percent ("hp_peak", "High-pass peak", 20.0f), percent ("hp_mg", "High-pass from MG / total", 0.0f), percent ("hp_eg", "High-pass from EG2", 0.0f),
        pick ("vco1_wave", "VCO 1 wave", { "Triangle", "Sawtooth", "Pulse", "White noise" }, 1), percent ("vco1_width", "VCO 1 pulse width, 1:1 to 1:inf", 20.0f), pick ("vco1_scale", "VCO 1 scale", { "32'", "16'", "8'", "4'" }, 2),
        pick ("vco2_wave", "VCO 2 wave", { "Sawtooth", "Square", "Narrow pulse", "Ring" }, 1), plain ("vco2_pitch", "VCO 2 pitch", Unit::semitones, -12.0f, 12.0f, 0.05f), pick ("vco2_scale", "VCO 2 scale", { "16'", "8'", "4'", "2'" }, 1),
        time ("portamento", "Portamento", 0.0f, 10000.0f, 0.0f), percent ("freq_mg", "Pitch from MG / total", 0.0f), percent ("freq_eg1", "Pitch from EG1", 0.0f), percent ("vco1_level", "VCO 1 level", 80.0f), percent ("vco2_level", "VCO 2 level", 65.0f),
        percent ("mg_shape", "Generator shape, falling to rising", 50.0f), plain ("mg_rate", "Generator frequency", Unit::hertz, 0.1f, 20.0f, 5.0f, 0.4f), time ("eg1_delay", "EG1 delay", 0.0f, 10000.0f, 0.0f), time ("eg1_attack", "EG1 attack", 1.0f, 10000.0f, 200.0f), time ("eg1_release", "EG1 release", 1.0f, 10000.0f, 200.0f),
        time ("eg2_hold", "EG2 hold", 0.0f, 20000.0f, 0.0f), time ("eg2_attack", "EG2 attack", 1.0f, 10000.0f, 2.0f), time ("eg2_decay", "EG2 decay", 3.0f, 10000.0f, 700.0f), percent ("eg2_sustain", "EG2 sustain", 55.0f), time ("eg2_release", "EG2 release", 3.0f, 10000.0f, 180.0f),
        plain ("in_level", "Input level", Unit::decibel, -20.0f, 40.0f, 18.0f), plain ("in_highcut", "Input high cut", Unit::hertz, 100.0f, 5000.0f, 700.0f, 0.4f) };
    static constexpr int usual[] { totalExt, lpIn, initialGain, filterIn };
    for (int c = 0; c < 4; ++c) { const std::string n = std::to_string (c + 1); d.info.params.push_back (pick ("cord" + n + "_from", "Cord " + n + " from", sources, none)); d.info.params.push_back (pick ("cord" + n + "_to", "Cord " + n + " to", places, usual[c])); }
    d.create = [] { return std::make_unique<PatchPanel>(); }; r.add (std::move (d));
}
} // namespace mr::synth
