// Two graphic equalisers the size of a pedal.
//
// Compact Seven: seven sliders of 10k between the two inputs of one op-amp. On six of them hangs a
// coil made from a follower, on the last one only 47 nF and 820 ohms, so its band is a shelf. In front stands an amplifier
// that lifts the treble by up to 21 dB, behind it a network that takes it back: the hiss goes, and so
// does the room. A bright boost clips here long before a dull one.
//
// Small Six: six sliders on one supply of nine volts, without that detour. Its drawing is not published; the bands are
// a second-order bell each round one op-amp, set to the frequencies and the 18 dB of the data sheet.
#include "FilterBlock.h"
#include "../../core/CircuitEffect.h"

namespace mr::filter
{
namespace
{
// Every slider ends in something in series to ground. After the trapezoidal rule that is a conductance G
// towards a voltage e from the past, and the whole bank has two unknowns: the op-amp's inputs p and m.
template <int Bands>
class SliderBank
{
public:
    // Capacitor `first`, then a follower's coil: `loss`, `second` and `ohms`. Without `second`: the loss alone.
    void setLeg (int k, double loss, double ohms, double first, double second, double fs) noexcept
    {
        Leg& l = legs_[(size_t) k]; const double z1 = 0.5 / (fs * first), z2 = second > 0.0 ? 0.5 / (fs * second) : 0.0;
        const double part = second > 0.0 ? 1.0 / (loss + z2) : 0.0, share = 2.0 * z2 * part;
        l.g = 1.0 / (z1 + (second > 0.0 ? (z2 + ohms) * loss * part : loss));
        l.reach = (loss - ohms) * part; l.x1 = 2.0 * z1; l.y0 = 1.0 - share; l.y1 = share * loss;
    }
    void setAmplifier (double source, double track, Rail rail) noexcept { r_ = source; track_ = track; rail_ = rail; }
    void setSlider (int k, double t) noexcept
    {
        Leg& l = legs_[(size_t) k]; t = std::clamp (t, 0.0, 1.0); l.a = 1.0 / (track_ * t + 1.0); l.b = 1.0 / (track_ * (1.0 - t) + 1.0); stale_ = true;
    }
    void reset() noexcept { for (auto& l : legs_) l.x = l.y = 0.0; }
    double process (double in) noexcept
    {
        if (stale_) gather();
        double fromP = in / r_, fromM = 0.0;
        for (auto& l : legs_) { l.e = l.x + l.reach * l.y; fromP += l.ap * l.e; fromM += l.bp * l.e; }
        double p = fromP * alone_, m = p; const double free = m + r_ * (m * (mm_ - pm_) - fromM), out = rail_ (free);
        if (out != free) { const double back = out / r_ + fromM; p = (fromP * mmr_ + back * pm_) * both_; m = (back * ppr_ + fromP * pm_) * both_; }
        for (auto& l : legs_)
        {
            const double i = l.g * (l.d * (l.a * p + l.b * m + l.g * l.e) - l.e);
            l.x += l.x1 * i; l.y = l.y0 * l.y + l.y1 * i;
        }
        return out;
    }
private:
    struct Leg { double g = 0, reach = 0, x1 = 0, y0 = 0, y1 = 0, a = 0, b = 0, d = 0, ap = 0, bp = 0, x = 0, y = 0, e = 0; };
    void gather() noexcept
    {
        double pp = 0.0; pm_ = mm_ = 0.0;
        for (auto& l : legs_)
        {
            l.d = 1.0 / (l.a + l.b + l.g); pp += l.a * (1.0 - l.a * l.d); pm_ += l.a * l.b * l.d; mm_ += l.b * (1.0 - l.b * l.d);
            l.ap = l.a * l.d * l.g; l.bp = l.b * l.d * l.g;
        }
        ppr_ = 1.0 / r_ + pp; mmr_ = 1.0 / r_ + mm_; alone_ = 1.0 / (ppr_ - pm_); both_ = 1.0 / (ppr_ * mmr_ - pm_ * pm_); stale_ = false;
    }
    std::array<Leg, Bands> legs_ {};
    Rail rail_;
    double r_ = 3.3e3, track_ = 10.0e3, pm_ = 0.0, mm_ = 0.0, ppr_ = 1.0, mmr_ = 1.0, alone_ = 1.0, both_ = 1.0;
    bool stale_ = true;
};

struct Band { double loss, ohms, first, second; };

// --- Compact Seven ------------------------------------------------------------------------
class CompactSeven : public FilterBlock
{
public:
    static constexpr int kBands = 7, kLevel = 7;
    explicit CompactSeven (const EffectInfo& i) : FilterBlock (i, kOver) { for (int k = 0; k <= kLevel; ++k) glide (k, 20.0); }
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    static constexpr int kOver = 4;
    static constexpr Band kParts[kBands] {
        { 330.0, 100.0e3, 1.5e-6, 56.0e-9 }, { 330.0, 82.0e3, 0.68e-6, 33.0e-9 }, { 330.0, 100.0e3, 0.33e-6, 15.0e-9 }, { 330.0, 100.0e3, 0.15e-6, 8.2e-9 },
        { 330.0, 82.0e3, 0.1e-6, 3.9e-9 }, { 330.0, 82.0e3, 39.0e-9, 2.2e-9 }, { 820.0, 0.0, 47.0e-9, 0.0 } };
    static constexpr Rail kRail { 3.9, 0.5 };       // op-amps round 4.5 V
    struct Side
    {
        SliderBank<kBands> bank; dsp::Oversampler over; double lift = 0.0, drop = 0.0, held = 0.0;
        double low = 1.0, high = 1.0;               // the level slider's two halves
    };

    void start() override
    {
        const double fs = rate() * kOver;
        for (auto& s : side_) { s.over.setFactor (kOver); s.bank.setAmplifier (3.3e3, 10.0e3, kRail); for (int k = 0; k < kBands; ++k) s.bank.setLeg (k, kParts[k].loss, kParts[k].ohms, kParts[k].first, kParts[k].second, fs); }
        rIn_ = 0.5 / (fs * 15.0e-9); gIn_ = 1.0 / (470.0 + rIn_); rLevel_ = 0.5 / (fs * 10.0e-6);
    }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.bank.reset(); s.lift = s.drop = s.held = 0.0; } }
    void follow() noexcept override { side_[1] = side_[0]; }
    void control() noexcept override {}
    void slide (Side& s, int i) const noexcept
    {
        if (! turning() || (place() + i) % 4 != 0) return;
        const double t = (double) (place() + i + 4) / kTick;
        for (int k = 0; k < kBands; ++k) if (moved (k)) s.bank.setSlider (k, 0.5 + between (k, t) / 30.0);
        const double p = std::clamp (0.5 + between (kLevel, t) / 30.0, 0.0, 1.0); s.low = 10.0e3 * p + 1.0; s.high = 10.0e3 * (1.0 - p) + 1.0;
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            slide (s, i);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double x)
            {
                // 4.7k over 470 ohms and 15 nF
                const double leg = (x - s.lift) * gIn_; s.lift += 2.0 * rIn_ * leg;
                const double bright = kRail (x + 4.7e3 * leg);
                // Level: the same trick with one slider and no coil. p, m: the op-amp's inputs, both at v while it works.
                const double gl = 1.0 / s.low, gh = 1.0 / s.high, gw = 1.0 / (2.2e3 + rLevel_), star = 1.0 / (gl + gh + gw);
                const double ga = 1.0 / 10.0e3, v = (ga * bright + gl * star * gw * s.held) / (ga + gl - gl * star * (gl + gh));
                const double w = star * ((gl + gh) * v + gw * s.held), after = kRail (v + 10.0e3 * gh * (v - w));
                s.held += 2.0 * rLevel_ * gw * (w - s.held);
                const double y = s.bank.process (after);
                // 4.7k into 470 ohms and 15 nF
                const double i2 = (y - s.drop) / (5.17e3 + rIn_), z = s.drop + i2 * (470.0 + rIn_); s.drop += 2.0 * rIn_ * i2;
                return z;
            }) / kFullScaleVolts;
        }
    }
private:
    std::array<Side, 2> side_;
    double rIn_ = 0.0, gIn_ = 0.0, rLevel_ = 0.0;
};

// --- Small Six -------------------------------------------------------------------------------
class SmallSix : public FilterBlock
{
public:
    static constexpr int kBands = 6;
    explicit SmallSix (const EffectInfo& i) : FilterBlock (i, kOver) { for (int k = 0; k <= kBands; ++k) glide (k, 20.0); }
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    static constexpr int kOver = 2;
    static constexpr double kSource = 3.3e3, kLeg = 200.0;
    static constexpr Rail kRail { 3.4, 0.8 };       // one battery, op-amps of low current
    struct Side { SliderBank<kBands> bank; dsp::Oversampler over; };
    void start() override
    {
        const double fs = rate() * kOver; constexpr double hz[kBands] { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0 };
        for (auto& s : side_)
        {
            // Q of 2.4 for the coil, so that two neighbours at the top stay one hill. The source resistor gives a slider alone its 18 dB.
            s.over.setFactor (kOver); s.bank.setAmplifier (kSource, 25.0e3, kRail);
            for (int k = 0; k < kBands; ++k)
            {
                const double w = 2.0 * std::tan (kPi * hz[k] / fs) * fs, q = 2.4, henries = q * kLeg / w, farads = 1.0 / (w * w * henries);
                s.bank.setLeg (k, kLeg, 100.0e3, farads, henries / (kLeg * 100.0e3), fs);
            }
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.bank.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (kBands)), 0.0 }; }
    void control() noexcept override {}
    // The slider's track has a flat middle: a straight one would do little until its last quarter.
    static double bent (double db) noexcept { const double t = db / 18.0, a = std::abs (t); return 0.5 + 0.5 * std::copysign (1.0 - std::pow (1.0 - a, 3.6), t); }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            if (turning() && (place() + i) % 4 == 0) for (int k = 0; k < kBands; ++k) if (moved (k)) s.bank.setSlider (k, bent (between (k, (double) (place() + i + 4) / kTick)));
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.bank.process (v); }) / kFullScaleVolts;
        }
    }
private:
    std::array<Side, 2> side_;
};
} // namespace

void addPocketEqs (Registry& r)
{
    {
        EffectInfo i;
        i.id = "filter.eq-compact7"; i.name = "Compact Seven"; i.category = "EQ"; i.reference = "BOSS GE-7 Equalizer";
        i.method = Method::circuit;
        i.note = "All seven sliders with their coils, the level stage, the treble lift in front and its counterpart behind are solved from published values, so neighbours act on each other and bright boosts run out of room first, as in the original. "
                 "Every amplifier stops 3.9 V from its rest. The hiss of the first units, the electronic bypass and the loss of the followers inside the coils are left out. The numbers on the sliders are the panel's: one slider alone at the top gives 14 to 16 dB, close to the 15 the maker prints.";
        int k = 0;
        for (const char* name : { "100 Hz", "200 Hz", "400 Hz", "800 Hz", "1.6 kHz", "3.2 kHz", "6.4 kHz" }) i.params.push_back (decibels ("b" + std::to_string (++k), name, -15.0f, 15.0f, 0.0f));
        i.params.push_back (decibels ("level", "Level", -15.0f, 15.0f, 0.0f));
        addBlock<CompactSeven> (r, i);
    }
    {
        EffectInfo i;
        i.id = "filter.eq-small6"; i.name = "Small Six"; i.category = "EQ"; i.reference = "MXR M-109 Six Band Graphic Equalizer";
        i.method = Method::behavioural;
        i.note = "Six sliders round one amplifier, solved together, at the frequencies and with the 18 dB of the maker's data sheet. The values inside are not published: the width of the bands, the feel of the sliders and the 3.4 V at which it clips on one battery are ours. "
                 "The pedal has no level control; Level is an addition.";
        int k = 0;
        for (const char* name : { "100 Hz", "200 Hz", "400 Hz", "800 Hz", "1.6 kHz", "3.2 kHz" }) i.params.push_back (decibels ("b" + std::to_string (++k), name, -18.0f, 18.0f, 0.0f));
        i.params.push_back (decibels ("level", "Level", -24.0f, 12.0f, 0.0f));
        addBlock<SmallSix> (r, i);
    }
}
} // namespace mr::filter
