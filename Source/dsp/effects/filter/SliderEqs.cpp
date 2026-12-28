// The two graphic equalisers that are circuits.
#include "FilterBlock.h"
#include "SliderCircuits.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
// Slider positions run from -1 to 1 and are proportional to the shown value. The level
// comes after the last slider.
template <int Bands>
class SliderEq : public FilterBlock
{
public:
    explicit SliderEq (const EffectInfo& i) : FilterBlock (i, kOver), scale_ (0.5 / i.params[0].max)
    {
        for (int k = 0; k <= Bands; ++k) glide (k, 20.0);
    }

protected:
    static constexpr int kOver = 4;             // the 16 kHz band wants a straight frequency axis
    struct Side { SliderStage<Bands> stage; dsp::Oversampler over; dsp::OnePole before, after; };

    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); build (s, rate() * kOver); } }
    virtual void build (Side&, double sampleRate) noexcept = 0;
    void clear() noexcept override { for (auto& s : side_) { s.stage.reset(); s.over.reset(); s.before.reset(); s.after.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (Bands)), 0.0 }; }
    void control() noexcept override {}
    void slide (Side& s, int i) const noexcept
    {
        if (! turning() || (place() + i) % 4 != 0) return;
        const double t = (double) (place() + i + 4) / kTick;
        for (int k = 0; k < Bands; ++k) if (moved (k)) s.stage.setSlider (k, 0.5 + scale_ * between (k, t));
    }
    std::array<Side, 2> side_;

private:
    const double scale_;
};

class GyratorTen : public SliderEq<kGyratorBands>
{
public:
    using SliderEq::SliderEq;
    double tailSeconds() const noexcept override { return 0.1; }
protected:
    void build (Side& s, double sampleRate) noexcept override { buildGyratorTen (s.stage, sampleRate); }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            slide (s, i);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.stage.process (v); }) / kFullScaleVolts;
        }
    }
};

class CoilFive : public SliderEq<kCoilBands>
{
public:
    using SliderEq::SliderEq;
    double tailSeconds() const noexcept override { return 0.3; }
protected:
    void build (Side& s, double sampleRate) noexcept override
    {
        buildCoilFive (s.stage, sampleRate);
        s.before.set (rate(), 1.0 / (2.0 * kPi * 0.1e-6 * parallel (470.0e3, 1.0e6)));  // 0.1 uF into the follower's bias
        s.after.set (rate(), 1.0 / (2.0 * kPi * 1.0e-6 * 1.0e6));                       // 1 uF into the next stage, taken as 1 M
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            slide (s, i);
            out[i] = s.after.high (s.over.process (s.before.high (in[i] * kFullScaleVolts), [&s] (double v) { return s.stage.process (v); })) / kFullScaleVolts;
        }
    }
};
} // namespace

void addGyratorTen (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-gyrator10"; i.name = "Gyrator Ten"; i.category = "EQ"; i.reference = "MXR M-108 Ten Band Graphic Equalizer";
    i.method = Method::circuit;
    i.note = "The amplifier, all ten sliders and their simulated coils are solved together with the values of an owner's drawing, so the bands act on each other and a slider does little until its last quarter, "
             "as in the original. The amplifier clips at 13.5 V; the followers inside the coils do not. Left out: the input buffer and a treble boost and cut that cancel within 1 dB.";
    int k = 0;
    for (const char* name : { "31.2 Hz", "62.5 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz" }) i.params.push_back (decibels ("b" + std::to_string (++k), name, -12.0f, 12.0f, 0.0f));
    i.params.push_back (decibels ("level", "Level", -24.0f, 12.0f, 0.0f));
    addBlock<GyratorTen> (r, i);
}

void addCoilFive (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-coil5"; i.name = "Coil Five"; i.category = "EQ"; i.reference = "MESA/Boogie Mark IV five-band graphic EQ";
    i.method = Method::circuit;
    i.note = "Sliders, coils, capacitors and coupling parts from the factory drawing, solved together. The three-transistor amplifier is an ideal one that clips where the original runs into its supply, "
             "14 V up and 8 V down; the follower in front of it is ideal; two compensation capacitors of 10 pF are left out. The coils have the winding resistances a parts dealer gives for them, 1 to 15 ohm, and no core loss.";
    int k = 0;
    for (const char* name : { "80 Hz", "240 Hz", "750 Hz", "2.2 kHz", "6.6 kHz" })
    {
        ParamSpec p = percent ("b" + std::to_string (++k), name, 0.0f);
        p.min = -100.0f;
        i.params.push_back (p);
    }
    i.params.push_back (decibels ("level", "Level", -24.0f, 12.0f, 0.0f));
    addBlock<CoilFive> (r, i);
}
} // namespace mr::filter
