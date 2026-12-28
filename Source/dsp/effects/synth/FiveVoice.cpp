// Five analogue voices with two oscillators each, where the filter envelope and the second oscillator of a voice can
// move its first oscillator and its filter: after the Sequential Prophet-5. Written from published facts (the owner's
// guide of the reissue, articles, what is known of the chips); no code, sounds or tables of the original or of other programs.
#include "Instrument.h"
#include "../../core/Dsp.h"

#include <bit>

namespace mr::synth
{
namespace
{
constexpr int kVoices = 8, kTick = 16;             // voices at most; samples between two looks at the controls

enum Param
{
    cutoff, resonance, envAmount, filterKeys, revision,
    polyEnv, polyOscB, polyFreqA, polyWidthA, polyFilter,
    lfoRate, lfoShape, lfoAmount, wheelSource, wheelTo,
    freqA, shapeA, widthA, sync,
    freqB, fineB, shapeB, widthB, lowB, keysB,
    mixA, mixB, mixNoise, glide, voices,
    filterA, filterD, filterS, filterR, ampA, ampD, ampS, ampR,
    velocity, spread, kParams
};

float two (float x) noexcept                        // 2^x, relative error 3e-6
{
    x = std::clamp (x, -40.0f, 40.0f);
    const int i = (int) (x + 64.5f) - 64; const float f = (x - (float) i) * 0.69314718f;
    return (1.0f + f * (1.0f + f * (0.5f + f * (1.6666667e-1f + f * (4.1666668e-2f + f * 8.3333333e-3f))))) * std::bit_cast<float> ((i + 127) << 23);
}
float tangent (float x) noexcept { const float s = x * x; return x * (105.0f - 10.0f * s) / (105.0f + s * (s - 45.0f)); }  // up to 1.35

// A jump or a corner between two samples, limited in band: what has to be added to the plain wave in the eight
// samples around it (Kaiser-windowed, 80 dB). The plain wave is taken four samples late.
struct Edges
{
    static constexpr int kHalf = 4, kTaps = 8, kFine = 128;
    float jump[kFine + 1][kTaps], corner[kFine + 1][kTaps];
    Edges()
    {
        constexpr int per = 16, n = kTaps * kFine; constexpr double cut = 0.45, beta = 7.9;
        const auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= x * x / (4.0 * k * k); s += t; } return s; };
        const auto pulse = [&] (double t) { const double w = 1.0 - t * t / (kHalf * kHalf); const double z = 2.0 * cut * dsp::kPi * t; return (std::abs (z) < 1.0e-9 ? 1.0 : std::sin (z) / z) * bessel (beta * std::sqrt (std::max (w, 0.0))); };
        std::vector<double> sum ((size_t) n + 1, 0.0), ramp ((size_t) n + 1, 0.0);
        const double h = 1.0 / (kFine * per);
        for (int i = 0; i < n; ++i) { double s = 0.0; for (int k = 0; k < per; ++k) s += pulse (-kHalf + (double) i / kFine + (k + 0.5) * h); sum[(size_t) i + 1] = sum[(size_t) i] + s; }
        for (auto& v : sum) v /= sum[(size_t) n];
        for (int i = 0; i < n; ++i) ramp[(size_t) i + 1] = ramp[(size_t) i] + (0.5 * (sum[(size_t) i] + sum[(size_t) i + 1]) - (i < n / 2 ? 0.0 : 1.0)) / kFine;
        for (int f = 0; f <= kFine; ++f) for (int j = 0; j < kTaps; ++j)
        {
            const size_t i = (size_t) (j * kFine + f);
            jump[f][j] = (float) (sum[i] - (j < kHalf ? 0.0 : 1.0)); corner[f][j] = (float) ramp[i];
        }
    }
    static const Edges& get() { static const Edges e; return e; }
};

// The way out of an oscillator: the plain wave, four samples late, with its edges put right.
class Wave
{
public:
    void clear() noexcept { a_.fill (0.0f); }
    void jump (const Edges& e, float size, double ago) noexcept   { add (e.jump, size, ago); }
    void corner (const Edges& e, float size, double ago) noexcept { add (e.corner, size, ago); }
    float next (float plain) noexcept { a_[(w_ + Edges::kHalf) & 15u] += plain; const float y = a_[w_]; a_[w_] = 0.0f; w_ = (w_ + 1u) & 15u; return y; }
private:
    void add (const float (*table)[Edges::kTaps], float size, double ago) noexcept
    {
        const float at = (float) std::clamp (ago, 0.0, 1.0) * Edges::kFine; const int i = std::min ((int) at, Edges::kFine - 1); const float f = at - (float) i;
        for (unsigned j = 0; j < Edges::kTaps; ++j) a_[(w_ + j) & 15u] += size * (table[i][j] + f * (table[i + 1][j] - table[i][j]));
    }
    std::array<float, 16> a_ {}; unsigned w_ = 0;
};

// Attack, decay, sustain, release of the two generations. The later chip charges a capacitor towards 6.5 V and turns
// at 5 V, and falls along an exponential; the earlier one is described as very flat, almost linear.
class Contour
{
public:
    struct Rates { float attackTo, attack, decay, release, sustain, below; };
    static Rates rates (bool late, double fs, double a, double d, double s, double r) noexcept
    {
        const double top = late ? 1.3 : 3.0, under = late ? 0.0 : 0.5, fall = late ? 4.605 : 1.0986;
        const auto rate = [fs] (double seconds, double e) { return (float) (1.0 - std::exp (-e / (std::max (seconds, 1.0e-3) * fs))); };
        return { (float) top, rate (a, std::log (top / (top - 1.0))), rate (d, fall), rate (r, fall), (float) s, (float) under };
    }
    void clear() noexcept { v_ = 0.0f; stage_ = 0; }
    void open() noexcept  { stage_ = 1; }
    void close() noexcept { stage_ = 0; }
    float value() const noexcept { return v_; }
    bool attacks() const noexcept { return stage_ == 1; }
    float next (const Rates& r) noexcept
    {
        if (stage_ == 1)      { v_ += r.attack * (r.attackTo - v_); if (v_ >= 1.0f) { v_ = 1.0f; stage_ = 2; } }
        else if (stage_ == 2) { if (v_ > r.sustain) v_ = std::max (r.sustain, v_ + r.decay * (r.sustain - r.below - v_)); else v_ += r.decay * (r.sustain - v_); }
        else if (v_ > 0.0f)   { v_ += r.release * (-r.below - v_); if (v_ < 1.0e-6f) v_ = 0.0f; }
        return v_;
    }
private:
    float v_ = 0.0f; int stage_ = 0;
};

// Four gain cells, each driving a capacitor, in a loop with the resonance amplifier. The cells bend: C dv/dt = I f (in - v).
// Trapezoidal rule; the five bent equations are solved together, first with every bend replaced by its chord, which cannot
// run away, then by one step of Newton's method. What differs between the revisions is written down in kinds() below.
class Cells
{
public:
    struct Kind { float drive, lean, leanBy, loopDrive, most; };
    // Early (SSM2040): little headroom in the cells, whose clipping leans with the voltage on the capacitor, and an outer
    // amplifier for the resonance that gives way early. Late (CEM3320): much headroom, mostly second harmonic, and a loop
    // that stays strong. Behaviour as described by users and data sheets; the numbers are ours.
    static const Kind& kinds (bool late) noexcept { static constexpr Kind k[2] { { 1.15f, 0.06f, 0.20f, 1.5f, 4.3f }, { 0.42f, 0.22f, 0.0f, 0.75f, 4.25f } }; return k[late ? 1 : 0]; }
    void clear() noexcept { s_.fill (0.0f); y_.fill (0.0f); e_.fill (0.0f); }
    float next (float x, float g, float k, const Kind& kind, int rounds = 2) noexcept
    {
        Bend b; float y[4], e[4], s[4];
        for (size_t i = 0; i < 4; ++i)
        {
            y[i] = y_[i]; e[i] = e_[i]; s[i] = s_[i];
            const float o = kind.lean + kind.leanBy * std::min (1.0f, std::max (-1.0f, y[i])), q = o * o;
            b.lean[i] = o; b.zero[i] = o * (1.0f - q * (0.2962963f - q * 0.0987654f)); b.scale[i] = 1.0f / (kind.drive * (1.0f - q * (0.8888889f - q * 0.4938272f)));
        }
        solve<true> (x, g, k, kind, b, y, e, s);
        for (int round = 1; round < rounds; ++round) solve<false> (x, g, k, kind, b, y, e, s);
        for (size_t i = 0; i < 4; ++i) { s_[i] = 2.0f * y[i] - s[i]; y_[i] = y[i]; e_[i] = e[i]; }
        return y[3];
    }
private:
    struct Bend { float lean[4], zero[4], scale[4]; };
    template <bool chord>
    static void solve (float x, float g, float k, const Kind& kind, const Bend& bend, float* y, float* e, const float* s) noexcept
    {
        float as[4], bs[4];                                             // y[i] = as + bs * y[i - 1]; all four: a + b * in
        for (size_t i = 0; i < 4; ++i)
        {
            float f, d; soft<chord> (kind.drive * e[i] + bend.lean[i], f, d);
            f = (f - bend.zero[i]) * bend.scale[i]; d *= kind.drive * bend.scale[i];
            const float r = 1.0f / (1.0f + g * d); as[i] = (s[i] + g * (f - d * e[i])) * r; bs[i] = g * d * r;
        }
        const float a = as[3] + bs[3] * (as[2] + bs[2] * (as[1] + bs[1] * as[0])), b = bs[0] * bs[1] * bs[2] * bs[3];
        float f, d; soft<chord> (kind.loopDrive * y[3], f, d); f = f / kind.loopDrive - d * y[3];
        const float last = (a + b * (x - k * f)) / (1.0f + b * k * d);
        float in = x - k * (f + d * last);
        for (size_t i = 0; i < 4; ++i) { const float out = as[i] + bs[i] * in; e[i] = in - out; y[i] = out; in = out; }
    }
    template <bool chord>
    static void soft (float x, float& f, float& slope) noexcept         // tanh to within 2 %, flat from 3 on
    {
        const float y = std::min (3.0f, std::max (-3.0f, x)), q = y * y, r = 1.0f / (9.0f + 3.0f * q), c = (27.0f + q) * r * 0.33333333f, z = (9.0f - q) * r;
        f = y * c; slope = chord ? c * 3.0f / std::max (3.0f, std::abs (x)) : z * z;
    }
    std::array<float, 4> s_ {}, y_ {}, e_ {};
};

// How the voices differ from each other: fixed, as parts and their adjustment leave them. All ours. -1..1.
struct Tolerance { float tuneA, tuneB, cutoff, time, amount, width, gain; };
constexpr std::array<Tolerance, kVoices> kTolerance {{
    { -0.22f,  0.18f,  0.12f, -0.20f,  0.15f,  0.30f,  0.10f }, {  0.61f, -0.43f, -0.55f,  0.48f, -0.36f, -0.62f, -0.41f }, { -0.78f, -0.15f,  0.71f, -0.62f,  0.52f,  0.17f,  0.55f }, {  0.35f,  0.83f, -0.28f,  0.85f, -0.71f, -0.25f, -0.18f },
    {  0.90f, -0.68f, -0.92f, -0.37f,  0.80f,  0.81f,  0.33f }, { -0.47f,  0.52f,  0.44f,  0.21f, -0.10f, -0.88f, -0.72f }, {  0.12f, -0.94f,  0.95f, -0.83f, -0.55f,  0.46f,  0.79f }, { -0.95f,  0.36f, -0.70f,  0.60f,  0.38f, -0.40f, -0.27f } }};

struct Voice
{
    bool key = false, pedal = false, sounding = false;
    int note = -1; unsigned long long since = 0;                        // when it was given its key, in counts of keys
    float hard = 0.8f, press = 0.0f, gain = 0.0f, was = 0.0f;           // was: gain at the tick before
    double pitch = 60.0, pitchWas = 60.0;                               // gliding; and at the tick before
    double a = 0.0, b = 0.0; float widthA = 0.5f, base = 0.0f, fromB = 0.0f; bool highA = true, highB = true;
    Wave waveA, waveB; Contour filter, amp; Cells cells;
};

class FiveVoice final : public Instrument
{
public:
    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; over_ = sampleRate < 70000.0 ? 2 : 1; high_ = fs_ * over_; edges_ = &Edges::get();
        for (auto& p : p_) p.store (0.0f, std::memory_order_relaxed);
        reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (size_t i = 0; i < voice_.size(); ++i) { auto& v = voice_[i]; v = Voice {}; v.a = 0.11 + 0.23 * (double) (i % 4); v.b = 0.77 - 0.19 * (double) (i % 3); v.since = i; }
        keys_.clear(); down_.reset(); noise_ = dsp::Noise (0x5C1Fu); count_ = kVoices; at_ = 0; lfo_ = 0.0; pink_ = 0.0f; low_ = 0.0; quiet_ = 1 << 30; bend_ = bendNow_ = 0.0; wheel_ = press_ = wheelNow_ = 0.0f; pedal_ = false; lone_ = false; fresh_ = true; dirty_ = true;
        sounding_.store (0.0f, std::memory_order_relaxed);
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < kParams) { p_[(size_t) i].store (v, std::memory_order_relaxed); dirty_ = true; } }
    double tailSeconds() const noexcept override { return 3.0 * p (ampR) + 0.1; }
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
            case K::on:          if (e.value <= 0.0f) release (e.note); else if (choice (voices) == 2) together (e.note, e.value); else single (e.note, e.value); break;
            case K::off:         release (e.note); break;
            case K::bend:        bend_ = e.value; break;
            case K::pressure:    press_ = e.value; break;
            case K::keyPressure: for (auto& v : voice_) if (v.note == e.note) v.press = e.value; break;
            case K::modulation:  wheel_ = e.value; break;
            case K::breath:      press_ = e.value; break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) { for (auto& v : voice_) if (v.pedal) { v.pedal = false; if (! v.key) close (v); } } break;
            case K::allOff:      pedal_ = false; drop(); break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        for (int i = 0; i < n;)
        {
            if (at_ == 0) tick();
            const int m = std::min (kTick - at_, n - i);
            if (quiet_ <= (int) fs_)
            {
                std::fill (sum_.begin(), sum_.end(), 0.0f); common (m);
                bool any = false;
                for (int k = 0; k < kVoices; ++k) if (voice_[(size_t) k].sounding) { sing (voice_[(size_t) k], k, m); any = true; }
                quiet_ = any ? 0 : quiet_ + m;
                for (int j = 0; j < m; ++j)
                {
                    const double x = over_ == 2 ? down_.down (sum_[(size_t) (2 * j)], sum_[(size_t) (2 * j + 1)]) : (double) sum_[(size_t) j];
                    low_ += lowRate_ * (x - low_); const float y = (float) (x - low_); left[i + j] += y; right[i + j] += y;
                }
                if (quiet_ > (int) fs_) { low_ = 0.0; down_.reset(); }              // nothing left: from here on nothing is added
            }
            else free (m);
            at_ = (at_ + m) % kTick; i += m;
        }
    }

private:
    float p (int i) const noexcept    { return p_[(size_t) i].load (std::memory_order_relaxed); }
    int choice (int i) const noexcept { return (int) (p (i) + 0.5f); }

    // As the original gives out its voices: a key played again gets its voice back, a new key the one that was given
    // out longest ago among those let go; with all of them held the one held longest has to go.
    void single (int note, float hard) noexcept
    {
        if (lone_) { drop(); lone_ = false; }
        const int most = choice (voices) == 1 ? 8 : 5; int best = 0; long long rank = -1;
        for (int k = 0; k < most; ++k)
        {
            const auto& v = voice_[(size_t) k];
            const long long r = v.note == note ? 1ll << 60 : (v.key ? 0ll : v.pedal ? 1ll << 50 : 1ll << 55) + (long long) (count_ - v.since);
            if (r > rank) { rank = r; best = k; }
        }
        start (voice_[(size_t) best], best, note, hard);
    }
    void start (Voice& v, int k, int note, float hard) noexcept
    {
        v.key = true; v.pedal = false; v.note = note; v.since = ++count_; v.hard = hard; v.press = 0.0f;
        if (! v.sounding) wake (v, k);
        if (p (glide) < 0.002f) v.pitch = v.pitchWas = note;
        v.filter.open(); v.amp.open(); quiet_ = 0;
    }
    void wake (Voice& v, int k) noexcept
    {
        v.sounding = true; v.waveA.clear(); v.waveB.clear(); v.cells.clear(); v.filter.clear(); v.amp.clear(); v.fromB = 0.0f;
        v.widthA = width (p (widthA), k); v.gain = v.was = loudness (v, k);
        v.base = now_[levelA] * now_[pulseA] * (2.0f * v.widthA - 1.0f) + now_[levelB] * now_[pulseB] * (2.0f * width (p (widthB), k) - 1.0f);
        quiet_ = 0;
    }
    // Unison: every voice on the lowest key held, and no new attack before all keys were let go.
    void together (int note, float hard) noexcept
    {
        if (! lone_) { drop(); lone_ = true; }
        const bool first = ! keys_.any() && ! voice_[0].pedal; keys_.on (note, hard);
        for (int k = 0; k < 5; ++k)
        {
            auto& v = voice_[(size_t) k];
            if (first) start (v, k, keys_.lowest(), hard);
            else { v.key = true; v.note = keys_.lowest(); if (p (glide) < 0.002f) v.pitch = v.pitchWas = v.note; }
        }
        for (int k = 5; k < kVoices; ++k) close (voice_[(size_t) k]);
    }
    void release (int note) noexcept
    {
        if (lone_)
        {
            keys_.off (note);
            for (int k = 0; k < 5; ++k)
            {
                auto& v = voice_[(size_t) k];
                if (keys_.any()) { v.note = keys_.lowest(); if (p (glide) < 0.002f) v.pitch = v.pitchWas = v.note; }
                else if (v.key) { v.key = false; if (pedal_) v.pedal = true; else close (v); }
            }
            return;
        }
        for (auto& v : voice_) if (v.key && v.note == note) { v.key = false; if (pedal_) v.pedal = true; else close (v); }
    }
    static void close (Voice& v) noexcept { v.filter.close(); v.amp.close(); }
    void drop() noexcept { keys_.clear(); for (auto& v : voice_) { v.key = v.pedal = false; close (v); } }

    float width (float percent, int k) const noexcept { return std::clamp (percent * 0.01f + 0.03f * apart() * kTolerance[(size_t) k].width, 0.004f, 0.996f); }
    float apart() const noexcept { return p (spread) * 0.01f; }
    float loudness (const Voice& v, int k) const noexcept
    {
        const int way = choice (velocity); const float hard = way == 1 || way == 3 ? 0.12f + 0.88f * v.hard * std::sqrt (v.hard) : 0.75f;
        return 0.5f * hard * (1.0f + 0.12f * apart() * kTolerance[(size_t) k].gain) * (lone_ ? 0.42f : 1.0f);
    }

    enum Smooth { cut, bent, levelA, levelB, levelN, sawA, pulseA, sawB, triB, pulseB, wA, wB, fromEnv, fromB, reso, kSmooth };

    void tick() noexcept
    {
        std::array<float, kSmooth> to;
        const int a = choice (shapeA), b = choice (shapeB); const float r = p (resonance) * 0.1f; late_ = choice (revision) == 1;
        to[cut] = std::log2 (std::max (p (cutoff), 1.0f)); to[bent] = p (envAmount) * 0.9f;
        to[levelA] = p (mixA) * 0.1f; to[levelB] = p (mixB) * 0.1f; to[levelN] = p (mixNoise) * 0.1f;
        to[sawA] = a != 1 ? 1.0f : 0.0f; to[pulseA] = a != 0 ? 0.8f : 0.0f;
        to[sawB] = b == 0 || b == 3 || b == 4 || b == 6 ? 1.0f : 0.0f; to[triB] = b == 1 || b == 3 || b == 5 || b == 6 ? 1.0f : 0.0f; to[pulseB] = b == 2 || b >= 4 ? 0.8f : 0.0f;
        to[wA] = p (widthA); to[wB] = p (widthB); to[fromEnv] = p (polyEnv) * 0.1f; to[fromB] = p (polyOscB) * 0.1f;
        to[reso] = Cells::kinds (late_).most * r * (1.35f - 0.35f * r);
        const double each = kTick / fs_; const float pull = (float) (1.0 - std::exp (-each / 0.006));
        for (size_t i = 0; i < kSmooth; ++i) { was_[i] = fresh_ ? to[i] : now_[i]; now_[i] = fresh_ ? to[i] : now_[i] + pull * (to[i] - now_[i]); }
        bendWas_ = bendNow_; bendNow_ += (bend_ - bendNow_) * (1.0 - std::exp (-each / 0.004));
        wheelNow_ += (std::max (wheel_, press_) - wheelNow_) * pull; fresh_ = false;

        perKey_.glide (1.0 - std::exp (-each / 0.004));
        const float slow = p (glide); const double go = slow < 0.002f ? 1.0 : 1.0 - std::exp (-each * 3.0 / slow);
        if (dirty_ || late_ != lateWas_)
        {
            for (int k = 0; k < kVoices; ++k)
            {
                const double f = 1.0 + 0.2 * apart() * kTolerance[(size_t) k].time;
                filterRates_[(size_t) k] = Contour::rates (late_, high_, p (filterA) * f, p (filterD) * f, p (filterS) * 0.1, p (filterR) * f);
                ampRates_[(size_t) k] = Contour::rates (late_, high_, p (ampA) * f, p (ampD) * f, p (ampS) * 0.1, p (ampR) * f);
            }
            lowRate_ = 1.0 - std::exp (-2.0 * dsp::kPi * 5.0 / fs_); lfoStep_ = p (lfoRate) / fs_; dirty_ = false; lateWas_ = late_;
        }
        int sounding = 0;
        for (int k = 0; k < kVoices; ++k)
        {
            auto& v = voice_[(size_t) k];
            if (v.sounding && ! v.key && ! v.pedal && v.amp.value() <= 1.0e-5f && ! v.amp.attacks()) { v.sounding = false; v.press = 0.0f; }
            v.pitchWas = v.pitch; v.pitch += go * (v.note - v.pitch); if (v.note < 0) v.pitch = v.pitchWas = 60.0;
            v.was = v.gain; v.gain += (loudness (v, k) - v.gain) * std::min (1.0f, 2.0f * pull);
            sounding += v.sounding ? 1 : 0;
        }
        sounding_.store ((float) sounding, std::memory_order_relaxed);
    }

    // The low oscillator and the noise source are there once, for all voices.
    void common (int m) noexcept
    {
        const int shape = choice (lfoShape); const float hiss = p (wheelSource) * 0.1f;
        for (int j = 0; j < m; ++j)
        {
            const float t = (float) lfo_; const float w = shape == 0 ? t : shape == 1 ? 1.0f - 4.0f * std::abs (t - 0.5f) : t < 0.5f ? 1.0f : 0.0f;
            for (int o = 0; o < over_; ++o) hiss_[(size_t) (j * over_ + o)] = (float) noise_.next();
            pink_ += 0.06f * (hiss_[(size_t) (j * over_)] - pink_);
            move_[(size_t) j] = w * (1.0f - hiss) + 4.0f * pink_ * hiss; lfo_ += lfoStep_; if (lfo_ >= 1.0) lfo_ -= 1.0;
        }
    }
    void free (int m) noexcept { lfo_ += lfoStep_ * m; lfo_ -= std::floor (lfo_); }

    void sing (Voice& v, int number, int m) noexcept
    {
        const auto& odd = kTolerance[(size_t) number]; const auto& edges = *edges_; const auto& kind = Cells::kinds (late_); const float far = apart();
        const auto& fr = filterRates_[(size_t) number]; const auto& ar = ampRates_[(size_t) number]; const int steps = m * over_; const float along = 1.0f / (float) (kTick * over_);
        float t = (float) (at_ * over_) * along;
        const auto at = [&] (int i) { return was_[(size_t) i] + (now_[(size_t) i] - was_[(size_t) i]) * t; };
        const auto by = [&] (int i) { return (now_[(size_t) i] - was_[(size_t) i]) * along; };

        // Pitch at both ends of the tick; in between the step per sample goes straight.
        const bool slowB = choice (lowB) == 1, trackB = choice (keysB) == 1; const float wide = far * (lone_ ? 0.22f : 0.09f);
        const double tuneA = std::round (p (freqA)) + wide * odd.tuneA + perKey_.bend (v.note), tuneB = std::round (p (freqB)) + p (fineB) * 0.01 + wide * odd.tuneB - (slowB ? 84.0 : 0.0) + perKey_.bend (v.note);
        const double a0 = hertz (v.pitchWas + bendWas_ + tuneA) / high_, a1 = hertz (v.pitch + bendNow_ + tuneA) / high_, b0 = hertz ((trackB ? v.pitchWas : 60.0) + bendWas_ + tuneB) / high_, b1 = hertz ((trackB ? v.pitch : 60.0) + bendNow_ + tuneB) / high_;
        double stepA = a0 + (a1 - a0) * t, stepB = b0 + (b1 - b0) * t; const double moreA = (a1 - a0) * along, moreB = (b1 - b0) * along;

        // The wheel, or a finger's pressure, on top of what is always there.
        const float wheel = std::clamp (p (lfoAmount) * 0.1f + std::max (wheelNow_, v.press), 0.0f, 1.0f); const int to = choice (wheelTo);
        const float wheelPitch = wheel * wheel * 7.0f / 12.0f, wheelA = to == 0 || to == 1 || to == 5 || to == 6 ? wheelPitch : 0.0f, wheelB = to == 0 || to == 2 || to == 5 || to == 6 ? wheelPitch : 0.0f;
        const float wheelWidth = to == 3 || to == 6 ? 0.42f * wheel : 0.0f, wheelCut = to == 4 || to == 5 || to == 6 ? 3.0f * wheel : 0.0f;

        const float pe = now_[fromEnv], pb = now_[fromB]; const bool toA = choice (polyFreqA) == 1, toW = choice (polyWidthA) == 1, toF = choice (polyFilter) == 1, hard = choice (sync) == 1;
        const float envToA = toA ? 5.0f * pe * pe : 0.0f, bToA = toA ? 4.0f * pb * pb : 0.0f, envToW = toW ? 0.5f * pe : 0.0f, bToW = toW ? 0.5f * pb : 0.0f, envToF = toF ? 8.0f * pe : 0.0f, bToF = toF ? 5.0f * pb * pb : 0.0f;
        const bool bends = envToA > 0.0f || bToA > 0.0f || wheelA > 0.0f, bendsB = wheelB > 0.0f;

        const int follow = choice (filterKeys), way = choice (velocity); const float keyed = follow == 0 ? 0.0f : follow == 1 ? 0.5f : 1.0f;
        const float key0 = keyed * ((float) (v.pitchWas + bendWas_) - 60.0f) / 12.0f, key1 = keyed * ((float) (v.pitch + bendNow_) - 60.0f) / 12.0f;
        const float touch = (way >= 2 ? 0.25f + 0.75f * v.hard : 0.8f) * (1.0f + 0.08f * far * odd.amount), off = 0.25f * far * odd.cutoff + 3.0f * perKey_.bright (v.note);
        float c = at (cut) + key0 + (key1 - key0) * t + off, k = at (reso), la = at (levelA), lb = at (levelB), ln = at (levelN), gain = v.was + (v.gain - v.was) * t;
        const float dc = by (cut) + (key1 - key0) * along, dk = by (reso), dla = by (levelA), dlb = by (levelB), dln = by (levelN), dgain = (v.gain - v.was) * along, amount = now_[bent] * touch;
        const float sA = now_[sawA], qA = now_[pulseA], sB = now_[sawB], tB = now_[triB], qB = now_[pulseB], baseA = width (now_[wA], number), baseB = width (now_[wB], number);
        const float toAngle = (float) (dsp::kPi / high_), couple = (float) (2.0 * dsp::kPi * 6.0 / high_), limit = (float) std::min (24000.0, 0.3 * high_);

        for (int i = 0; i < steps; ++i)
        {
            const float move = move_[(size_t) (i / over_)], hiss = hiss_[(size_t) i], ef = v.filter.next (fr), ea = v.amp.next (ar);

            // Second oscillator first: the first one can be started again by it, and moved by it.
            const double db = std::min (bendsB ? stepB * two (wheelB * move) : stepB, 0.45); const float pwB = std::clamp (baseB + wheelWidth * move, 0.004f, 0.996f);
            double again = -1.0; v.b += db;
            if (tB > 0.0f && v.b >= 0.5 && v.b - db < 0.5) v.waveB.corner (edges, -8.0f * tB * (float) db, (v.b - 0.5) / db);
            if (v.highB && v.b >= pwB) { v.waveB.jump (edges, -2.0f * qB, (v.b - pwB) / db); v.highB = false; }
            if (v.b >= 1.0)
            {
                v.b -= 1.0; again = v.b / db; v.waveB.jump (edges, -2.0f * sB + (v.highB ? 0.0f : 2.0f * qB), again); v.highB = true;
                if (tB > 0.0f) v.waveB.corner (edges, 8.0f * tB * (float) db, again);
                if (v.b >= pwB) { v.waveB.jump (edges, -2.0f * qB, (v.b - pwB) / db); v.highB = false; }
            }
            else if (! v.highB && v.b < pwB) { v.waveB.jump (edges, 2.0f * qB, 0.0); v.highB = true; }
            const float phaseB = (float) v.b, b = v.waveB.next (sB * (2.0f * phaseB - 1.0f) + tB * (1.0f - 4.0f * std::abs (phaseB - 0.5f)) + (v.highB ? qB : -qB));

            const double da = std::min (bends ? stepA * two (envToA * ef + bToA * v.fromB + wheelA * move) : stepA, 0.45);
            const float pwA = std::clamp (baseA + envToW * ef + bToW * v.fromB + wheelWidth * move, 0.004f, 0.996f);
            const auto run = [&] (double part, double end)                         // a part of a sample that ends `end` before now
            {
                v.a += part * da;
                if (v.highA && v.a >= pwA) { v.waveA.jump (edges, -2.0f * qA, end + (v.a - pwA) / da); v.highA = false; }
                if (v.a >= 1.0)
                {
                    v.a -= 1.0; v.waveA.jump (edges, -2.0f * sA + (v.highA ? 0.0f : 2.0f * qA), end + v.a / da); v.highA = true;
                    if (v.a >= pwA) { v.waveA.jump (edges, -2.0f * qA, end + (v.a - pwA) / da); v.highA = false; }
                }
                else if (! v.highA && v.a < pwA) { v.waveA.jump (edges, 2.0f * qA, end); v.highA = true; }
            };
            if (hard && again >= 0.0)
            {
                run (1.0 - again, again);
                v.waveA.jump (edges, -2.0f * sA * (float) v.a + (v.highA ? 0.0f : 2.0f * qA), again); v.a = 0.0; v.highA = true;
                run (again, 0.0);
            }
            else run (1.0, 0.0);
            const float a = v.waveA.next (sA * (2.0f * (float) v.a - 1.0f) + (v.highA ? qA : -qA));
            v.fromB = b; v.widthA = pwA;

            const float mixed = la * a + lb * b + ln * hiss; v.base += couple * (mixed - v.base);
            const float f = std::min (two (c + amount * ef + envToF * ef + bToF * b + wheelCut * move), limit);
            const float y = v.cells.next (0.5f * (mixed - v.base) + 1.0e-5f * hiss, tangent (f * toAngle), k, kind, late_ ? 2 : 3);
            sum_[(size_t) i] += y * ea * gain;
            stepA += moreA; stepB += moreB; c += dc; k += dk; la += dla; lb += dlb; ln += dln; gain += dgain;
        }
    }

    double fs_ = 48000.0, high_ = 96000.0; int over_ = 2; const Edges* edges_ = nullptr;
    std::array<std::atomic<float>, kParams> p_ {}; std::atomic<float> sounding_ { 0.0f };
    std::array<Voice, kVoices> voice_; Keys keys_; unsigned long long count_ = kVoices;
    std::array<float, kSmooth> was_ {}, now_ {}; std::array<Contour::Rates, kVoices> filterRates_ {}, ampRates_ {};
    std::array<float, kTick * 2> sum_ {}, hiss_ {}; std::array<float, kTick> move_ {};
    dsp::HalfBand<10> down_ { 0.04 }; dsp::Noise noise_ { 0x5C1Fu };
    int at_ = 0, quiet_ = 1 << 30; double lfo_ = 0.0, lfoStep_ = 0.0, low_ = 0.0, lowRate_ = 0.001, bend_ = 0.0, bendWas_ = 0.0, bendNow_ = 0.0; float pink_ = 0.0f, wheel_ = 0.0f, press_ = 0.0f, wheelNow_ = 0.0f;
    bool pedal_ = false, lone_ = false, late_ = true, lateWas_ = true, fresh_ = true, dirty_ = true;
};

ParamSpec dial (const char* id, const char* name, float def) { return { id, name, Unit::none, 0.0f, 10.0f, def }; }
ParamSpec toggle (const char* id, const char* name, bool def) { return { id, name, Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f }; }
ParamSpec list (const char* id, const char* name, std::vector<std::string> names, int def) { ParamSpec s { id, name, Unit::choice, 0.0f, (float) names.size() - 1.0f, (float) def }; s.choices = std::move (names); return s; }
ParamSpec span (const char* id, const char* name, Unit unit, float min, float max, float def, float middle)     // middle: what the dial shows half way
{
    ParamSpec s { id, name, unit, min, max, def }; s.skew = (float) (std::log (0.5) / std::log ((double) (middle - min) / (double) (max - min))); return s;
}
} // namespace

void addFiveVoice (Registry& r)
{
    EffectInfo i;
    i.id = "synth.five-voice"; i.name = "Five Voice"; i.category = "Instrument"; i.reference = "Sequential Prophet-5"; i.instrument = true; i.method = Method::behavioural;
    i.note = "After the five-voice analogue synthesizer: poly-mod from the filter envelope and oscillator B in every voice, hard sync, voices given out as in the original, fixed small differences between them. "
             "The two filters follow what is published about the early and the late chips, not their circuits; the ranges of the modulation are ours. Velocity, eight voices and LFO Amount are not on the first instrument.";
    i.params = {
        span ("cutoff", "Cutoff", Unit::hertz, 16.0f, 16000.0f, 700.0f, 500.0f), dial ("resonance", "Resonance", 2.0f), dial ("env-amount", "Envelope Amount", 4.0f),
        list ("filter-keys", "Filter Keyboard", { "Off", "Half", "Full" }, 1), list ("revision", "Filter Revision", { "Early (Rev 1/2)", "Late (Rev 3)" }, 1),
        dial ("poly-env", "Poly-Mod Envelope", 0.0f), dial ("poly-osc-b", "Poly-Mod Osc B", 0.0f), toggle ("poly-freq-a", "Poly-Mod to Freq A", false), toggle ("poly-width-a", "Poly-Mod to PW A", false), toggle ("poly-filter", "Poly-Mod to Filter", false),
        span ("lfo-rate", "LFO Frequency", Unit::hertz, 0.05f, 30.0f, 5.0f, 2.5f), list ("lfo-shape", "LFO Shape", { "Sawtooth", "Triangle", "Square" }, 1), dial ("lfo-amount", "LFO Amount", 0.0f),
        dial ("wheel-source", "Wheel-Mod LFO/Noise", 0.0f), list ("wheel-to", "Wheel-Mod to", { "Freq A and B", "Freq A", "Freq B", "PW A and B", "Filter", "Freq and Filter", "Everything" }, 0),
        { "freq-a", "Osc A Frequency", Unit::semitones, -24.0f, 24.0f, 0.0f }, list ("shape-a", "Osc A Shape", { "Sawtooth", "Pulse", "Saw and Pulse" }, 0), { "width-a", "Osc A Pulse Width", Unit::percent, 0.0f, 100.0f, 50.0f }, toggle ("sync", "Osc A Sync", false),
        { "freq-b", "Osc B Frequency", Unit::semitones, -24.0f, 24.0f, 0.0f }, { "fine-b", "Osc B Fine", Unit::cents, 0.0f, 95.0f, 6.0f }, list ("shape-b", "Osc B Shape", { "Sawtooth", "Triangle", "Pulse", "Saw and Triangle", "Saw and Pulse", "Triangle and Pulse", "All three" }, 0),
        { "width-b", "Osc B Pulse Width", Unit::percent, 0.0f, 100.0f, 50.0f }, toggle ("low-b", "Osc B Low Frequency", false), toggle ("keys-b", "Osc B Keyboard", true),
        dial ("mix-a", "Mixer Osc A", 8.0f), dial ("mix-b", "Mixer Osc B", 8.0f), dial ("mix-noise", "Mixer Noise", 0.0f),
        span ("glide", "Glide", Unit::seconds, 0.0f, 5.0f, 0.0f, 0.5f), list ("voices", "Voices", { "Five", "Eight", "Unison" }, 0),
        span ("filter-attack", "Filter Attack", Unit::seconds, 0.001f, 10.0f, 0.03f, 0.3f), span ("filter-decay", "Filter Decay", Unit::seconds, 0.002f, 15.0f, 0.9f, 0.7f), dial ("filter-sustain", "Filter Sustain", 4.0f), span ("filter-release", "Filter Release", Unit::seconds, 0.002f, 15.0f, 0.5f, 0.7f),
        span ("amp-attack", "Amplifier Attack", Unit::seconds, 0.001f, 10.0f, 0.01f, 0.3f), span ("amp-decay", "Amplifier Decay", Unit::seconds, 0.002f, 15.0f, 1.0f, 0.7f), dial ("amp-sustain", "Amplifier Sustain", 8.0f), span ("amp-release", "Amplifier Release", Unit::seconds, 0.002f, 15.0f, 0.4f, 0.7f),
        list ("velocity", "Velocity", { "Off", "Amplifier", "Filter", "Both" }, 3), { "spread", "Voice Spread", Unit::percent, 0.0f, 100.0f, 30.0f } };
    r.add ({ i, [] { return std::make_unique<FiveVoice>(); } });
}
} // namespace mr::synth
