// Eight organ-like voices in four pairs that bend each other in a ring, two delay lines on one clock each that feed one
// another, and a distortion behind it all whose output can go back to the voices. Keys touch the voices; they do not
// play notes unless asked to. The voices run at four times the host rate (twice above 50 kHz).
#include "Instrument.h"
#include "../../core/Dsp.h"

namespace mr::synth
{
namespace
{
constexpr double kTau = 6.283185307179586;
inline double soft (double x, double top) noexcept { return x * top / std::sqrt (top * top + x * x); }                // never past `top`

// Triangle to square: the triangle is driven against two walls. Mean between two samples, so the corners stay clean.
class Generator
{
public:
    double phase = 0.0;
    double next (double turns, double push) noexcept
    {
        phase += turns; phase -= std::floor (phase);
        const double x = push * (phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0), a = area (x), d = x - was_;
        const double y = std::abs (d) > 1.0e-6 ? (a - area_) / d : std::clamp (0.5 * (x + was_), -1.0, 1.0); was_ = x; area_ = a; return y;
    }
private:
    static double area (double x) noexcept { const double m = std::abs (x); return m < 1.0 ? 0.5 * x * x : m - 0.5; }
    double was_ = 0.0, area_ = 0.0;
};

// Two square waves, added or multiplied. Linked, the first one speeds the second one up and slows it down.
class HyperLfo
{
public:
    double sum = 0.0, both = 0.0, slopes = 0.0;                                                                        // 0..1, 0..1, -1..1
    void reset() noexcept { a_ = 0.0; b_ = 0.13; sum = both = slopes = 0.0; }
    void next (double a, double b, bool linked) noexcept                                                               // turns a sample
    {
        a_ += a; a_ -= std::floor (a_); const bool up = a_ < 0.5; b_ += linked ? b * (up ? 1.6 : 0.6) : b; b_ -= std::floor (b_); const bool on = b_ < 0.5;
        sum = 0.5 * (up + on); both = up && on ? 1.0 : 0.0; slopes = 1.0 - std::abs (2.0 * a_ - 1.0) * 2.0 * 0.5 - std::abs (2.0 * b_ - 1.0) * 2.0 * 0.5;
    }
private:
    double a_ = 0.0, b_ = 0.13;
};

// A line of buckets: as long in steps as ever, and the clock decides how long that takes. What is on its way when the
// clock changes comes out at another pitch. The clock's own past is kept beside the sound, so nothing drifts.
class ClockedLine
{
public:
    void prepare (double samples) { size_t n = 16; while ((double) n < samples + 16.0) n <<= 1; sound_.assign (n, 0.0f); clock_.assign (n, 0.0); mask_ = n - 1; reset(); }
    void reset() noexcept { from_ = write_ + 1; read_ = from_; }                                                       // what is older counts as silence
    double process (double x, double delay) noexcept
    {
        ++write_; now_ += 1.0 / std::clamp (delay, 4.0, (double) mask_ - 16.0); sound_[write_ & mask_] = (float) x; clock_[write_ & mask_] = now_;
        const double due = now_ - 1.0; if (write_ - from_ < 4 || clock_[read_ & mask_] > due) return 0.0;
        if (write_ - read_ > mask_ - 4) read_ = write_ - mask_ + 4;
        while (read_ + 3 < write_ && clock_[(read_ + 1) & mask_] <= due) ++read_;
        const double c0 = clock_[read_ & mask_], c1 = clock_[(read_ + 1) & mask_], f = std::clamp ((due - c0) / std::max (c1 - c0, 1.0e-12), 0.0, 1.0);
        const double a = read_ > from_ ? sound_[(read_ - 1) & mask_] : 0.0, b = sound_[read_ & mask_], c = sound_[(read_ + 1) & mask_], d = sound_[(read_ + 2) & mask_];
        const double k1 = 0.5 * (c - a), k2 = a - 2.5 * b + 2.0 * c - 0.5 * d, k3 = 0.5 * (d - a) + 1.5 * (b - c); return ((k3 * f + k2) * f + k1) * f + b;
    }
private:
    std::vector<float> sound_ = std::vector<float> (16); std::vector<double> clock_ = std::vector<double> (16); size_t mask_ = 15, write_ = 16, read_ = 17, from_ = 17; double now_ = 0.0;
};

constexpr double kLowest[8] { 36, 36, 48, 48, 48, 48, 60, 60 };                       // two bass voices, four in the middle, two twice as high as those
constexpr double kLetGo[8] { 2.90, 2.68, 3.14, 2.81, 3.22, 2.60, 3.02, 2.75 };        // seconds: about twenty until a voice is gone, each a little different
constexpr double kShake[8] { 4.3, 5.9, 5.1, 6.7, 4.8, 6.2, 5.5, 7.1 };                // eight vibratos of their own
constexpr double kHertz = 3000.0;                                                     // what a full pair moves another one by at Mod 10, the same for low and high voices

class EightDrones final : public Instrument
{
public:
    enum Param { keys, hold, pitch = hold + 2, tune = pitch + 2, sharp = tune + 8, mod = sharp + 4, source = mod + 4, fast = source + 4, ring, total, vibrato, lfoA, lfoB, lfoMode, time, delayMod = time + 2, delaySource, feedback, delayMix, drive, driveMix, kCount };
    double tailSeconds() const noexcept override { return 30.0; }
    int numReadouts() const noexcept override { return 8; }
    const char* readoutName (int i) const noexcept override { static constexpr const char* n[8] { "1", "2", "3", "4", "5", "6", "7", "8" }; return n[i & 7]; }
    float readout (int i) const noexcept override { return shown_[(size_t) (i & 7)].load (std::memory_order_relaxed); }        // how far each voice is open, 0..1

    void prepare (double rate, int) override
    {
        fs_ = rate; over_ = rate < 50000.0 ? 4 : 2; for (auto& l : line_) l.prepare (rate * kLongest * 1.6 + 64.0);
        near_ = 1.0 - std::exp (-1.0 / (0.012 * rate)); slide_ = 1.0 - std::exp (-1.0 / (0.03 * rate)); slew_ = 1.0 - std::exp (-1.0 / (0.002 * rate)); for (auto& h : high_) h.set (rate, 45.0);
        for (int s = 0; s < 2; ++s) { squash_[s].setFactor (rate < 50000.0 ? 4 : 2); under_[s].set (rate, 38.0); above_[s].set (rate, 6500.0); warm_[s].lowShelf (rate, 110.0, 0.7, 2.5); dull_[s].highShelf (rate, 5000.0, 0.7, -3.0); }
        reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (size_t k = 0; k < 8; ++k) { auto& v = voice_[k]; v = {}; v.wave.phase = 0.119 * (double) k; v.shake = 0.37 * (double) k - std::floor (0.37 * (double) k); shown_[k].store (0.0f, std::memory_order_relaxed); }
        letAll(); awake_ = running_ = false; pedal_ = false; bend_ = wheel_ = press_ = 0.0f; moved_ = movedTo_ = 0.0; dice_ = dsp::Noise (0xA37C11u); lfo_.reset(); d1_.reset(); d2_.reset(); fresh_ = true; quiet();
    }
    void setParameter (int i, float v) noexcept override
    {
        if (i < 0 || i >= kCount) return;
        if (i == keys && std::lround (v) != std::lround (p_[(size_t) i])) letAll();
        p_[(size_t) i] = v; if ((i == hold || i == hold + 1) && v > 0.0f && awake_) running_ = true;
    }

protected:
    struct Voice { Generator wave; int downs = 0; bool pedal = false, tuned = false; float hard = 0.8f, press = 0.0f; double key = 60.0, note = 48.0, e = 0.0, floor = 0.0, level = 0.0, out = 0.0, shake = 0.0, drift = 0.0, driftTo = 0.0; bool touched() const noexcept { return downs > 0 || pedal; } };
    static constexpr double kLongest = 1.5;                                           // seconds
    int chosen (int i) const noexcept { return (int) std::lround (p_[(size_t) i]); }
    double get (int i) const noexcept { return p_[(size_t) i]; }
    double own (int v) const noexcept { return kLowest[v] + get (tune + v) + get (pitch + v / 4); }
    bool quick (int v) const noexcept { const int f = chosen (fast); return f == 3 || f == 1 + v / 4; }
    void letAll() noexcept { held_.clear(); touches_.fill (-1); for (auto& v : voice_) { v.downs = 0; v.pedal = false; } }

    KeyTouch perKey_; int struck_[8] { -1, -1, -1, -1, -1, -1, -1, -1 };      // the key that each voice was touched with last
    void event (const NoteEvent& n) noexcept override
    {
        perKey_.event (n);
        using K = NoteEvent::Kind;
        switch (n.kind)
        {
            case K::on: if (n.value > 0.0f) { touch (n.note & 127, n.value); if (const int v = touches_[(size_t) (n.note & 127)]; v >= 0) struck_[v] = n.note & 127; } else let (n.note & 127); break;
            case K::off: let (n.note & 127); break;
            case K::bend: bend_ = n.value; break;
            case K::pressure: case K::breath: press_ = n.value; break;
            case K::keyPressure: if (const int v = touches_[n.note & 127]; v >= 0) voice_[(size_t) v].press = n.value; break;
            case K::modulation: wheel_ = n.value; break;
            case K::sustain: pedal_ = n.value >= 0.5f; if (! pedal_) for (auto& v : voice_) v.pedal = false; break;
            case K::allOff: letAll(); press_ = 0.0f; awake_ = false; break;
            default: break;
        }
    }
    void touch (int key, float hard) noexcept
    {
        if (! running_) { quiet(); fresh_ = true; } awake_ = running_ = true;
        const int how = chosen (keys);
        if (how == 3) { held_.on (key, hard); movedTo_ = key - 60; for (auto& v : voice_) { v.downs = 1; v.pedal = false; v.hard = hard; v.press = 0.0f; v.tuned = false; } return; }
        movedTo_ = 0.0; int best = touches_[(size_t) key];
        if (best < 0)
        {
            if (how == 1) { static constexpr int white[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 }; best = (white[key % 12] + 7 * (key / 12 - 4) + 8 * 7) % 8; }      // the C below middle C is the first
            else
            {
                double least = 1.0e9; for (int k = 0; k < 8; ++k) { const auto& v = voice_[(size_t) k]; double far = std::abs ((how == 2 && v.tuned && v.key == key ? v.key : own (k)) - key) + (v.touched() ? 1000.0 : 0.0); if (how == 2) far += 24.0 * v.e - (v.tuned && v.key == key ? 30.0 : 0.0); if (far < least) { least = far; best = k; } }
            }
            touches_[(size_t) key] = best; ++voice_[(size_t) best].downs;
        }
        auto& v = voice_[(size_t) best]; v.hard = hard; v.press = 0.0f; v.pedal = false; v.tuned = how == 2; v.key = key; if (v.level < 0.002) v.note = aim (best);
    }
    void let (int key) noexcept
    {
        if (chosen (keys) == 3) { if (held_.count() == 0) return; held_.off (key); if (held_.any()) movedTo_ = held_.last() - 60; else for (auto& v : voice_) { v.downs = 0; v.pedal = pedal_; } return; }
        const int k = touches_[(size_t) key]; if (k < 0) return; touches_[(size_t) key] = -1; auto& v = voice_[(size_t) k]; if (v.downs > 0 && --v.downs == 0) v.pedal = pedal_;
    }
    double aim (int k) const noexcept { const auto& v = voice_[(size_t) k]; return v.tuned ? v.key : own (k); }
    void quiet() noexcept { for (auto& l : line_) l.reset(); for (int s = 0; s < 2; ++s) { squash_[s].reset(); under_[s].reset(); above_[s].reset(); warm_[s].reset(); dull_[s].reset(); back_[s] = loud_[s] = was_[s] = 0.0; high_[s].reset(); round_[s][0] = round_[s][1] = 0.0; } fed_ = fedWas_ = 0.0; still_ = 0; life_ = 0.0; }

    void render (float* l, float* r, int n) noexcept override
    {
        if (! running_) return;
        targets(); if (fresh_) { s_ = t_; fresh_ = false; moved_ = movedTo_; for (int k = 0; k < 8; ++k) if (auto& v = voice_[(size_t) k]; v.level < 0.002) v.note = aim (k); }
        const double tick = 1.0 / (fs_ * over_), part = 1.0 / over_; const int mode = chosen (lfoMode), late = chosen (delaySource); const bool linked = mode >= 2, both = mode % 2 == 1;
        const double come = 1.0 - std::exp (-1.0 / (0.004 * fs_)), go = 1.0 - std::exp (-1.0 / (0.2 * fs_)), wander = 1.0 - std::exp (-1.0 / (0.7 * fs_));
        std::array<double, 8> gone; for (int k = 0; k < 8; ++k) gone[(size_t) k] = std::exp (-1.0 / ((! awake_ ? 0.12 : quick (k) ? 0.10 : kLetGo[k]) * fs_));
        for (int i = 0; i < n; ++i)
        {
            perKey_.next (fs_);
            for (size_t k = 0; k < s_.size(); ++k) s_[k] += near_ * (t_[k] - s_[k]);
            moved_ += slide_ * (movedTo_ - moved_); life_ += (awake_ ? come : go) * ((awake_ ? 1.0 : 0.0) - life_); if (--stroll_ <= 0) { stroll_ = (int) (0.9 * fs_); for (auto& v : voice_) v.driftTo = 0.03 * dice_.next(); }
            lfo_.next (get (lfoA) / fs_, get (lfoB) / fs_, linked); slewed_ += slew_ * ((both ? lfo_.both : lfo_.sum) - slewed_); chopped_ += 0.4 * slew_ * (2.0 * lfo_.both - 1.0 - chopped_);

            // The hands, and where each voice is
            double inc[8], push[8], from[8], by[8], top = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                auto& v = voice_[(size_t) k]; const double floor = s_[(size_t) (sFloor + k)] * (awake_ ? 1.0 : 0.0);
                if (v.touched()) { double p = v.hard + (1.0f - v.hard) * std::max (press_, v.press); if (quick (k)) p -= 0.1 * (1.0 - p); p = std::max (p, 0.02); const double light = 1.0 - p; v.e += (p - v.e) / ((0.02 + 0.9 * light * light) * fs_); }
                else { v.e *= gone[(size_t) k]; if (v.e < 1.0e-6) v.e = 0.0; }
                v.floor += slew_ * 0.1 * (floor - v.floor); from[k] = v.level; v.level = std::max (v.e, v.floor); by[k] = (v.level - from[k]) * part; top = std::max (top, v.level);
                v.shake += kShake[k] / fs_; v.shake -= std::floor (v.shake); v.drift += wander * (v.driftTo - v.drift); v.note += slide_ * (aim (k) - v.note);
                const double q = v.shake < 0.5 ? 4.0 * v.shake - 1.0 : 3.0 - 4.0 * v.shake, wave = q * (1.5 - 0.5 * q * q), light = 1.0 - v.level;                                                        // nearly a sine
                const double hz = 440.0 * std::exp2 ((v.note + moved_ + bend_ + perKey_.bend (struck_[k]) + v.drift + s_[sShake] * wave - 0.16 * light * light - 69.0) * (1.0 / 12.0));                                                // a voice that is barely open hangs a little low
                inc[k] = std::min (hz, 0.2 * fs_) * tick; const double edge = std::clamp (s_[(size_t) (sSharp + k / 2)] + 0.5 * perKey_.bright (struck_[k]), 0.0, 1.0) * (0.45 + 0.55 * v.level); push[k] = 1.0 + 39.0 * edge * edge * edge;
            }
            const double slow = 1.4 * slewed_, loose = 0.15; double bus[4] {};
            for (int o = 0; o < over_; ++o)
            {
                double pair[4], bend[4]; for (int q = 0; q < 4; ++q) pair[q] = voice_[(size_t) (2 * q)].out + voice_[(size_t) (2 * q + 1)].out;
                const double loop = s_[sRing], out = fedWas_ + (o + 1) * part * (fed_ - fedWas_), outer = slow + s_[sTotal] * (2.5 * out - slow);
                const double by12 = pair[1] + loop * (pair[3] - pair[1]), by56 = pair[3] + loop * (pair[1] - pair[3]);                                                                               // two loops: 12 with 34, 56 with 78. One: 12 to 34 to 56 to 78 to 12
                const double voices[4] { by12, pair[0], by56, pair[2] };
                for (int q = 0; q < 4; ++q) bend[q] = s_[(size_t) (sMod + q)] * kHertz * tick * (s_[(size_t) (sInner + q)] * voices[q] + s_[(size_t) (sOuter + q)] * outer);
                double sum = 0.0;
                for (int k = 0; k < 8; ++k)
                {
                    auto& v = voice_[(size_t) k]; const double level = from[k] + (o + 1) * by[k]; if (level <= 0.0) { v.out = 0.0; continue; }
                    const double y = v.wave.next (std::clamp (inc[k] + bend[k / 2], 0.0, 0.24), push[k]); v.out = level * (y + loose); sum += level * y * (1.0 - 0.32 * s_[(size_t) (sSharp + k / 2)]);         // it can be held back until it stands, never pushed through zero
                }
                bus[o] = soft (0.15 * sum, 0.9);
            }
            if (over_ == 4) { bus[0] = d2_.down (bus[0], bus[1]); bus[1] = d2_.down (bus[2], bus[3]); }
            const double dry = d1_.down (bus[0], bus[1]);

            // Two lines, each fed by the other one more than by itself
            double tap[2]; const double turn = late == 1 ? lfo_.slopes : chopped_;
            for (int s = 0; s < 2; ++s)
            {
                const double loop = soft (s_[sFeedback] * (0.3 * back_[s] + 0.7 * back_[1 - s]), 0.35), in = life_ * (dry + high_[s].high (loop)); loud_[s] += slew_ * (std::abs (in) - loud_[s]);
                const double seconds = std::exp2 (s_[(size_t) (sTime + s)]), hiss = (0.004 + 0.03 * seconds * seconds / (kLongest * kLongest)) * loud_[s] * dice_.next();
                const double by2 = (late == 0 ? soft (3.0 * was_[s], 1.0) : turn) * (s == 0 ? 0.5 : -0.5) * s_[sDelayMod];
                double y = line_[s].process (in + hiss, seconds * fs_ * (1.0 + by2));
                const double c = s_[(size_t) (sDark + s)]; round_[s][0] += c * (y - round_[s][0]); round_[s][1] += c * (round_[s][0] - round_[s][1]); y = round_[s][1]; tap[s] = back_[s] = y; was_[s] += 0.25 * (y - was_[s]);
            }
            const double clean = std::min (1.0, 2.0 - 2.0 * s_[sDelayMix]), wet = std::min (1.0, 2.0 * s_[sDelayMix]), gain = s_[sDrive]; double side[2] { clean * dry + wet * (0.8 * tap[0] + 0.35 * tap[1]), clean * dry + wet * (0.35 * tap[0] + 0.8 * tap[1]) };
            for (int s = 0; s < 2; ++s)
            {
                if (s_[sDriveMix] > 1.0e-4)
                {
                    double& last = driven_[s]; const double x = under_[s].high (side[s]) * gain;
                    const double y = squash_[s].process (x, [&last] (double u) { u += 0.12; const double y1 = (u + last) / (std::sqrt (1.0 + u * u) + std::sqrt (1.0 + last * last)); last = u; return y1; });                        // the mean of u / sqrt (1 + u u) between two samples, exactly
                    side[s] += s_[sDriveMix] * (0.3 * above_[s].low (y - 0.119) - side[s]);
                }
                side[s] = life_ * soft (dull_[s].process (warm_[s].process (side[s])), 1.6);
            }
            l[i] += (float) side[0]; r[i] += (float) side[1]; fedWas_ = fed_; fed_ = 0.5 * (side[0] + side[1]);

            // Nobody touches it and nothing is on its way any more: rest until the next key
            const bool silent = top <= 2.0e-5 && std::abs (tap[0]) + std::abs (tap[1]) + std::abs (dry) < 4.0e-6; still_ = silent ? still_ + 1 : 0;
            if ((! awake_ && life_ < 1.0e-6) || still_ > (int) (2.6 * fs_)) { running_ = false; quiet(); for (auto& v : voice_) { v.e = v.floor = v.level = v.out = 0.0; } break; }
        }
        for (size_t k = 0; k < 8; ++k) shown_[k].store ((float) voice_[k].level, std::memory_order_relaxed);
    }

private:
    enum Smooth { sFloor, sSharp = sFloor + 8, sMod = sSharp + 4, sInner = sMod + 4, sOuter = sInner + 4, sRing = sOuter + 4, sTotal, sShake, sTime, sDark = sTime + 2, sDelayMod = sDark + 2, sFeedback, sDelayMix, sDrive, sDriveMix, kSmooth };
    void targets() noexcept
    {
        for (int k = 0; k < 8; ++k) { const double h = 0.1 * get (hold + k / 4); t_[(size_t) (sFloor + k)] = quick (k) ? std::max (0.0, h - 0.65) / 0.35 : h; }                                 // fast voices come in late: at about two o'clock
        for (int q = 0; q < 4; ++q) { const double m = 0.1 * get (mod + q); const int from = chosen (source + q); t_[(size_t) (sSharp + q)] = 0.1 * get (sharp + q); t_[(size_t) (sMod + q)] = m * m; t_[(size_t) (sInner + q)] = from == 0; t_[(size_t) (sOuter + q)] = from == 2 ? 0.5 : 0.0; }
        t_[sRing] = chosen (ring); t_[sTotal] = chosen (total); t_[sShake] = 0.2 * chosen (vibrato) + 0.6 * wheel_; for (int s = 0; s < 2; ++s) { const double sec = 0.001 * get (time + s); t_[(size_t) (sTime + s)] = std::log2 (sec); t_[(size_t) (sDark + s)] = 1.0 - std::exp (-kTau * std::clamp (4800.0 * std::sqrt (0.3 / sec), 2600.0, 9000.0) / fs_); }
        t_[sDelayMod] = 0.1 * get (delayMod); t_[sFeedback] = 0.19 * get (feedback); t_[sDelayMix] = 0.1 * get (delayMix); t_[sDrive] = 2.0 * std::pow (10.0, 0.21 * get (drive)); t_[sDriveMix] = 0.1 * get (driveMix);
    }
    std::array<float, kCount> p_ {}; std::array<double, kSmooth> s_ {}, t_ {}; std::array<Voice, 8> voice_; std::array<int, 128> touches_ {}; Keys held_; HyperLfo lfo_; std::array<ClockedLine, 2> line_; dsp::Noise dice_;
    dsp::HalfBand<12> d1_ { 0.02 }; dsp::HalfBand<5> d2_ { 0.13 }; dsp::Oversampler squash_[2]; dsp::OnePole high_[2], under_[2], above_[2]; dsp::Biquad warm_[2], dull_[2]; std::array<std::atomic<float>, 8> shown_ {};
    double fs_ = 48000.0, near_ = 0.002, slide_ = 0.001, slew_ = 0.01, moved_ = 0.0, movedTo_ = 0.0, life_ = 0.0, slewed_ = 0.0, chopped_ = 0.0, fed_ = 0.0, fedWas_ = 0.0, back_[2] {}, loud_[2] {}, was_[2] {}, round_[2][2] {}, driven_[2] {};
    int over_ = 4, stroll_ = 0, still_ = 0; bool pedal_ = false, awake_ = false, running_ = false, fresh_ = true; float bend_ = 0, wheel_ = 0, press_ = 0;
};

ParamSpec ten (const std::string& id, const std::string& name, float def) { return { id, name, mr::Unit::none, 0.0f, 10.0f, def }; }
ParamSpec pick (const std::string& id, const std::string& name, std::vector<std::string> what, int def) { ParamSpec p { id, name, mr::Unit::choice, 0.0f, (float) what.size() - 1.0f, (float) def }; p.choices = std::move (what); return p; }
ParamSpec halves (const std::string& id, const std::string& name, float lo, float hi, float def) { return { id, name, mr::Unit::semitones, lo, hi, def }; }
} // namespace

void addEightDrones (Registry& r)
{
    EffectInfo i; i.id = "synth.eight-drones"; i.name = "Eight Drones"; i.category = "Instrument"; i.reference = "SOMA LYRA-8"; i.method = Method::behavioural; i.instrument = true;
    i.note = "Eight voices in four pairs, their ring of modulation, hold, hyper LFO, two delay lines and distortion follow the controls and routings of the published manual. Ranges the manual does not name, the depth of modulation and all curves are our own, "
             "and one Mod dial moves both delay lines against each other. Keys touch the voice that is nearest, count out the eight sensors, tune a voice to the key, or move all eight; Hold works from the first key until all notes are off.";
    const char* pairs[4] { "1 2", "3 4", "5 6", "7 8" }; const char* ids[4] { "12", "34", "56", "78" }; const float tuned[8] { 2, 9, 2, 5, 9, 12, 4, 9 }, edges[4] { 2.5f, 2, 1.5f, 1 }, depth[4] { 2, 2.5f, 2.5f, 2 };
    i.params.push_back (pick ("keys", "Keys", { "Nearest Voice", "Eight Sensors", "Tune to Keys", "Transpose All" }, 0)); i.params.push_back (ten ("hold1", "Hold 1 to 4", 0.0f)); i.params.push_back (ten ("hold2", "Hold 5 to 8", 0.0f));
    i.params.push_back (halves ("pitch1", "Pitch 1 to 4", -24, 12, 0)); i.params.push_back (halves ("pitch2", "Pitch 5 to 8", -24, 12, 0));
    for (int k = 0; k < 8; ++k) i.params.push_back (halves ("tune" + std::to_string (k + 1), "Tune " + std::to_string (k + 1), -24, 24, tuned[k]));
    for (int q = 0; q < 4; ++q) i.params.push_back (ten (std::string ("sharp") + ids[q], std::string ("Sharp ") + pairs[q], edges[q]));
    for (int q = 0; q < 4; ++q) i.params.push_back (ten (std::string ("mod") + ids[q], std::string ("Mod ") + pairs[q], depth[q]));
    for (int q = 0; q < 4; ++q) i.params.push_back (pick (std::string ("source") + ids[q], std::string ("Mod Source ") + pairs[q], { "Voices", "Off", "LFO" }, 0));
    i.params.push_back (pick ("fast", "Fast", { "Off", "Voices 1 to 4", "Voices 5 to 8", "All" }, 0)); i.params.push_back (pick ("structure", "FM Structure", { "Two Loops", "One Loop" }, 1));
    i.params.push_back ({ "totalfb", "Total Feedback", mr::Unit::onOff, 0.0f, 1.0f, 0.0f }); i.params.push_back ({ "vibrato", "Vibrato", mr::Unit::onOff, 0.0f, 1.0f, 0.0f });
    i.params.push_back ({ "freqa", "LFO Freq A", mr::Unit::hertz, 0.03f, 40.0f, 0.37f, 0.3f }); i.params.push_back ({ "freqb", "LFO Freq B", mr::Unit::hertz, 0.03f, 40.0f, 1.9f, 0.3f }); i.params.push_back (pick ("lfomode", "LFO Mode", { "Or", "And", "Or, Linked", "And, Linked" }, 0));
    i.params.push_back ({ "time1", "Delay Time 1", mr::Unit::milliseconds, 8.0f, 1500.0f, 290.0f, 0.35f }); i.params.push_back ({ "time2", "Delay Time 2", mr::Unit::milliseconds, 8.0f, 1500.0f, 470.0f, 0.35f });
    i.params.push_back (ten ("delaymod", "Delay Mod", 1.0f)); i.params.push_back (pick ("delaysource", "Delay Mod Source", { "Self", "LFO Triangle", "LFO Square" }, 1)); i.params.push_back (ten ("feedback", "Delay Feedback", 3.5f)); i.params.push_back (ten ("delaymix", "Delay Mix", 3.0f));
    i.params.push_back (ten ("drive", "Drive", 3.0f)); i.params.push_back (ten ("drivemix", "Distortion Mix", 1.5f));
    for (const size_t k : { (size_t) EightDrones::lfoA, (size_t) EightDrones::lfoB, (size_t) EightDrones::time, (size_t) EightDrones::time + 1 }) i.params[k].tempoSync = true;
    r.add ({ i, [def = i.params] { auto e = std::make_unique<EightDrones>(); for (size_t k = 0; k < def.size(); ++k) e->setParameter ((int) k, def[k].def); return e; } });
}
} // namespace mr::synth
