// Additive instrument: two sources of 64 sines for every key, and nothing else. A sound is a list: how strong each
// partial is and how it comes and goes. The dials do not filter a finished wave, they change the list - low and high
// partials, even and odd ones, the slope, a comb - and the formant filter is a curve of 128 bands, a semitone wide each,
// that is read at the pitch of every partial and slides along it with an envelope or an LFO.
//
// Every sine is a pair of numbers that is turned by its angle for each sample; four go through at once. Angles, levels
// and lengths are set anew every 32 samples (at 48 kHz) and the levels run in straight lines between. A partial fades
// out between 0.40 and 0.45 of the sample rate, so nothing can fold.
//
// What the player draws over a sound (PartialEdit.h) is a list like the others and takes its place.
#include "Instrument.h"
#include "PartialEdit.h"
#include "../../blocks/FileSupport.h"
#include "../../core/Dsp.h"

#include <memory>

#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
#elif defined (__aarch64__)
 #include <arm_neon.h>
#endif

namespace mr::synth
{
void addPartialBank (mr::Registry&);

namespace
{
using dsp::kPi;
constexpr int kPartials = 64, kVoices = 8, kSlots = 16, kBands = 128, kMostTick = 128;   // the other slots only fade out

// Four numbers at once.
#if defined (__SSE2__) || defined (_M_X64)
struct F4 { __m128 v; };
inline F4 load (const float* p) noexcept { return { _mm_load_ps (p) }; }
inline void store (float* p, F4 a) noexcept { _mm_store_ps (p, a.v); }
inline F4 all (float x) noexcept { return { _mm_set1_ps (x) }; }
inline F4 operator+ (F4 a, F4 b) noexcept { return { _mm_add_ps (a.v, b.v) }; }
inline F4 operator- (F4 a, F4 b) noexcept { return { _mm_sub_ps (a.v, b.v) }; }
inline F4 operator* (F4 a, F4 b) noexcept { return { _mm_mul_ps (a.v, b.v) }; }
inline F4 operator/ (F4 a, F4 b) noexcept { return { _mm_div_ps (a.v, b.v) }; }
inline F4 low (F4 a, F4 b) noexcept  { return { _mm_min_ps (a.v, b.v) }; }
inline F4 high (F4 a, F4 b) noexcept { return { _mm_max_ps (a.v, b.v) }; }
#elif defined (__aarch64__)
struct F4 { float32x4_t v; };
inline F4 load (const float* p) noexcept { return { vld1q_f32 (p) }; }
inline void store (float* p, F4 a) noexcept { vst1q_f32 (p, a.v); }
inline F4 all (float x) noexcept { return { vdupq_n_f32 (x) }; }
inline F4 operator+ (F4 a, F4 b) noexcept { return { vaddq_f32 (a.v, b.v) }; }
inline F4 operator- (F4 a, F4 b) noexcept { return { vsubq_f32 (a.v, b.v) }; }
inline F4 operator* (F4 a, F4 b) noexcept { return { vmulq_f32 (a.v, b.v) }; }
inline F4 operator/ (F4 a, F4 b) noexcept { return { vdivq_f32 (a.v, b.v) }; }
inline F4 low (F4 a, F4 b) noexcept  { return { vminq_f32 (a.v, b.v) }; }
inline F4 high (F4 a, F4 b) noexcept { return { vmaxq_f32 (a.v, b.v) }; }
#else
struct F4 { float v[4]; };
template <typename F> F4 each (F&& f) noexcept { return { { f (0), f (1), f (2), f (3) } }; }
inline F4 load (const float* p) noexcept { return each ([&] (int i) { return p[i]; }); }
inline void store (float* p, F4 a) noexcept { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
inline F4 all (float x) noexcept { return { { x, x, x, x } }; }
inline F4 operator+ (F4 a, F4 b) noexcept { return each ([&] (int i) { return a.v[i] + b.v[i]; }); }
inline F4 operator- (F4 a, F4 b) noexcept { return each ([&] (int i) { return a.v[i] - b.v[i]; }); }
inline F4 operator* (F4 a, F4 b) noexcept { return each ([&] (int i) { return a.v[i] * b.v[i]; }); }
inline F4 operator/ (F4 a, F4 b) noexcept { return each ([&] (int i) { return a.v[i] / b.v[i]; }); }
inline F4 low (F4 a, F4 b) noexcept  { return each ([&] (int i) { return std::min (a.v[i], b.v[i]); }); }
inline F4 high (F4 a, F4 b) noexcept { return each ([&] (int i) { return std::max (a.v[i], b.v[i]); }); }
#endif

using Row = std::array<float, kPartials>;                     // one number for every partial

// --- the sounds: lists of partials, computed here --------------------------------------------------------------------

using Course = PartialCourse;
struct Source { Row level {}; std::array<Course, kPartials> course; void put (int n, double a, Course c = {}) { if (n >= 1 && n <= kPartials) { level[(size_t) n - 1] = (float) a; course[(size_t) n - 1] = c; } } };
struct Sound { const char* name; void (*make) (Source& a, Source& b); };

double chance (unsigned n) { n = (n + 0x7ed55d16u) + (n << 12); n = (n ^ 0xc761c23cu) ^ (n >> 19); n = (n + 0x165667b1u) + (n << 5); n = (n + 0xd3a2646cu) ^ (n << 9); n = (n + 0xfd7046c5u) + (n << 3); n = (n ^ 0xb55a4f09u) ^ (n >> 16); return (double) n / 4294967296.0; }
double hill (double x, double at, double width) { const double d = (x - at) / width; return std::exp (-0.5 * d * d); }
template <typename F> void row (Source& s, F&& f) { for (int n = 1; n <= kPartials; ++n) f (s, n, (double) n); }
bool prime (int n) { for (int k = 2; k * k <= n; ++k) if (n % k == 0) return false; return n > 1; }
Course ends (double rise, double fall) { return { 0.0f, (float) rise, (float) fall, 0.0f, 1.0f, 0.0f, false }; }
Course stays (double rise, double fall = 1.0, double level = 1.0) { return { 0.0f, (float) rise, (float) fall, (float) level, 1.0f, (float) level, false }; }

const Sound kSounds[] = {
    { "Open spectrum", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -0.45), stays (0.004)); });
        row (b, [] (Source& s, int n, double k) { s.put (n, (n & 1) ? std::pow (k, -0.5) : 0.0, stays (0.004)); }); } },
    { "Glass bells", [] (Source& a, Source& b) {
        constexpr int x[] = { 1, 2, 5, 9, 14, 20, 27, 35, 44, 54 }, y[] = { 1, 3, 7, 12, 18, 25, 33, 42, 52 };
        for (int i = 0; i < 10; ++i) a.put (x[i], 1.0 / (1.0 + 0.45 * i), ends (0.002, 7.0 / (1.0 + 0.55 * i)));
        for (int i = 0; i < 9; ++i) b.put (y[i], 1.0 / (1.0 + 0.3 * i), ends (0.002, 4.5 / (1.0 + 0.4 * i))); } },
    { "Slow choir", [] (Source& a, Source& b) {
        const auto voice = [] (Source& s, int n, double k, double f1, double f2, double f3, unsigned seed) { const double f = 200.0 * k, l = std::pow (k, -0.5) * (hill (f, f1, 120.0) + 0.55 * hill (f, f2, 170.0) + 0.3 * hill (f, f3, 320.0) + 0.12 * hill (f, 3500.0, 500.0) + 0.02) + (n == 1 ? 0.25 : 0.0); const double t = 0.5 + 1.6 * chance (seed + (unsigned) n); s.put (n, l, { 0.0f, (float) (0.28 + 0.01 * k), (float) t, 0.62f, (float) (t * 1.3), 1.0f, true }); };
        row (a, [&] (Source& s, int n, double k) { voice (s, n, k, 730, 1090, 2440, 10u); }); row (b, [&] (Source& s, int n, double k) { voice (s, n, k, 330, 870, 2240, 90u); }); } },
    { "Struck bars", [] (Source& a, Source& b) {
        constexpr int x[] = { 1, 3, 5, 9, 13, 18, 25 }, y[] = { 1, 4, 10, 17, 26 };
        for (int i = 0; i < 7; ++i) a.put (x[i], std::pow (0.72, i), ends (0.001, 2.2 / (1.0 + 1.1 * i)));
        for (int i = 0; i < 5; ++i) b.put (y[i], std::pow (0.5, i), ends (0.001, 1.6 / (1.0 + 2.0 * i))); } },
    { "Bowed section", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -1.0) * std::pow (10.0, 0.45 * (chance ((unsigned) n * 3u) - 0.5)), stays (0.09 + 0.004 * k, 0.8, 0.85)); });
        row (b, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -1.35) * std::pow (10.0, 0.45 * (chance ((unsigned) n * 5u + 7u) - 0.5)), stays (0.16 + 0.006 * k, 0.8, 0.9)); }); } },
    { "Hollow reed", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, ((n & 1) ? 1.0 : 0.06) * std::pow (k, -0.9), stays (0.02 + 0.0015 * k, 0.3, 0.8)); });
        row (b, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -0.8) * (0.35 + hill (k, 9.0, 3.5)), stays (0.03, 0.3, 0.8)); }); } },
    { "Late brass", [] (Source& a, Source& b) {               // the higher a partial, the later it is there
        row (a, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -0.55) / (1.0 + std::pow (k / 14.0, 3.0)), stays (0.018 + 0.0085 * k, 0.5, std::pow (0.985, k))); });
        row (b, [] (Source& s, int n, double k) { s.put (n, std::pow (k, -0.8) * (0.2 + 1.6 * hill (k, 6.5, 2.4)), stays (0.03 + 0.004 * k, 0.4, 0.8)); }); } },
    { "Pipes with chiff", [] (Source& a, Source& b) {
        for (const int n : { 1, 2, 4, 8, 16 }) a.put (n, std::pow (n, -0.4), stays (0.05));
        for (const int n : { 3, 5, 6, 11, 13 }) a.put (n, 0.3, ends (0.008, 0.12));
        for (const int n : { 1, 3, 6, 12, 24 }) b.put (n, std::pow (n, -0.35), stays (0.04)); } },
    { "Electric tines", [] (Source& a, Source& b) {
        a.put (1, 1.0, ends (0.002, 6.0)); a.put (2, 0.22, ends (0.002, 4.0)); a.put (3, 0.07, ends (0.002, 2.0)); for (const int n : { 13, 14, 15 }) a.put (n, 0.22, ends (0.001, 0.4));
        for (int n = 1; n <= 9; ++n) b.put (n, std::pow (n, -0.7), ends (0.002, 5.0 / (0.7 + 0.3 * n))); } },
    { "Plucked wire", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, std::abs (std::sin (kPi * k / 7.3)) * std::pow (k, -0.7), ends (0.001, 6.5 * std::pow (k, -0.75))); });
        row (b, [] (Source& s, int n, double k) { s.put (n, std::abs (std::sin (kPi * k / 2.35)) * std::pow (k, -0.9), ends (0.001, 4.0 * std::pow (k, -0.6))); }); } },
    { "Breathing swarm", [] (Source& a, Source& b) {          // every partial goes round at a pace of its own
        const auto swarm = [] (Source& s, int n, double a_, unsigned seed) { const float t = (float) (0.18 + 0.9 * chance (seed + (unsigned) n * 11u)); s.put (n, a_, { (float) (0.25 * chance (seed + (unsigned) n)), 0.05f, t, 0.03f, t * 0.8f, 1.0f, n > 1 }); };
        row (a, [&] (Source& s, int n, double k) { swarm (s, n, n <= 40 ? std::pow (k, -0.55) : 0.0, 3u); }); row (b, [&] (Source& s, int n, double k) { swarm (s, n, (n % 3) != 0 && n < 56 ? std::pow (k, -0.4) : 0.0, 71u); }); } },
    { "Climbing overtones", [] (Source& a, Source& b) {       // one after the other, up in one source and down in the other
        for (int n = 1; n <= 24; ++n) { a.put (n, std::pow (n, -0.35), { 0.105f * (float) (n - 1), 0.03f, 0.45f, n == 1 ? 0.7f : 0.16f, 1.0f, n == 1 ? 0.7f : 0.16f, false }); b.put (n, std::pow (n, -0.35), { n == 1 ? 0.0f : 0.105f * (float) (24 - n), 0.03f, 0.6f, n == 1 ? 0.7f : 0.25f, 1.0f, n == 1 ? 0.7f : 0.25f, false }); } } },
    { "Square shouldered bass", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, n <= 18 ? std::pow (k, -0.35) : 0.0, { 0.0f, 0.002f, (float) (1.4 / std::pow (k, 0.6)), 0.25f, 3.0f, 0.12f, false }); });
        for (int n = 1; n <= 4; ++n) b.put (n, std::pow (n, -1.0), stays (0.002, 1.5, 0.7)); } },
    { "Thin air", [] (Source& a, Source& b) {
        a.put (1, 0.55, stays (0.3)); for (int n = 14; n <= 64; ++n) { const float t = (float) (0.4 + 1.8 * chance ((unsigned) n * 7u)); a.put (n, 0.12 + 0.3 * chance ((unsigned) n * 13u), { (float) (0.5 * chance ((unsigned) n)), 0.5f, t, 0.05f, t, 1.0f, true }); }
        for (const int n : { 1, 2, 3, 4, 6 }) b.put (n, std::pow (n, -0.8), stays (0.35)); } },
    { "From sine to saw", [] (Source& a, Source& b) { a.put (1, 1.0, stays (0.004)); row (b, [] (Source& s, int n, double k) { s.put (n, 1.0 / k, stays (0.004)); }); } },
    { "Primes and the rest", [] (Source& a, Source& b) {
        row (a, [] (Source& s, int n, double k) { s.put (n, prime (n) || n == 1 ? std::pow (k, -0.5) : 0.0, stays (0.01, 2.0, 0.7)); });
        row (b, [] (Source& s, int n, double k) { s.put (n, prime (n) ? 0.0 : std::pow (k, -0.5), stays (0.01, 2.0, 0.7)); }); } },
};
constexpr int kSoundCount = (int) std::size (kSounds);

struct Shelf                                                  // all sounds at one strength, levels also as powers of two for the morph
{
    std::array<std::array<Source, 2>, (size_t) kSoundCount> source; std::array<std::array<Row, 2>, (size_t) kSoundCount> power;
    Shelf()
    {
        for (size_t i = 0; i < (size_t) kSoundCount; ++i)
        {
            kSounds[i].make (source[i][0], source[i][1]);
            for (size_t s = 0; s < 2; ++s) { auto& l = source[i][s].level; double e = 0.0; for (const float v : l) e += 0.5 * v * v; for (size_t n = 0; n < l.size(); ++n) { l[n] *= (float) (0.3 / std::sqrt (e)); power[i][s][n] = std::max (-16.0f, std::log2 (std::max (l[n], 1.0e-9f))); } }
        }
    }
    static const Shelf& get() { static const Shelf all; return all; }     // reached from prepare() only
};

// Decibels over 128 bands, one for each semitone from 8 Hz to 12.5 kHz.
const char* const kCurves[] = { "Ah", "Eh", "Ee", "Oh", "Oo", "Low pass", "High pass", "One peak", "Two peaks", "Comb", "Notch", "Wood body" };
double curve (int which, int band) noexcept
{
    const double hz = hertz (band), b = band;
    const auto peaks = [&] (std::initializer_list<std::array<double, 3>> all_) { double e = 1.0e-4; for (const auto& p : all_) { const double d = 12.0 * std::log2 (hz / p[0]) / p[2]; e += std::pow (10.0, p[1] / 10.0) / ((1.0 + d * d) * (1.0 + d * d)); } return 10.0 * std::log10 (e); };
    switch (which)                                            // the vowels: average men, after Peterson and Barney 1952, and a fourth peak for the voice
    {
        case 0:  return peaks ({ { 730, 0, 3.0 }, { 1090, -3, 2.6 }, { 2440, -11, 2.2 }, { 3500, -16, 2.0 } });
        case 1:  return peaks ({ { 530, 0, 3.0 }, { 1840, -7, 2.4 }, { 2480, -11, 2.2 }, { 3500, -16, 2.0 } });
        case 2:  return peaks ({ { 270, 0, 3.4 }, { 2290, -10, 2.2 }, { 3010, -12, 2.0 }, { 3700, -16, 2.0 } });
        case 3:  return peaks ({ { 570, 0, 3.0 }, { 840, -3, 2.8 }, { 2410, -18, 2.2 }, { 3400, -20, 2.0 } });
        case 4:  return peaks ({ { 300, 0, 3.4 }, { 870, -9, 2.8 }, { 2240, -22, 2.2 }, { 3300, -24, 2.0 } });
        case 5:  return std::max (-60.0, -2.0 * std::max (0.0, b - 76.0));
        case 6:  return std::max (-60.0, -2.0 * std::max (0.0, 76.0 - b));
        case 7:  return peaks ({ { 1300, 0, 3.0 } });
        case 8:  return peaks ({ { 500, 0, 2.5 }, { 2100, 0, 2.5 } });
        case 9:  return -18.0 + 18.0 * std::cos (2.0 * kPi * b / 9.0);
        case 10: return -40.0 / (1.0 + std::pow ((b - 84.0) / 5.0, 4.0));
        default: return -10.0 + 10.0 * std::sin (b * 0.9) * std::cos (b * 0.37 + 1.0) - 0.3 * std::max (0.0, b - 88.0) - 0.8 * std::max (0.0, 48.0 - b);
    }
}

enum P { sound, morph, bright, evenOdd, ffBias, ffDepth, ffShape, ffEnv, ffLfo, ffSpeed, ffKey, harmLow, harmHigh, tilt, combDepth, combSpace,
         stretch, slope, partTime, partDepth, balance, detune, group, morphEnv, morphLfo, modAttack, modDecay, modSustain,
         attack, decay, sustain, release, vibrato, vibSpeed, wheel, touch, velBright, velLoud, width, kParams };

// The sounds the player has drawn in, whole, ready to be played.
struct Drawn { std::array<int, (size_t) kSoundCount> place; std::vector<std::array<Source, 2>> source; std::vector<std::array<Row, 2>> power; };

class PartialBank final : public Instrument, public OwnWork, public HasPartials
{
public:
    bool loadData (const std::string& text, std::string& error) override
    {
        std::vector<PartialEdit> next; if (! fromText (text, next, error)) return false; edits_ = std::move (next); auto d = std::make_unique<Drawn>(); d->place.fill (-1);
        for (const auto& e : edits_) if (e.sound < kSoundCount && d->place[(size_t) e.sound] < 0)
        {
            d->place[(size_t) e.sound] = (int) d->source.size(); const auto whole = partials (e.sound, true); auto& s = d->source.emplace_back(); auto& p = d->power.emplace_back();
            for (size_t k = 0; k < 2; ++k)
            {
                // Drawn as loud as it likes, but never more than twice the power of the sounds that come with it.
                double sum = 0.0; for (const float v : whole[k].level) sum += 0.5 * v * v; const float less = sum > 0.18 ? (float) std::sqrt (0.18 / sum) : 1.0f;
                for (size_t n = 0; n < (size_t) kPartials; ++n) { s[k].level[n] = whole[k].level[n] * less; s[k].course[n] = whole[k].course[n]; p[k][n] = std::max (-16.0f, std::log2 (std::max (s[k].level[n], 1.0e-9f))); }
            }
        }
        swap_.reclaim(); swap_.publish (std::move (d)); return true;
    }
    void collectGarbage() override { swap_.reclaim(); }
    PartialSound partials (int sound_, bool changed) const override
    {
        const auto& from = Shelf::get().source[(size_t) std::clamp (sound_, 0, kSoundCount - 1)]; PartialSound s; for (size_t k = 0; k < 2; ++k) { std::copy (from[k].level.begin(), from[k].level.end(), s[k].level.begin()); s[k].course = from[k].course; }
        if (changed) for (const auto& e : edits_) if (e.sound == sound_) { s[(size_t) e.source].level[(size_t) e.partial] = e.level; s[(size_t) e.source].course[(size_t) e.partial] = e.course; } return s;
    }
    float partialNow (int source, int partial) const noexcept override { return heard_[(size_t) std::clamp (source, 0, 1)][(size_t) std::clamp (partial, 0, kPartials - 1)].load (std::memory_order_relaxed); }

    explicit PartialBank (const EffectInfo& i) { for (size_t k = 0; k < (size_t) kParams; ++k) { want_[k] = i.params[k].def; least_[k] = i.params[k].min; most_[k] = i.params[k].max; } }

    void prepare (double rate, int) override
    {
        shelf_ = &Shelf::get(); for (int c = 0; c < (int) std::size (kCurves); ++c) for (int b = 0; b < kBands; ++b) curves_[(size_t) c][(size_t) b] = (float) (curve (c, b) / 6.0206);
        fs_ = rate; length_ = std::clamp (32 * (int) std::lround (rate / 48000.0), 32, kMostTick); dt_ = (float) (length_ / fs_); glide_ = 1.0f - std::exp (-dt_ / 0.008f);
        reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : voice_) v.on = false;
        now_ = want_; pedal_ = false; bend_ = bendTo_ = mod_ = modTo_ = press_ = pressTo_ = breath_ = 0.0f; keyPress_.fill (0.0f); ffAt_ = vibAt_ = 0.0; ffNow_ = vibNow_ = 0.0f; tick_ = 0; serial_ = 0; turn_ = 0;
        dirty_ = true; if (shelf_ != nullptr) { list(); shape_ = shapeTo_; band_ = bandTo_; ratio_ = ratioTo_; height_ = heightTo_; }
    }
    void setParameter (int i, float v) noexcept override { if (i < 0 || i >= kParams || ! std::isfinite (v)) return; v = std::clamp (v, least_[(size_t) i], most_[(size_t) i]); if (v != want_[(size_t) i]) { want_[(size_t) i] = v; dirty_ = true; } }
    double tailSeconds() const noexcept override { return 0.01 + 2.5 * want_[release] / 1000.0; }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Partials sounding" : i == 1 ? "Morph" : "Formant shift"; }
    float readout (int i) const noexcept override { return shown_[(size_t) std::clamp (i, 0, 2)].load (std::memory_order_relaxed); }

protected:
    KeyTouch perKey_;
    void begin (const Block&) noexcept override
    {
        if (! swap_.waiting() || ! swap_.canRetire()) return; Drawn* next = swap_.take(); if (next == nullptr) return;
        if (drawn_ != nullptr) swap_.retire (drawn_.release()); drawn_.reset (next); dirty_ = true; for (auto& v : voice_) v.listed = -1;
    }
    const std::array<Source, 2>& sourceOf (int s) const noexcept { return drawn_ != nullptr && drawn_->place[(size_t) s] >= 0 ? drawn_->source[(size_t) drawn_->place[(size_t) s]] : shelf_->source[(size_t) s]; }
    const std::array<Row, 2>& powerOf (int s) const noexcept { return drawn_ != nullptr && drawn_->place[(size_t) s] >= 0 ? drawn_->power[(size_t) drawn_->place[(size_t) s]] : shelf_->power[(size_t) s]; }
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          press (e.note & 127, std::clamp (e.value, 0.0f, 1.0f)); break;
            case K::off:         for (auto& v : voice_) if (v.on && v.held && v.note == (e.note & 127)) { v.held = false; v.let = v.let || ! pedal_; } break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : voice_) if (! v.held) v.let = true; break;
            case K::allOff:      pedal_ = false; for (auto& v : voice_) { v.held = false; v.let = true; } break;
            case K::bend:        bendTo_ = std::clamp (e.value, -48.0f, 48.0f); break;
            case K::modulation:  modTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::pressure:    pressTo_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::breath:      breath_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::keyPressure: keyPress_[(size_t) (e.note & 127)] = std::clamp (e.value, 0.0f, 1.0f); break;
            default: break;
        }
    }

    void render (float* left, float* right, int n) noexcept override
    {
        while (n > 0)
        {
            if (tick_ == 0) { together(); tick_ = length_; }
            const int m = std::min (n, tick_);
            for (auto& v : voice_) if (v.on) run (v, left, right, m);
            left += m; right += m; n -= m; tick_ -= m;
        }
        const Voice* last = nullptr; for (const auto& v : voice_) if (v.on && (last == nullptr || v.serial > last->serial)) last = &v;
        if (last != nullptr || shows_) for (size_t l = 0; l < 2; ++l) for (size_t k = 0; k < (size_t) kPartials; ++k) heard_[l][k].store (last != nullptr ? last->layer[l].amp[k] : 0.0f, std::memory_order_relaxed); shows_ = last != nullptr;
    }

private:
    struct Layer
    {
        alignas (16) Row s, c, turnS, turnC, amp, step;       // the sines; how far they turn; how strong they are
        alignas (16) Row level, goal, env, fall;              // from the list, gliding; where a partial is on its course
        std::array<float, kPartials> clock; std::array<unsigned char, kPartials> stage; int count = 0;
        float left = 0.0f, right = 0.0f, leftStep = 0.0f, rightStep = 0.0f;
    };
    struct Voice
    {
        std::array<Layer, 2> layer; bool on = false, held = false, let = false, dying = false, fresh = false; int note = 60, tick = 0; unsigned serial = 0;
        float hard = 0.0f, side = 0.0f, press = 0.0f, die = 1.0f, amp = 0.0f, mod = 0.0f, morphed = -1.0f; int stage = 0, modStage = 0, listed = -1;
    };

    int pick (P p) const noexcept { return (int) (want_[p] + 0.5f); }

    void press (int note, float hard) noexcept
    {
        int busy = 0; Voice* victim = nullptr;                // what was let go and is quietest goes first, then the oldest
        for (auto& v : voice_) if (v.on && ! v.dying)
        {
            ++busy; if (victim == nullptr) { victim = &v; continue; }
            if (v.let != victim->let ? v.let : v.let ? v.amp < victim->amp : v.serial < victim->serial) victim = &v;
        }
        if (busy >= kVoices && victim != nullptr) { victim->dying = true; victim->held = false; }
        Voice* v = nullptr; for (auto& s : voice_) if (! s.on) { v = &s; break; }
        if (v == nullptr) for (auto& s : voice_) if (s.dying && (v == nullptr || s.die < v->die)) v = &s;
        if (v == nullptr) return;
        v->on = v->held = v->fresh = true; v->let = v->dying = false; v->note = note; v->hard = hard; v->serial = ++serial_; v->tick = 0; v->die = 1.0f; v->press = v->amp = v->mod = 0.0f; v->morphed = -1.0f; v->listed = -1; v->stage = v->modStage = 0;
        v->side = (turn_++ & 1) ? 0.6f : -0.6f;
        for (size_t l = 0; l < 2; ++l)
        {
            auto& y = v->layer[l]; y.count = 0; y.amp.fill (0.0f); y.step.fill (0.0f); y.env.fill (0.0f); y.fall.fill (1.0f); y.clock.fill (0.0f); y.stage.fill (0); y.leftStep = y.rightStep = 0.0f;
            for (int n = 0; n < kPartials; ++n) { const float p = (float) (kPi * (double) (((n * (n + 1)) & 127) + (l == 1 ? 17 * n : 0)) / 64.0); y.s[(size_t) n] = std::sin (p); y.c[(size_t) n] = std::cos (p); }  // spread, so that they do not meet in one peak
        }
    }

    // What the dials make of the list; only when one was moved.
    void list() noexcept
    {
        dirty_ = false; const auto& w = want_; const int g = pick (group), snd = std::clamp (pick (sound), 0, kSoundCount - 1), form = std::clamp (pick (ffShape), 0, (int) std::size (kCurves) - 1);
        for (int b = 0; b < kBands; ++b) bandTo_[(size_t) b] = std::exp2 (std::max (-12.0f, w[ffDepth] * 0.01f * curves_[(size_t) form][(size_t) b]));
        const double bend = std::pow (w[stretch] * 0.1, 2.0) * 0.004;
        for (int l = 0; l < 2; ++l)
        {
            const double more = l == 1 && g == 1 ? 64.0 : 0.0, times = l == 0 || g < 2 ? 1.0 : g == 2 ? 2.0 : g == 3 ? 0.5 : 1.5; double e = 0.0, before = 0.0;
            for (int n = 0; n < kPartials; ++n)
            {
                const auto i = (size_t) n; const double k = n + 1 + more, o = std::log2 (k), low = 1.0 / (1.0 + std::pow (k / 5.0, 3.0));
                double d = (w[harmLow] * low + w[harmHigh] * (1.0 - low)) / 6.0206 + w[tilt] / 6.0206 * o;
                const bool even = ((int) k & 1) == 0; const double lean = w[evenOdd] * 0.01; if (even ? lean > 0.0 : lean < 0.0 && k > 1.5) d += std::log2 (std::max (1.0e-4, 1.0 - std::abs (lean)));
                const double comb = 1.0 - w[combDepth] * 0.01 * (0.5 - 0.5 * std::cos (2.0 * kPi * (k - 1.0) / w[combSpace]));
                shapeTo_[(size_t) l][i] = (float) (std::exp2 (std::clamp (d, -20.0, 8.0)) * std::max (0.0, comb));
                const double r = k * std::sqrt ((1.0 + bend * k * k) / (1.0 + bend)) * times; ratioTo_[(size_t) l][i] = (float) r; heightTo_[(size_t) l][i] = (float) (12.0 * std::log2 (r));
                const double a = sourceOf (snd)[(size_t) l].level[i], x = std::clamp (57.0 + heightTo_[(size_t) l][i] - w[ffBias], 0.0, 126.0), t = shapeTo_[(size_t) l][i] * bandTo_[(size_t) x]; before += a * a; e += a * a * t * t;
                lose_[(size_t) l][i] = std::exp (-dt_ * (float) (std::pow (w[slope] * 0.1, 2.0) * 1.5 * (k - 1.0)));
            }
            const auto even = (float) std::clamp (std::pow (before / std::max (e, 1.0e-9), 0.32), 0.2, 6.0);     // two thirds of what the dials take away or add in strength is made up for
            for (float& v : shapeTo_[(size_t) l]) v *= even;
        }
    }

    void together() noexcept
    {
        if (dirty_) list();
        for (size_t k = 0; k < (size_t) kParams; ++k) now_[k] += glide_ * (want_[k] - now_[k]);
        bend_ += glide_ * (bendTo_ - bend_); mod_ += glide_ * (modTo_ - mod_); press_ += glide_ * (std::max (pressTo_, breath_) - press_);
        for (size_t l = 0; l < 2; ++l) for (size_t n = 0; n < (size_t) kPartials; ++n) { shape_[l][n] += glide_ * (shapeTo_[l][n] - shape_[l][n]); ratio_[l][n] += glide_ * (ratioTo_[l][n] - ratio_[l][n]); height_[l][n] += glide_ * (heightTo_[l][n] - height_[l][n]); }
        for (size_t b = 0; b < (size_t) kBands; ++b) band_[b] += glide_ * (bandTo_[b] - band_[b]);
        perKey_.glide (glide_);
        ffAt_ += want_[ffSpeed] * dt_; ffAt_ -= std::floor (ffAt_); vibAt_ += want_[vibSpeed] * dt_; vibAt_ -= std::floor (vibAt_);
        ffNow_ = (float) std::sin (2.0 * kPi * ffAt_); vibNow_ = (float) std::sin (2.0 * kPi * vibAt_);
    }

    static float along (int& stage, float v, bool let, float dt, float rise, float fall, float level, float letGo) noexcept
    {
        if (let) return v - v * std::min (1.0f, 4.6f * dt / letGo);                            // -40 dB after the time on the dial
        if (stage == 0) { v += dt / rise; if (v >= 1.0f) { v = 1.0f; stage = 1; } return v; }
        return v + (level - v) * std::min (1.0f, 3.0f * dt / fall);
    }

    // The courses of all partials of a source; false when nothing of it is left to come.
    bool course (Layer& y, const Source& from, const Row& lose, float dt) noexcept
    {
        bool alive = false;
        for (size_t n = 0; n < (size_t) kPartials; ++n)
        {
            const Course& c = from.course[n]; float& t = y.clock[n]; float& e = y.env[n]; t += dt;
            switch (y.stage[n])
            {
                case 0: if (t >= c.wait) { e += dt / c.rise; if (e >= 1.0f) { e = 1.0f; y.stage[n] = 1; t = 0.0f; } } break;
                case 1: e += (c.first - e) * std::min (1.0f, 3.0f * dt / c.fall); if (t >= c.fall) { y.stage[n] = 2; t = 0.0f; } break;
                default: e += (c.second - e) * std::min (1.0f, 3.0f * dt / c.go); if (c.loop && t >= c.go) { y.stage[n] = 1; t = 0.0f; } if (! c.loop && e < 1.0e-6f) e = 0.0f; break;
            }
            y.fall[n] *= lose[n]; if (y.fall[n] < 1.0e-9f) y.fall[n] = 0.0f;
            alive = alive || y.stage[n] == 0 || e * y.fall[n] > 1.0e-5f;
        }
        return alive;
    }

    void look (Voice& v) noexcept
    {
        if (v.dying && v.die <= 0.0f) { v.on = false; return; }   // it has arrived at zero
        const bool first = v.fresh; v.fresh = false; const float inv = 1.0f / (float) length_;
        v.amp = along (v.stage, v.amp, v.let, dt_, now_[attack] * 0.001f, now_[decay] * 0.001f, now_[sustain] * 0.01f, now_[release] * 0.001f);
        v.mod = along (v.modStage, v.mod, false, dt_, now_[modAttack] * 0.001f, now_[modDecay] * 0.001f, now_[modSustain] * 0.01f, 1.0f);
        const float key = std::max (press_, keyPress_[(size_t) v.note]); v.press = first ? key : v.press + glide_ * (key - v.press);
        if (v.dying) v.die = std::max (0.0f, v.die - dt_ / 0.005f);

        const int w = pick (wheel), t = pick (touch), snd = std::clamp (pick (sound), 0, kSoundCount - 1);
        const auto extra = [&] (int onWheel, int onTouch) { return (w == onWheel ? mod_ : 0.0f) + (t == onTouch ? v.press : 0.0f); };
        const float m = std::clamp (0.01f * (now_[morph] + now_[morphEnv] * v.mod + now_[morphLfo] * 0.5f * (1.0f + ffNow_)) + extra (1, 2), 0.0f, 1.0f);
        if (v.listed != snd || std::abs (m - v.morphed) > 0.002f)
        {
            const auto& s = sourceOf (snd); const auto& p = powerOf (snd); v.listed = snd; v.morphed = m;
            for (size_t n = 0; n < (size_t) kPartials; ++n) { const float o = p[0][n] + m * (p[1][n] - p[0][n]); v.layer[0].goal[n] = m <= 0.0f ? s[0].level[n] : o > -15.9f ? std::exp2 (o) : 0.0f; v.layer[1].goal[n] = s[1].level[n]; }
        }
        bool alive = false; for (size_t l = 0; l < 2; ++l) alive = course (v.layer[l], sourceOf (snd)[l], lose_[l], dt_ * 100.0f / now_[partTime]) || alive;

        const float pitch = (float) v.note + bend_ + (float) perKey_.bend (v.note) + vibNow_ * 0.01f * (now_[vibrato] + 60.0f * std::min (1.0f, extra (0, 1)));
        const float shift = now_[ffBias] + now_[ffEnv] * v.mod + now_[ffLfo] * ffNow_ + 24.0f * extra (2, 3), base = (float) v.note + bend_ + (float) perKey_.bend (v.note) + (60.0f - (float) v.note) * now_[ffKey] * 0.01f - shift;
        const float top = now_[bright] * std::exp2 (now_[velBright] * 0.03f * (v.hard - 1.0f) + 2.5f * extra (3, 4) + 2.5f * perKey_.bright (v.note));
        const float loud = kOut * v.amp * v.die * (1.0f - now_[velLoud] * 0.01f * (1.0f - v.hard * v.hard)) * (t == 5 ? 0.3f + 0.7f * v.press : 1.0f);
        const float share = std::clamp (now_[balance] * 0.01f, 0.0f, 1.0f), shares[2] = { std::sqrt (1.0f - share), std::sqrt (share) };
        int sounding = 0;
        for (int l = 0; l < 2; ++l)
        {
            const auto li = (size_t) l; auto& y = v.layer[li]; const auto& other = v.layer[1];
            const double turn = hertz (pitch + (l == 1 ? 0.01f * now_[detune] : 0.0f)) / fs_; const auto& ratio = ratio_[li]; const auto& height = height_[li];
            int count = 0; while (count < kPartials && turn * ratio[(size_t) count] < 0.45) ++count;
            const int until = std::min (kPartials, (std::max (count, y.count) + 7) & ~7); y.count = count;    // the ones that just went beyond still fade out
            const float gain = shares[l] * loud, over = l == 1 && pick (group) == 1 ? 64.0f : 0.0f;

            alignas (16) Row filter, number;
            for (int n = 0; n < until; ++n) { const float x = std::clamp (base + height[(size_t) n], 0.0f, (float) kBands - 1.01f); const int i = (int) x; const float f = x - (float) i; filter[(size_t) n] = band_[(size_t) i] + f * (band_[(size_t) i + 1] - band_[(size_t) i]); number[(size_t) n] = (float) (n + 1) + over; }

            const F4 one = all (1.0f), zero = all (0.0f), depth = all (now_[partDepth] * 0.01f), mm = all (l == 0 ? m : 0.0f), g = all (gain), inverse = all (inv), perTop = all (1.0f / top), slow = all (first ? 1.0f : glide_);
            for (int n = 0; n < until; n += 4)
            {
                const auto i = (size_t) n;
                // Angle of a sample, and its sine and cosine as series around a quarter of a turn.
                const F4 f = low (load (&ratio[i]) * all ((float) turn), all (0.49f)), q = f * all ((float) (2.0 * kPi)) - all ((float) (0.5 * kPi)), q2 = q * q;
                const F4 co = one + q2 * (all (-0.5f) + q2 * (all (1.0f / 24.0f) + q2 * (all (-1.0f / 720.0f) + q2 * (all (1.0f / 40320.0f) + q2 * (all (-1.0f / 3628800.0f) + q2 * all (1.0f / 479001600.0f))))));
                const F4 si = q * (one + q2 * (all (-1.0f / 6.0f) + q2 * (all (1.0f / 120.0f) + q2 * (all (-1.0f / 5040.0f) + q2 * (all (1.0f / 362880.0f) + q2 * all (-1.0f / 39916800.0f))))));
                store (&y.turnS[i], co); store (&y.turnC[i], zero - si);
                const F4 s = load (&y.s[i]), c = load (&y.c[i]), r = all (1.5f) - all (0.5f) * (s * s + c * c); store (&y.s[i], s * r); store (&y.c[i], c * r);   // back to length one

                const F4 level = load (&y.level[i]) * (one - slow) + load (&y.goal[i]) * slow; store (&y.level[i], level);
                const F4 e0 = load (&y.env[i]) * load (&y.fall[i]), e = e0 + mm * (load (&other.env[i]) * load (&other.fall[i]) - e0), env = one + depth * (e - one);
                const F4 x = load (&number[i]) * perTop, x2 = x * x, soft = one / (one + x2 * x2);
                const F4 edge = high (zero, low (one, (all (0.45f) - f) * all (20.0f)));
                const F4 want = level * high (zero, env) * load (&shape_[li][i]) * soft * load (&filter[i]) * edge * g;
                store (&y.step[i], (want - load (&y.amp[i])) * inverse);
            }
            for (int n = 0; n < count; ++n) if (y.amp[(size_t) n] + y.step[(size_t) n] * (float) length_ > 1.0e-5f) ++sounding;
            y.count = until;

            const float place = now_[width] * 0.01f * std::clamp ((l == 0 ? -0.5f : 0.5f) + v.side, -1.0f, 1.0f), left = 1.0f - place, right = 1.0f + place;
            if (first) { y.left = left; y.right = right; }
            y.leftStep = (left - y.left) * inv; y.rightStep = (right - y.right) * inv;
        }
        if (v.serial == serial_) { shown_[0].store ((float) sounding, std::memory_order_relaxed); shown_[1].store (100.0f * m, std::memory_order_relaxed); shown_[2].store (shift, std::memory_order_relaxed); }
        if (v.let ? v.amp < 1.0e-5f : ! alive && ! v.dying && now_[partDepth] > 99.99f) v.on = false;
    }

    void run (Voice& v, float* left, float* right, int n) noexcept
    {
        while (n > 0)
        {
            if (v.tick == 0) { look (v); if (! v.on) return; v.tick = length_; }
            const int m = std::min (n, v.tick);
            for (auto& y : v.layer)
            {
                alignas (16) std::array<float, 4 * (size_t) kMostTick> sum {};
                for (size_t k = 0; k + 8 <= (size_t) y.count; k += 8)
                {
                    F4 s0 = load (&y.s[k]), c0 = load (&y.c[k]), a0 = load (&y.amp[k]), s1 = load (&y.s[k + 4]), c1 = load (&y.c[k + 4]), a1 = load (&y.amp[k + 4]);
                    const F4 ts0 = load (&y.turnS[k]), tc0 = load (&y.turnC[k]), d0 = load (&y.step[k]), ts1 = load (&y.turnS[k + 4]), tc1 = load (&y.turnC[k + 4]), d1 = load (&y.step[k + 4]);
                    for (int i = 0; i < m; ++i)
                    {
                        const F4 u0 = s0 * tc0 + c0 * ts0, u1 = s1 * tc1 + c1 * ts1; c0 = c0 * tc0 - s0 * ts0; c1 = c1 * tc1 - s1 * ts1; s0 = u0; s1 = u1; a0 = a0 + d0; a1 = a1 + d1;
                        float* o = &sum[4 * (size_t) i]; store (o, load (o) + s0 * a0 + s1 * a1);
                    }
                    store (&y.s[k], s0); store (&y.c[k], c0); store (&y.amp[k], a0); store (&y.s[k + 4], s1); store (&y.c[k + 4], c1); store (&y.amp[k + 4], a1);
                }
                for (int i = 0; i < m; ++i) { const float* o = &sum[4 * (size_t) i]; const float x = (o[0] + o[1]) + (o[2] + o[3]); y.left += y.leftStep; y.right += y.rightStep; left[i] += y.left * x; right[i] += y.right * x; }
            }
            left += m; right += m; n -= m; v.tick -= m;
        }
    }

    static constexpr float kOut = 0.4f;
    const Shelf* shelf_ = nullptr; std::array<std::array<float, kBands>, std::size (kCurves)> curves_ {};
    std::array<float, (size_t) kParams> want_ {}, now_ {}, least_ {}, most_ {};
    alignas (16) std::array<Row, 2> shape_ {}, shapeTo_ {}, ratio_ {}, ratioTo_ {}, height_ {}, heightTo_ {}, lose_ {};
    std::array<float, kBands> band_ {}, bandTo_ {};
    std::array<Voice, (size_t) kSlots> voice_ {}; std::array<float, 128> keyPress_ {};
    double fs_ = 48000.0, ffAt_ = 0.0, vibAt_ = 0.0; int length_ = 32, tick_ = 0, turn_ = 0; unsigned serial_ = 0; bool pedal_ = false, dirty_ = true;
    float dt_ = 0.001f, glide_ = 0.1f, bend_ = 0.0f, bendTo_ = 0.0f, mod_ = 0.0f, modTo_ = 0.0f, press_ = 0.0f, pressTo_ = 0.0f, breath_ = 0.0f, ffNow_ = 0.0f, vibNow_ = 0.0f;
    std::array<std::atomic<float>, 3> shown_ {}; std::array<std::array<std::atomic<float>, (size_t) kPartials>, 2> heard_ {}; bool shows_ = false;
    file::Swap<Drawn> swap_; std::unique_ptr<Drawn> drawn_; std::vector<PartialEdit> edits_;         // the last one on the control thread
};

ParamSpec choice (const char* id, const char* name, std::vector<std::string> names, int def) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.min = 0.0f; p.max = (float) names.size() - 1.0f; p.def = (float) def; p.choices = std::move (names); return p; }
ParamSpec dial (const char* id, const char* name, Unit unit, float min, float max, float def, float skew = 1.0f, bool sync = false) { ParamSpec p; p.id = id; p.name = name; p.unit = unit; p.min = min; p.max = max; p.def = def; p.skew = skew; p.tempoSync = sync; return p; }
} // namespace

void addPartialBank (mr::Registry& registry)
{
    EffectInfo i; i.id = "synth.partial-bank"; i.name = "Partial Bank"; i.category = "Instrument"; i.reference = "Kawai K5000S"; i.instrument = true; i.method = Method::behavioural;
    i.note = "After the published structure: sources of 64 sines, each with a level and a looping course of its own, and a formant filter of 128 bands that moves over them. "
             "Two sources instead of six, no sampled attacks, no resonant filter behind and no effects; the levels, courses and curves are our own.";
    std::vector<std::string> names, curves; for (const auto& s : kSounds) names.push_back (s.name); for (const char* c : kCurves) curves.push_back (c);
    using U = Unit;
    i.params = {
        choice ("sound", "Sound", names, 0), dial ("morph", "Morph", U::percent, 0, 100, 0), dial ("bright", "Brightness, partials", U::none, 1, 128, 40, 0.4f), dial ("even-odd", "Even / Odd", U::percent, -100, 100, 0),
        dial ("ff-bias", "FF Bias", U::semitones, -48, 48, 0), dial ("ff-depth", "FF Depth", U::percent, 0, 100, 60), choice ("ff-shape", "Formant filter", curves, 0), dial ("ff-env", "FF Envelope", U::semitones, -48, 48, 7), dial ("ff-lfo", "FF LFO", U::semitones, 0, 24, 1.5f), dial ("ff-speed", "FF Speed", U::hertz, 0.03f, 20, 0.35f, 0.35f, true), dial ("ff-key", "FF Key follow", U::percent, 0, 100, 0),
        dial ("harm-low", "Harm Lo", U::decibel, -24, 12, 0), dial ("harm-high", "Harm Hi", U::decibel, -24, 12, 0), dial ("tilt", "Tilt, dB per octave", U::none, -12, 6, 0), dial ("comb", "Comb", U::percent, 0, 100, 0), dial ("comb-space", "Comb spacing, partials", U::none, 2, 16, 5),
        dial ("stretch", "Stretch", U::none, 0, 10, 0), dial ("slope", "Highs die first", U::none, 0, 10, 0), dial ("part-time", "Partial times", U::percent, 20, 500, 100, 0.4f), dial ("part-depth", "Partial envelopes", U::percent, 0, 100, 100),
        dial ("balance", "Source 1 / 2", U::percent, 0, 100, 35), dial ("detune", "Source 2 detune", U::cents, -50, 50, 6), choice ("group", "Source 2 partials", { "1 to 64", "65 to 128", "1 to 64, octave up", "1 to 64, octave down", "1 to 64, fifth up" }, 0),
        dial ("morph-env", "Morph Envelope", U::percent, -100, 100, 0), dial ("morph-lfo", "Morph LFO", U::percent, 0, 100, 0),
        dial ("mod-attack", "Envelope Attack", U::milliseconds, 1, 10000, 60, 0.25f), dial ("mod-decay", "Envelope Decay", U::milliseconds, 5, 20000, 900, 0.25f), dial ("mod-sustain", "Envelope Sustain", U::percent, 0, 100, 20),
        dial ("attack", "Attack", U::milliseconds, 1, 10000, 4, 0.25f), dial ("decay", "Decay", U::milliseconds, 5, 20000, 1500, 0.25f), dial ("sustain", "Sustain", U::percent, 0, 100, 80), dial ("release", "Release", U::milliseconds, 5, 8000, 350, 0.3f),
        dial ("vibrato", "Vibrato", U::cents, 0, 100, 0, 0.5f), dial ("vib-speed", "Vibrato Speed", U::hertz, 0.1f, 12, 5.2f, 0.5f),
        choice ("wheel", "Wheel", { "Vibrato", "Morph", "Formants up", "Brightness" }, 0), choice ("touch", "Touch", { "Nothing", "Vibrato", "Morph", "Formants up", "Brightness", "Loudness" }, 3),
        dial ("vel-bright", "Velocity Brightness", U::percent, 0, 100, 50), dial ("vel-loud", "Velocity Loudness", U::percent, 0, 100, 60), dial ("width", "Width", U::percent, 0, 100, 40) };
    registry.add ({ i, [i] { return std::make_unique<PartialBank> (i); } });
}
} // namespace mr::synth
