// Sheet Metal: a plate reverb that is a plate. No delay lines and no feedback: two thousand
// resonances of a thin sheet, each with its own pitch, decay and place on the sheet.
//
// The pitches are those of bending waves in a rectangular sheet, f ~ (m/a)^2 + (n/b)^2, stiffened by
// tension; the loudness and sign of each resonance come from its shape at the driver and at the two
// pickups. A real sheet of steel has some fifteen thousand below 12 kHz. Up to about 1 kHz nearly all
// of them are here; above, where the ear hears bands and no longer single tones, every so many.
// High waves travel faster than low ones, so every attack opens with the short chirp of a plate.
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using namespace studio;

struct Metal
{
    const char* name;
    double density;                                         // resonances per hertz against 0.5 mm steel
    double low, lowHz, highHz, slope;                       // decay at the bottom against the middle; where the highs start to fade sooner, and how fast
    double tilt;                                            // dB per octave from 1 kHz
    bool sides;                                             // left drives one half of the resonances, right the other
};
constexpr Metal kMetals[]
{
    { "Steel",      1.00, 1.15, 220, 5200, 1.5,  0.0, true },
    { "Chrome",     1.00, 0.95, 200, 7500, 1.5,  0.8, true },
    { "Brass",      0.75, 0.80, 260, 9000, 1.3,  1.1, true },
    { "Cobalt",     1.10, 1.45, 330, 3400, 1.6, -1.0, true },
    { "Aluminum",   1.70, 1.00, 180, 6500, 1.4,  0.4, true },
    { "Copper",     1.90, 1.25, 260, 4200, 1.5, -0.4, true },
    { "Gold Foil",  2.60, 0.85, 200, 12000, 1.2, 0.6, false },
    { "Titanium",   0.90, 0.90, 200, 8500, 1.4,  0.6, false },
    { "Osmium",     1.30, 1.70, 300, 2900, 1.5, -1.6, false },
    { "Silver",     1.40, 0.90, 200, 14000, 1.2, 1.4, false },
    { "Lead Glass", 2.20, 1.10, 240, 6000, 1.1,  0.0, true }
};

class Sheet
{
public:
    static constexpr int N = 2048, kBatch = 64;
    void prepare (double fs)
    {
        fs_ = fs;
        // All resonances of the sheet in order of pitch, with the driver and the pickups off every axis.
        constexpr double top = 13000.0 / kUnit * 1.6;       // in units of (n/b)^2; enough for the largest density used below
        std::vector<Shape> all;
        for (int m = 1; 0.25 * m * m < top; ++m)
            for (int n = 1; 0.25 * m * m + n * n < top; ++n)
            {
                const auto shape = [m, n] (double x, double y) { return std::sin (m * kPi * x) * std::sin (n * kPi * y); };
                const double in = shape (0.4137, 0.3719), l = in * shape (0.1873, 0.6791), r = in * shape (0.7931, 0.2937);
                const auto even = [] (double g) { return (float) std::copysign (std::pow (std::abs (g), 0.4), g); }; // none left out entirely
                all.push_back ({ (float) (0.25 * m * m + n * n), even (l), even (r) });
            }
        std::sort (all.begin(), all.end(), [] (const Shape& a, const Shape& b) { return a.k < b.k; });
        shape_ = std::move (all);
        level_.prepare (fs, 60.0);
    }
    void clear() noexcept { for (int i = 0; i < N; ++i) re_[i] = im_[i] = 0.0f; }
    void set (int metal, double decay, double size, double tension, double highs, bool now) noexcept
    {
        metal_ = metal; decay_ = decay; size_ = size; tension_ = tension; highs_ = highs;
        energy_ = 0.0;
        // as loud as a guitar finds it: the low end counts most
        for (int i = 0; i < N; i += 32) { const Mode m = mode (i); energy_ += 40.0 * m.gain * m.gain * m.seconds / (1.0 + m.hz * m.hz / 2.5e5); }
        level_.set (0.54 * std::pow (27.6 / (fs_ * energy_), 0.5) * std::pow (std::clamp (decay / 2.0, 0.1, 8.0), 0.12));
        const std::array<double, 5> d { (double) metal, decay, size, tension, highs };
        if (now) { due_ = 0; for (int i = 0; i < N; ++i) tune (i); level_.snap(); heard_ = d; shut_ = false; gate_ = last_ = 1.0f; place_ = 0; return; }
        due_ = N; const auto off = [] (double a, double b) { return std::max (a, b) > 1.1 * std::min (a, b); };
        if (d[0] != heard_[0] || off (d[1], heard_[1]) || off (d[2], heard_[2]) || std::abs (d[3] - heard_[3]) > 0.08 || off (d[4], heard_[4])) shut_ = true;
    }
    // A change of metal or size runs through the resonances within a few ms. A small one is not heard; for a large one the plate
    // is hushed for that time, and goes on ringing underneath.
    void tick() noexcept
    {
        level_.tick(); const auto step = (float) (kGrid / (0.010 * fs_)); last_ = gate_; if (shut_) gate_ = std::max (0.0f, gate_ - step); else gate_ = std::min (1.0f, gate_ + step);
        if (shut_ && last_ > 0.0f) return;
        for (int k = 0; k < (shut_ ? 4 : 1) * kBatch && due_ > 0; ++k) { at_ = (at_ + 1) % N; tune (at_); --due_; }
        if (due_ == 0) { heard_ = { (double) metal_, decay_, size_, tension_, highs_ }; shut_ = false; }
    }
    void hush (float* l, float* r, int n) noexcept
    {
        if (last_ != 1.0f || gate_ != 1.0f) for (int t = 0; t < n; ++t) { const float g = last_ + (gate_ - last_) * (float) (place_ + t) / kGrid; l[t] *= g; r[t] *= g; }
        place_ = (place_ + n) % kGrid;
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        const bool sides = kMetals[metal_].sides;
        float x[kGrid], y[kGrid];
        for (int t = 0; t < n; ++t)
        {
            const float g = level_.next() , m = 0.5f * (l[t] + r[t]);
            x[t] = g * (sides ? l[t] : m) + 1.0e-15f; y[t] = g * (sides ? r[t] : m) + 1.0e-15f;
        }
#if defined (MR_STUDIO_AVX)
        __m256 a[kGrid], b[kGrid];
        for (int t = 0; t < n; ++t) a[t] = b[t] = _mm256_setzero_ps();
        for (int i = 0; i < N; i += 16)
        {
            const __m256 c0 = _mm256_load_ps (c_ + i), s0 = _mm256_load_ps (s_ + i), c1 = _mm256_load_ps (c_ + i + 8), s1 = _mm256_load_ps (s_ + i + 8);
            const __m256 l0 = _mm256_load_ps (toL_ + i), r0 = _mm256_load_ps (toR_ + i), l1 = _mm256_load_ps (toL_ + i + 8), r1 = _mm256_load_ps (toR_ + i + 8);
            __m256 p0 = _mm256_load_ps (re_ + i), q0 = _mm256_load_ps (im_ + i), p1 = _mm256_load_ps (re_ + i + 8), q1 = _mm256_load_ps (im_ + i + 8);
            for (int t = 0; t < n; ++t)
            {
                const __m256 u0 = _mm256_fmadd_ps (c0, p0, _mm256_fnmadd_ps (s0, q0, _mm256_broadcast_ss (x + t))), u1 = _mm256_fmadd_ps (c1, p1, _mm256_fnmadd_ps (s1, q1, _mm256_broadcast_ss (y + t)));
                q0 = _mm256_fmadd_ps (s0, p0, _mm256_mul_ps (c0, q0)); q1 = _mm256_fmadd_ps (s1, p1, _mm256_mul_ps (c1, q1));
                p0 = u0; p1 = u1;
                a[t] = _mm256_fmadd_ps (l0, p0, _mm256_fmadd_ps (l1, p1, a[t]));
                b[t] = _mm256_fmadd_ps (r0, p0, _mm256_fmadd_ps (r1, p1, b[t]));
            }
            _mm256_store_ps (re_ + i, p0); _mm256_store_ps (im_ + i, q0); _mm256_store_ps (re_ + i + 8, p1); _mm256_store_ps (im_ + i + 8, q1);
        }
        for (int t = 0; t < n; ++t)
        {
            const __m256 h = _mm256_hadd_ps (a[t], b[t]), k = _mm256_hadd_ps (h, h);
            const __m128 s = _mm_add_ps (_mm256_castps256_ps128 (k), _mm256_extractf128_ps (k, 1));
            outL[t] = _mm_cvtss_f32 (s); outR[t] = _mm_cvtss_f32 (_mm_shuffle_ps (s, s, 1));
        }
#else
        for (int t = 0; t < n; ++t)
        {
            float a[8] {}, b[8] {};
            for (int i = 0; i < N; i += 16)
                for (int h = 0; h < 2; ++h)
                {
                    const float in = h == 0 ? x[t] : y[t]; const int j = i + 8 * h;
                    for (int k = 0; k < 8; ++k)
                    {
                        const float p = c_[j + k] * re_[j + k] - s_[j + k] * im_[j + k] + in, q = s_[j + k] * re_[j + k] + c_[j + k] * im_[j + k];
                        re_[j + k] = p; im_[j + k] = q; a[k] += toL_[j + k] * p; b[k] += toR_[j + k] * p;
                    }
                }
            float u = 0.0f, v = 0.0f;
            for (int k = 0; k < 8; ++k) { u += a[k]; v += b[k]; }
            outL[t] = u; outR[t] = v;
        }
#endif
    }

private:
    static constexpr double kUnit = 1.2, kPerHertz = 1.309;  // Hz of (n/b)^2 = 1 and resonances per hertz for 2 x 1 m of 0.5 mm steel
    struct Shape { float k, l, r; };
    struct Mode { double hz, seconds, gain; const Shape* shape; };

    Mode mode (int i) const noexcept
    {
        const Metal& metal = kMetals[metal_];
        // Neighbours in the vectors lie far apart in pitch, so both inputs reach every band.
        const double place = ((double) ((i * 797) % N) + 0.5) / N, top = std::min (12500.0, 0.42 * fs_), bend = 850.0;
        const double wanted = 24.0 + bend * (std::pow (1.0 + top / bend, place) - 1.0);
        const double dense = kPerHertz * metal.density * size_;
        const auto index = std::min ((size_t) (wanted * dense), shape_.size() - 1);
        // Past the end of the list the last shapes serve again; only the pitch goes on.
        const Shape& s = shape_[index];
        const double plain = (double) index + 1.0 >= (double) shape_.size() ? wanted : (double) s.k * kUnit * (kPerHertz / dense);
        const double hz = std::min (std::sqrt (plain * plain + plain * 420.0 * tension_ * tension_), 0.47 * fs_);
        const double lows = 1.0 + (metal.low - 1.0) / (1.0 + (hz / metal.lowHz) * (hz / metal.lowHz));
        const double seconds = decay_ * lows / (1.0 + std::pow (hz / (metal.highHz * highs_), metal.slope));
        const double here = 1.0 / (bend + wanted), gain = std::sqrt (0.001 / here) * std::pow (10.0, metal.tilt * std::log2 (hz / 1000.0) / 20.0);
        return { hz, std::max (seconds, 0.03), gain, &s };
    }
    void tune (int i) noexcept
    {
        const Mode m = mode (i);
        const double w = 2.0 * kPi * m.hz / fs_, r = std::exp (-6.9078 / (m.seconds * fs_));
        c_[i] = (float) (r * std::cos (w)); s_[i] = (float) (r * std::sin (w));
        toL_[i] = (float) (m.gain * m.shape->l); toR_[i] = (float) (m.gain * m.shape->r);
    }
    std::vector<Shape> shape_;
    double fs_ = 48000.0, decay_ = 2.0, size_ = 1.0, tension_ = 0.0, highs_ = 1.0, energy_ = 1.0;
    int metal_ = 0, due_ = 0, at_ = 0, place_ = 0;
    std::array<double, 5> heard_ {}; bool shut_ = false; float gate_ = 1.0f, last_ = 1.0f;
    Glide level_;
    alignas (32) float c_[N] {};
    alignas (32) float s_[N] {};
    alignas (32) float toL_[N] {};
    alignas (32) float toR_[N] {};
    alignas (32) float re_[N] {};
    alignas (32) float im_[N] {};
};

class StudioPlate : public ReverbBlock
{
public:
    enum { modeP, mixP, decayP, preP, sizeP, tensionP, highsP, widthP, depthP, rateP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override
    {
        sheet_.prepare (fs_); pre_.prepare (fs_, 500.0); low_.prepare (fs_); high_.prepare (fs_);
        width_.prepare (fs_, 20.0); share_.prepare (fs_, 40.0); reach_.prepare (fs_, 80.0); turn_.prepare (fs_);
        for (auto& l : line_) l.prepare (0.03 * fs_);
    }
    void clear() noexcept override { sheet_.clear(); pre_.clear(); low_.clear(); high_.clear(); turn_.reset(); for (auto& l : line_) l.reset(); }
    void settings (bool now) noexcept override
    {
        const std::array<double, 5> d { value (modeP), value (decayP), value (sizeP), value (tensionP), value (highsP) };
        if (now || d != last_) { last_ = d; sheet_.set (choice (modeP), d[1], 0.01 * d[2], 0.01 * d[3], 0.01 * d[4], now); }
        pre_.set (value (preP), now);
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min (value (highcutP), 0.45 * fs_), ! atMax (highcutP), now);
        width_.set (0.01 * value (widthP)); share_.set (std::min (1.0, 0.04 * value (depthP))); turn_.rate (value (rateP));
        reach_.set (0.00003 * value (depthP) * fs_ * std::pow (0.4 / std::max (0.1, value (rateP)), 0.7));
        if (now) { width_.snap(); share_.snap(); reach_.snap(); for (size_t k = 0; k < 4; ++k) at_[k].set (kAt[k] * fs_, true); }
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.05 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        trails (true, value (decayP) * 1.8 + 0.001 * value (preP) + 0.2);
    }
    void tick() noexcept override
    {
        sheet_.tick(); low_.tick(); high_.tick(); width_.tick(); share_.tick(); reach_.tick(); turn_.tick();
        for (size_t k = 0; k < 4; ++k) at_[k].tick (0.0, reach_.end() * turn_.at (0.25 * (double) k + (k > 1 ? 0.11 : 0.0)));
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float a[kGrid], b[kGrid];
        for (int i = 0; i < n; ++i) { a[i] = l[i]; b[i] = r[i]; }
        pre_.process (a, b, n);
        sheet_.run (a, b, outL, outR, n); sheet_.hush (outL, outR, n);
        for (int i = 0; i < n; ++i)
        {
            // two moving pickups per side take the stillness out of the resonances
            line_[0].write (outL[i]); line_[1].write (outR[i]);
            const float s = share_.next(), w = width_.next();
            const float x = 0.7071f * (line_[0].read (at_[0].next()) + line_[0].read (at_[1].next())), y = 0.7071f * (line_[1].read (at_[2].next()) + line_[1].read (at_[3].next()));
            const float p = outL[i] + s * (x - outL[i]), q = outR[i] + s * (y - outR[i]), m = 0.5f * (p + q), d = 0.5f * w * (p - q);
            outL[i] = m + d; outR[i] = m - d;
        }
        low_.process (outL, outR, n); high_.process (outL, outR, n);
    }
private:
    static constexpr double kAt[4] { 0.0043, 0.0121, 0.0051, 0.0113 };
    Sheet sheet_;
    std::array<double, 5> last_ {};
    PreDelay pre_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide width_, share_, reach_;
    Turn turn_;
    std::array<Line, 2> line_;
    std::array<Place, 4> at_;
};
} // namespace

void addSheetMetal (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& m : kMetals) names.push_back (m.name);
    addTo<StudioPlate> (r, "Reverb", { "reverb.sheet-metal", "Sheet Metal", "", "Valhalla DSP Plate",
        "Eleven metal sheets, each the sum of two thousand of its own resonances instead of delay lines. Our own design after the physics of thin plates and the published controls.",
        Method::behavioural,
        { choices ("mode", "Metal", names, 0), percent ("mix", "Mix", 40.0f), logParam ("decay", "Decay", Unit::seconds, 0.2f, 20.0f, 2.8f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 500.0f, 0.0f, true),
          logParam ("size", "Size", Unit::percent, 40.0f, 250.0f, 100.0f), percent ("tension", "Tension", 25.0f), logParam ("highs", "High Decay", Unit::percent, 25.0f, 400.0f, 100.0f),
          percent ("width", "Width", 100.0f), percent ("moddepth", "Mod Depth", 30.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 6.0f, 0.4f, true), lowCutParam (110.0f), highCutParam (14000.0f) } });
}
} // namespace mr::reverb
