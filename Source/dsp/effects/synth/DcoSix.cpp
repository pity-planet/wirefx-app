// Six voices with one oscillator each whose cycles are counted from a crystal, one envelope for filter and amplifier,
// and a stereo chorus of two bucket-brigade lines that belongs to the sound: after the Roland JUNO-106. Written from
// published facts (Roland's data sheet, articles about the oscillator and the filter); no code, sounds or tables of the
// original or of other programs.
#include "Instrument.h"
#include "../../core/Dsp.h"

namespace mr::synth
{
namespace
{
constexpr int kVoices = 6, kTick = 16;             // samples between two looks at the controls

enum Param
{
    frequency, resonance, envelope, polarity, filterLfo, follow,
    lfoRate, lfoDelay,
    range, pitchLfo, pwm, pwmBy, pulse, saw, sub, noise,
    highPass, amplifier, level, attack, decay, sustain, release,
    chorus, chorusNoise, assign, portamento, benderFilter, velocity, kParams
};

// The tone generator of a voice. A counter divides the crystal's clock by a whole number; where it runs out the ramp
// falls back, the flip-flop of the sub oscillator turns over and the counter takes its next number, not before. The
// pulse is the ramp compared with a voltage. So ramp, pulse and sub cannot drift apart, and no voice is ever out of tune
// by more than the rounding. Edges are smoothed by a cubic B-spline over four samples at twice the host's rate.
class Generator
{
public:
    static constexpr double kClock = 2.0e6;                                     // of the crystal's 8 MHz, at 8'; ours: which part of it
    static double count (double hz) noexcept { return std::clamp (std::round (kClock / hz), 8.0, 65535.0); }
    void clear (double phase, bool up) noexcept { a_.fill (0.0f); at_ = phase; up_ = up; high_ = true; }
    void number (double n, double feet, double rate) noexcept { next_ = kClock * feet / (n * rate); if (step_ <= 0.0) step_ = next_; }
    void hurry() noexcept { step_ = next_; }                                    // only for a voice that was silent
    double step() const noexcept { return step_; }
    float next (float ramp, float square, float under, float width) noexcept
    {
        at_ += step_;
        if (high_ && at_ >= width) { edge (-2.0f * square, (at_ - width) / step_); high_ = false; }
        if (at_ >= 1.0)
        {
            const double ago = (at_ - 1.0) / step_; step_ = next_; at_ = ago * step_; up_ = ! up_;
            edge (-2.0f * ramp + (high_ ? 0.0f : 2.0f * square) + (up_ ? 2.0f : -2.0f) * under, ago); high_ = true;
            if (at_ >= width) { edge (-2.0f * square, (at_ - width) / step_); high_ = false; }
        }
        else if (! high_ && at_ < width) { edge (2.0f * square, 0.0); high_ = true; }
        a_[(w_ + 2u) & 7u] += ramp * (2.0f * (float) at_ - 1.0f) + (high_ ? square : -square) + (up_ ? under : -under);
        const float y = a_[w_]; a_[w_] = 0.0f; w_ = (w_ + 1u) & 7u; return y;
    }
private:
    void edge (float size, double ago) noexcept
    {
        const float u = (float) std::clamp (ago, 0.0, 1.0), v = 1.0f - u, u2 = u * u, v2 = v * v;
        a_[w_] += size * u2 * u2 * (1.0f / 24.0f);
        a_[(w_ + 1u) & 7u] += size * (0.5f - v * (2.0f / 3.0f) + v2 * v * (1.0f / 3.0f) - v2 * v2 * 0.125f);
        a_[(w_ + 2u) & 7u] -= size * (0.5f - u * (2.0f / 3.0f) + u2 * u * (1.0f / 3.0f) - u2 * u2 * 0.125f);
        a_[(w_ + 3u) & 7u] -= size * v2 * v2 * (1.0f / 24.0f);
    }
    std::array<float, 8> a_ {}; unsigned w_ = 0; double at_ = 0.0, step_ = 0.0, next_ = 0.01; bool up_ = false, high_ = true;
};

// Four transconductance stages in a row, every one with the bend of a differential pair, and a fifth amplifier for the
// resonance that sees the output on one input and a part of the filter's own input on the other: turning the resonance up
// hardly thins out what lies below. That amplifier's soft limit is what keeps the singing filter round.
class Filter
{
public:
    static constexpr float kStage = 0.62f, kLoop = 0.95f, kGivesBack = 0.6f, kMost = 4.25f;   // drives, share of the input, loop at 10: ours
    void clear() noexcept { v_.fill (0.0f); d_.fill (0.0f); out_ = 0.0f; }
    float next (float x, float g, float k, int passes = 3) noexcept
    {
        float out = out_;
        for (int pass = 0; pass < passes; ++pass)
        {
            // Every pair as a line through its working point: value + slope * change.
            const float other = kGivesBack * x; const auto l = pair (kLoop * (out - other), pass > 0); const float loopAt = l.value * (1.0f / kLoop) - l.slope * (out - other);
            float gain = 1.0f, rest = 0.0f, gs[4], rs[4];
            for (size_t i = 0; i < 4; ++i)
            {
                const auto s = pair (kStage * d_[i], pass > 0); const float gd = g * s.slope, r = 1.0f / (1.0f + gd);
                gs[i] = gd * r; rs[i] = (v_[i] + g * (s.value * (1.0f / kStage) - s.slope * d_[i])) * r; rest = rs[i] + gs[i] * rest; gain *= gs[i];
            }
            float in = (x - k * (loopAt + l.slope * (rest - other))) / (1.0f + k * l.slope * gain);
            for (size_t i = 0; i < 4; ++i) { const float y = rs[i] + gs[i] * in; d_[i] = in - y; n_[i] = y; in = y; }
            out = in;
        }
        for (size_t i = 0; i < 4; ++i) v_[i] = 2.0f * n_[i] - v_[i];
        return out_ = out;
    }
private:
    struct Line { float value, slope; };
    static Line pair (float x, bool tangent) noexcept
    {
        const float a = std::abs (x); if (a >= 3.0f) return { x > 0.0f ? 1.0f : -1.0f, tangent ? 0.0f : 1.0f / a };
        const float q = x * x, r = 1.0f / (27.0f + 9.0f * q), c = (27.0f + q) * r, z = (27.0f - 3.0f * q) * r; return { x * c, tangent ? z * z : c };
    }
    std::array<float, 4> v_ {}, d_ {}, n_ {}; float out_ = 0.0f;
};

// Two bucket-brigade lines, one for each side, whose delays move against each other; beside them the signal itself.
class Ensemble
{
public:
    void prepare (double fs) { fs_ = fs; for (auto& l : line_) l.prepare ((int) (0.008 * fs) + 8); for (auto* f : { &before_, &after_[0], &after_[1] }) f->lowpass (fs, 9500.0, 0.7071); fast_ = 1.0 - std::exp (-1.0 / (0.02 * fs)); clear(); }
    void clear() noexcept { for (auto& l : line_) l.reset(); before_.reset(); after_[0].reset(); after_[1].reset(); at_ = 0.0; wet_ = 0.0; middle_ = 3.53; swing_ = 1.91; fresh_ = true; }
    bool on() const noexcept { return mode_ > 0; }
    void set (int mode, bool hiss) noexcept { mode_ = mode; hiss_ = hiss; }
    // Rates in Hz as published for this family, delays in ms as reported for a sister model; the fast one's delay is ours.
    static constexpr double kFrom = 1.62, kTo = 5.44, kRate[4] { 0.5, 0.5, 0.83, 9.0 };
    void process (double x, dsp::Noise& dust, double& l, double& r) noexcept
    {
        const bool both = mode_ == 3; const double middle = both ? 3.4 : 0.5 * (kFrom + kTo), swing = both ? 0.18 : 0.5 * (kTo - kFrom), wet = mode_ > 0 ? 1.0 : 0.0;
        if (fresh_) { middle_ = middle; swing_ = swing; wet_ = wet; fresh_ = false; }
        middle_ += fast_ * (middle - middle_); swing_ += fast_ * (swing - swing_); wet_ += fast_ * (wet - wet_);
        at_ += kRate[(size_t) mode_] / fs_; if (at_ >= 1.0) at_ -= 1.0;
        const double move = both ? std::sin (2.0 * dsp::kPi * at_) : 4.0 * std::abs (at_ - 0.5) - 1.0, in = before_.process (x); double y[2];
        for (size_t s = 0; s < 2; ++s)
        {
            line_[s].push (in + (hiss_ && mode_ > 0 ? 1.1e-3 * dust.next() : 0.0));
            y[s] = after_[s].process (line_[s].read ((middle_ + (s == 0 ? move : -move) * swing_) * 0.001 * fs_));
        }
        const double dry = 1.0 - 0.24 * wet_, w = 0.83 * 0.76 * wet_; l = dry * x + w * y[0]; r = dry * x + w * y[1];
    }
private:
    double fs_ = 48000.0, at_ = 0.0, fast_ = 0.001, wet_ = 0.0, middle_ = 3.53, swing_ = 1.91; int mode_ = 0; bool hiss_ = false, fresh_ = true;
    std::array<dsp::DelayLine, 2> line_; dsp::Biquad before_; std::array<dsp::Biquad, 2> after_;
};

struct Voice
{
    bool key = false, pedal = false, sounding = false; int note = 60; unsigned long long since = 0;
    float hard = 0.8f, press = 0.0f, gain = 0.0f, was = 0.0f, base = 0.0f, env = 0.0f, gate = 0.0f; int stage = 0;   // stage: 0 let go, 1 rises, 2 falls to where it stays
    double pitch = 60.0, pitchWas = 60.0;
    Generator tone; Filter filter;
};

class DcoSix final : public Instrument
{
public:
    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; over_ = sampleRate < 70000.0 ? 2 : 1; high_ = fs_ * over_; ensemble_.prepare (fs_); bass_.set (fs_, 70.0);
        for (auto& p : p_) p.store (0.0f, std::memory_order_relaxed);
        reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (size_t i = 0; i < voice_.size(); ++i) { voice_[i] = Voice {}; voice_[i].since = i; }
        keys_.clear(); down_.reset(); ensemble_.clear(); bass_.reset(); cut_.reset(); noise_ = dsp::Noise (0x106Du); dust_ = dsp::Noise (0x3009u); count_ = kVoices; at_ = 0; lfo_ = 0.0; held_ = 0; since_ = 1.0e9; quiet_ = 1 << 30;
        bend_ = bendNow_ = bendWas_ = 0.0; wheel_ = press_ = wheelNow_ = pressNow_ = 0.0f; pedal_ = lone_ = false; fresh_ = true; sounding_.store (0.0f, std::memory_order_relaxed);
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < kParams) p_[(size_t) i].store (v, std::memory_order_relaxed); }
    double tailSeconds() const noexcept override { return 3.0 * p (release) + 0.1; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Voices"; }
    float readout (int) const noexcept override { return sounding_.load (std::memory_order_relaxed); }

    const std::array<Voice, kVoices>& all() const noexcept { return voice_; }   // for the tests
protected:
    KeyTouch perKey_;
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          if (e.value <= 0.0f) { let (e.note); break; } if (held_ == 0) since_ = 0.0; if (choice (assign) == 2) together (e.note, e.value); else single (e.note, e.value); countKeys(); break;
            case K::off:         let (e.note); countKeys(); break;
            case K::bend:        bend_ = e.value; break;
            case K::pressure:
            case K::breath:      press_ = e.value; break;
            case K::keyPressure: for (auto& v : voice_) if (v.note == e.note) v.press = e.value; break;
            case K::modulation:  wheel_ = e.value; break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) { for (auto& v : voice_) if (v.pedal) { v.pedal = false; if (! v.key) v.stage = 0; } } break;
            case K::allOff:      pedal_ = false; drop(); held_ = 0; break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        for (int i = 0; i < n;)
        {
            if (at_ == 0) tick();
            const int m = std::min (kTick - at_, n - i); const bool hisses = choice (chorusNoise) == 1 && ensemble_.on();
            if (quiet_ <= (int) (0.4 * fs_) || hisses)
            {
                std::fill (sum_.begin(), sum_.end(), 0.0f); for (int j = 0; j < m * over_; ++j) hiss_[(size_t) j] = (float) noise_.next();
                bool any = false;
                for (int k = 0; k < kVoices; ++k) if (voice_[(size_t) k].sounding) { sing (voice_[(size_t) k], k, m); any = true; }
                quiet_ = any ? 0 : std::min (quiet_, 1 << 29) + m;
                for (int j = 0; j < m; ++j)
                {
                    const float t = (float) (at_ + j) / kTick; const auto now = [&] (int s) { return (double) (was_[(size_t) s] + (now_[(size_t) s] - was_[(size_t) s]) * t); };
                    double x = over_ == 2 ? down_.down (sum_[(size_t) (2 * j)], sum_[(size_t) (2 * j + 1)]) : (double) sum_[(size_t) j], l, r;
                    x = (x + now (boost) * bass_.low (x) - now (thin) * cut_.low (x)) * now (loud); ensemble_.process (x, dust_, l, r);
                    left[i + j] += (float) l; right[i + j] += (float) r;
                }
                if (quiet_ > (int) (0.4 * fs_) && ! hisses) { down_.reset(); bass_.reset(); cut_.reset(); ensemble_.clear(); }     // nothing left: from here on nothing is added
            }
            at_ = (at_ + m) % kTick; i += m;
        }
    }

private:
    float p (int i) const noexcept    { return p_[(size_t) i].load (std::memory_order_relaxed); }
    int choice (int i) const noexcept { return (int) (p (i) + 0.5f); }
    void countKeys() noexcept { held_ = 0; for (const auto& v : voice_) held_ += v.key ? 1 : 0; }

    // Poly 1 hands the voices round, so that what was let go rings on; Poly 2 takes the first one that is free, so that a
    // line stays on one voice, glides on it and cuts its own release. With all keys held the one held longest has to go.
    void single (int note, float hard) noexcept
    {
        if (lone_) { drop(); lone_ = false; }
        const bool first = choice (assign) == 1; int best = 0; long long rank = -1;
        for (int k = 0; k < kVoices; ++k)
        {
            const auto& v = voice_[(size_t) k]; const long long old = (long long) (count_ - v.since);
            const long long r = v.key && v.note == note ? 1ll << 60 : v.key ? old : v.pedal ? (1ll << 50) + old : (1ll << 55) + (first ? kVoices - k : old);
            if (r > rank) { rank = r; best = k; }
        }
        start (voice_[(size_t) best], best, note, hard);
    }
    void together (int note, float hard) noexcept                       // all six on the last key; between bound keys the envelope goes on
    {
        if (! lone_) { drop(); lone_ = true; }
        const bool first = ! keys_.any(); keys_.on (note, hard);
        for (int k = 0; k < kVoices; ++k) { auto& v = voice_[(size_t) k]; if (first) start (v, k, note, hard); else { v.key = true; v.note = note; if (p (portamento) < 0.002f) v.pitch = v.pitchWas = note; } }
    }
    void start (Voice& v, int k, int note, float hard) noexcept
    {
        v.key = true; v.pedal = false; v.note = note; v.since = ++count_; v.hard = hard; v.press = 0.0f; v.stage = 1;
        const bool new_ = ! v.sounding; if (p (portamento) < 0.002f) v.pitch = v.pitchWas = note;
        if (new_)
        {
            static constexpr double phase[kVoices] { 0.0, 0.04, 0.11, 0.21, 0.34, 0.86 };              // where the counters happen to stand
            v.sounding = true; v.tone.clear (phase[(size_t) k], k == 1 || k == 4); v.filter.clear(); v.env = v.gate = 0.0f; tell (v); v.tone.hurry();
            v.base = now_[square] * (2.0f * now_[width] - 1.0f); v.gain = v.was = loudness (v, k);
        }
        quiet_ = 0;
    }
    void let (int note) noexcept
    {
        if (lone_)
        {
            keys_.off (note);
            for (auto& v : voice_) if (keys_.any()) { v.note = keys_.last(); if (p (portamento) < 0.002f) v.pitch = v.pitchWas = v.note; } else if (v.key) { v.key = false; if (pedal_) v.pedal = true; else v.stage = 0; }
            return;
        }
        for (auto& v : voice_) if (v.key && v.note == note) { v.key = false; if (pedal_) v.pedal = true; else v.stage = 0; }
    }
    void drop() noexcept { keys_.clear(); for (auto& v : voice_) { v.key = v.pedal = false; v.stage = 0; } }

    float loudness (const Voice& v, int k) const noexcept
    {
        static constexpr float odd[kVoices] { 0.0f, 0.02f, -0.015f, 0.01f, -0.02f, 0.015f };
        const float touch = p (velocity) * 0.1f; return 0.36f * (1.0f - touch + touch * v.hard * std::sqrt (v.hard) * 1.2f) * (1.0f + odd[(size_t) k]) * (lone_ ? 0.6f : 1.0f);
    }
    void tell (Voice& v) noexcept                                       // the processor works out the number for a voice's counter
    {
        static constexpr double feet[3] { 0.5, 1.0, 2.0 };
        const double swing = (double) (p (pitchLfo) * p (pitchLfo) * 0.04f * fade_ + 3.0f * wheelNow_ * wheelNow_) * wave_;
        v.tone.number (Generator::count (hertz (v.pitch + bendNow_ + perKey_.bend (v.note) + swing)), feet[(size_t) choice (range)], high_);
    }

    enum Smooth { cut, loop, amount, sway, ramp, square, under, hiss, width, boost, thin, loud, kSmooth };

    void tick() noexcept
    {
        const double each = kTick / fs_; const float pull = (float) (1.0 - std::exp (-each / 0.006));
        lfo_ += p (lfoRate) * each; lfo_ -= std::floor (lfo_); wave_ = (float) (1.0 - 4.0 * std::abs (lfo_ - 0.5));
        // The delay counts from the first key: half of it silence, half of it a rise.
        since_ += each; const double wait = p (lfoDelay); fade_ = wait < 0.01 ? 1.0f : (float) std::clamp (2.0 * since_ / wait - 1.0, 0.0, 1.0);

        std::array<float, kSmooth> to; const float r = p (resonance) * 0.1f; const int hp = choice (highPass);
        to[cut] = std::log2 (std::max (p (frequency), 1.0f)); to[loop] = Filter::kMost * r * (1.3f - 0.3f * r); to[amount] = p (envelope) * (choice (polarity) == 1 ? -0.9f : 0.9f); to[sway] = p (filterLfo) * 0.35f * fade_ * wave_;
        to[ramp] = choice (saw) == 1 ? 0.7f : 0.0f; to[square] = choice (pulse) == 1 ? 0.55f : 0.0f; to[under] = p (sub) * 0.075f; to[hiss] = p (noise) * 0.1f;
        to[width] = 0.5f + 0.045f * p (pwm) * (choice (pwmBy) == 0 ? 0.5f + 0.5f * wave_ : 1.0f);
        to[boost] = hp == 0 ? 1.6f : 0.0f; to[thin] = hp >= 2 ? 1.0f : 0.0f; to[loud] = p (level) * p (level) * 0.02f;
        for (size_t i = 0; i < kSmooth; ++i) { was_[i] = fresh_ ? to[i] : now_[i]; now_[i] = fresh_ || i == width || i == sway ? to[i] : now_[i] + pull * (to[i] - now_[i]); }
        cutHertz_ = fresh_ ? (hp == 3 ? 720.0 : 240.0) : cutHertz_ + pull * ((hp == 3 ? 720.0 : hp == 2 ? 240.0 : cutHertz_) - cutHertz_); cut_.set (fs_, cutHertz_);
        ensemble_.set (choice (chorus), choice (chorusNoise) == 1);
        bendWas_ = bendNow_; bendNow_ += (bend_ - bendNow_) * (1.0 - std::exp (-each / 0.004)); wheelNow_ += (wheel_ - wheelNow_) * pull; pressNow_ += (press_ - pressNow_) * pull; fresh_ = false;

        perKey_.glide (1.0 - std::exp (-each / 0.004));
        up_ = (float) (1.0 / (std::max (0.0015f, p (attack)) * high_)); fall_ = rate (p (decay)); leave_ = rate (p (release)); stay_ = p (sustain) * 0.1f;
        const double glide = p (portamento) < 0.002f ? 1.0e6 : 12.0 * each / p (portamento); int sounding = 0;
        for (int k = 0; k < kVoices; ++k)
        {
            auto& v = voice_[(size_t) k];
            if (v.sounding && v.stage == 0 && (choice (amplifier) == 1 ? v.gate : v.env) <= 1.0e-5f) { v.sounding = false; v.press = 0.0f; v.env = 0.0f; }
            v.pitchWas = v.pitch; v.pitch += std::clamp (v.note - v.pitch, -glide, glide); tell (v);
            v.was = v.gain; v.gain += (loudness (v, k) - v.gain) * std::min (1.0f, 2.0f * pull); sounding += v.sounding ? 1 : 0;
        }
        sounding_.store ((float) sounding, std::memory_order_relaxed);
    }
    float rate (float seconds) const noexcept { return (float) (1.0 - std::exp (-4.605 / (std::max (0.0015f, seconds) * high_))); }     // to one hundredth in that time

    void sing (Voice& v, int number, int m) noexcept
    {
        static constexpr float trim[kVoices] { 0.01f, -0.03f, 0.04f, -0.015f, 0.025f, -0.04f };        // the filters' adjustment, octaves
        const float along = 1.0f / (float) (kTick * over_), t = (float) at_ / kTick; const int steps = m * over_;
        const auto at = [&] (int i) { return was_[(size_t) i] + (now_[(size_t) i] - was_[(size_t) i]) * t; };
        const auto by = [&] (int i) { return (now_[(size_t) i] - was_[(size_t) i]) * along; };
        const float keys = p (follow) * 0.01f / 12.0f, bent = std::clamp ((float) bendNow_, -12.0f, 12.0f) * p (benderFilter) * 0.075f, open = 2.0f * std::max (pressNow_, v.press);
        const float key0 = keys * ((float) (v.pitchWas + bendWas_) - 60.0f), key1 = keys * ((float) (v.pitch + bendNow_) - 60.0f), touch = 1.0f - 0.05f * p (velocity) * (1.0f - v.hard);
        float c = 3.0f * perKey_.bright (v.note) + at (cut) + at (sway) + key0 + (key1 - key0) * t + bent + open + trim[(size_t) number], k = at (loop), a = at (amount) * touch, s = at (ramp), q = at (square), u = at (under), h = at (hiss), w = at (width), gain = v.was + (v.gain - v.was) * t;
        const float dc = by (cut) + by (sway) + (key1 - key0) * along, dk = by (loop), da = by (amount) * touch, ds = by (ramp), dq = by (square), du = by (under), dh = by (hiss), dw = by (width), dgain = (v.gain - v.was) * along;
        const float toAngle = (float) (dsp::kPi / high_), couple = (float) (2.0 * dsp::kPi * 6.0 / high_), top = std::log2 ((float) std::min (22000.0, 0.3 * high_));
        const bool gated = choice (amplifier) == 1; const float gateUp = (float) (1.0 / (0.002 * high_)), gateDown = (float) (1.0 / (0.008 * high_));
        for (int i = 0; i < steps; ++i)
        {
            if (v.stage == 1)      { v.env += up_; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 2; } }                  // straight up, then along exponentials
            else if (v.stage == 2) v.env += fall_ * (stay_ - v.env);
            else                   { v.env -= leave_ * v.env; if (v.env < 1.0e-6f) v.env = 0.0f; }
            v.gate = std::clamp (v.gate + (v.stage != 0 ? gateUp : -gateDown), 0.0f, 1.0f);
            const float x = v.tone.next (s, q, u, w) + h * hiss_[(size_t) i]; v.base += couple * (x - v.base);
            const float y = v.filter.next (0.6f * (x - v.base) + 1.0e-5f * hiss_[(size_t) i], warp (toAngle, std::min (c + a * v.env, top)), k);
            sum_[(size_t) i] += y * gain * (gated ? v.gate * v.gate * (3.0f - 2.0f * v.gate) : v.env);
            c += dc; k += dk; a += da; s += ds; q += dq; u += du; h += dh; w += dw; gain += dgain;
        }
    }
    static float warp (float toAngle, float octaves) noexcept                                          // tan (pi f / fs), f = 2^octaves
    {
        octaves = std::max (octaves, 0.0f); const int i = (int) octaves; const float f = (octaves - (float) i - 0.5f) * 0.69314718f;
        const float x = toAngle * (float) (1 << i) * 1.41421356f * (1.0f + f * (1.0f + f * (0.5f + f * (0.16666667f + f * 0.041666667f)))), s = x * x;
        return x * (15.0f - s) / (15.0f - 6.0f * s);
    }

    double fs_ = 48000.0, high_ = 96000.0; int over_ = 2;
    std::array<std::atomic<float>, kParams> p_ {}; std::atomic<float> sounding_ { 0.0f };
    std::array<Voice, kVoices> voice_; Keys keys_; unsigned long long count_ = kVoices;
    std::array<float, kSmooth> was_ {}, now_ {}; std::array<float, kTick * 2> sum_ {}, hiss_ {};
    dsp::HalfBand<10> down_ { 0.04 }; dsp::Noise noise_ { 0x106Du }, dust_ { 0x3009u }; dsp::OnePole bass_, cut_; Ensemble ensemble_;
    int at_ = 0, held_ = 0, quiet_ = 1 << 30; double lfo_ = 0.0, since_ = 1.0e9, bend_ = 0.0, bendNow_ = 0.0, bendWas_ = 0.0, cutHertz_ = 240.0;
    float wave_ = 0.0f, fade_ = 1.0f, wheel_ = 0.0f, wheelNow_ = 0.0f, press_ = 0.0f, pressNow_ = 0.0f, up_ = 0.01f, fall_ = 0.001f, leave_ = 0.001f, stay_ = 0.5f;
    bool pedal_ = false, lone_ = false, fresh_ = true;
};

ParamSpec fader (const char* id, const char* name, float def) { return { id, name, Unit::none, 0.0f, 10.0f, def }; }
ParamSpec button (const char* id, const char* name, bool def) { return { id, name, Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f }; }
ParamSpec slide (const char* id, const char* name, std::vector<std::string> names, int def) { ParamSpec s { id, name, Unit::choice, 0.0f, (float) names.size() - 1.0f, (float) def }; s.choices = std::move (names); return s; }
ParamSpec scale (const char* id, const char* name, Unit unit, float min, float max, float def, float middle)    // middle: what the fader shows half way
{
    ParamSpec s { id, name, unit, min, max, def }; s.skew = (float) (std::log (0.5) / std::log ((double) (middle - min) / (double) (max - min))); return s;
}
} // namespace

void addDcoSix (Registry& r)
{
    EffectInfo i;
    i.id = "synth.dco-six"; i.name = "Crystal Six"; i.category = "Instrument"; i.reference = "Roland JUNO-106"; i.instrument = true; i.method = Method::behavioural;
    i.note = "After the six-voice synthesizer with counted oscillators: ramp, pulse and sub from one clock per voice, one envelope for filter and amplifier, a filter that keeps its lows with resonance, and the two-line chorus. "
             "Rates and times are published, the chorus' delays are those reported for a sister model; high-pass corners, depths and the filter's drive are ours. Velocity is not on the original; its chorus has I and II, the third position is that of the sister models.";
    i.params = {
        scale ("frequency", "VCF Frequency", Unit::hertz, 10.0f, 20000.0f, 900.0f, 500.0f), fader ("resonance", "VCF Resonance", 1.5f), fader ("envelope", "VCF Envelope", 3.0f), slide ("polarity", "VCF Polarity", { "Normal", "Inverted" }, 0), fader ("filter-lfo", "VCF LFO", 0.0f), { "follow", "VCF Keyboard", Unit::percent, 0.0f, 100.0f, 50.0f },
        scale ("lfo-rate", "LFO Rate", Unit::hertz, 0.1f, 30.0f, 0.6f, 3.0f), scale ("lfo-delay", "LFO Delay", Unit::seconds, 0.0f, 3.0f, 0.0f, 0.8f),
        slide ("range", "DCO Range", { "16'", "8'", "4'" }, 1), fader ("dco-lfo", "DCO LFO", 0.0f), fader ("pwm", "DCO PWM", 4.5f), slide ("pwm-by", "DCO PWM by", { "LFO", "Manual" }, 0), button ("pulse", "DCO Pulse", true), button ("saw", "DCO Sawtooth", true), fader ("sub", "DCO Sub", 3.0f), fader ("noise", "DCO Noise", 0.0f),
        slide ("high-pass", "HPF", { "Bass boost", "Flat", "240 Hz", "720 Hz" }, 1), slide ("amplifier", "VCA by", { "Envelope", "Gate" }, 0), fader ("level", "VCA Level", 7.0f),
        scale ("attack", "Attack", Unit::seconds, 0.0015f, 3.0f, 0.02f, 0.3f), scale ("decay", "Decay", Unit::seconds, 0.0015f, 12.0f, 1.2f, 1.0f), fader ("sustain", "Sustain", 7.0f), scale ("release", "Release", Unit::seconds, 0.0015f, 12.0f, 0.5f, 1.0f),
        slide ("chorus", "Chorus", { "Off", "I", "II", "I and II" }, 1), button ("chorus-noise", "Chorus Noise", false),
        slide ("assign", "Key Assign", { "Poly 1", "Poly 2", "Unison" }, 0), scale ("portamento", "Portamento", Unit::seconds, 0.0f, 3.0f, 0.0f, 0.4f), fader ("bender-filter", "Bender to VCF", 0.0f), fader ("velocity", "Velocity", 5.0f) };
    r.add ({ i, [] { return std::make_unique<DcoSix>(); } });
}
} // namespace mr::synth
