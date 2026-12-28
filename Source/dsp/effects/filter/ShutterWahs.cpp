// Two wahs without a pot: the treadle moves a shutter between a lamp and a photocell.
//
// What that does to the foot is in here for both. The light grows with the opening of the shutter, not with
// the angle, so there is little at the heel and a rush in the middle; the cell answers a flash in
// milliseconds and forgets it in tens of them, so the way back is rounder than the way down.
//
// Shutter Wah   one peak of the same width everywhere: broad and full at the heel, narrow and shouting at the toe,
//               over a floor of the plain signal; and a level that reaches past the supply.
// Spring Wah    a resonant low-pass that keeps the bottom, with a second, fixed hump of the throat; the treadle
//               springs back, and at the heel the pedal lets the plain signal through by itself, after a delay.
#include "FilterBlock.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
// Foot in, 0 to 1; light on the cell out, 0 to 1.
class Shutter
{
public:
    void prepare (double rate) noexcept { up_ = 1.0 - std::exp (-1.0 / (0.004 * rate)); down_ = 1.0 - std::exp (-1.0 / (0.022 * rate)); }
    void snap (double foot) noexcept { cell_ = light (foot); }
    double process (double foot) noexcept { const double goal = light (foot); cell_ += (goal > cell_ ? up_ : down_ * (0.35 + cell_)) * (goal - cell_); return cell_; }
    static double light (double t) noexcept { return t * t * (3.0 - 2.0 * t) * 0.75 + 0.25 * t; }
private:
    double up_ = 1.0, down_ = 1.0, cell_ = 0.0;
};

struct Pole2                                        // trapezoidal two-integrator filter
{
    double b = 0.0, l = 0.0, fb = 0.0, fl = 0.0;
    struct Out { double low, band, high; };
    void reset() noexcept { *this = {}; }
    Out run (double x, double g, double damp) noexcept
    {
        const double hb = b + g * fb, hl = l + g * fl; b = (hb + g * (x - hl)) / (1.0 + g * (damp + g)); l = hl + g * b;
        const double h = x - l - damp * b; fb = h; fl = b; return { l, b, h };
    }
};

class ShutterWah : public FilterBlock
{
public:
    enum Param { position, wahLevel, mix, min, max };
    explicit ShutterWah (const EffectInfo& i) : FilterBlock (i, kOver) { glide (position, 8.0); }
    double tailSeconds() const noexcept override { return 0.1; }
protected:
    static constexpr int kOver = 2;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.shutter.prepare (rate()); s.thump.set (rate(), 70.0); } }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.pole.reset(); s.thump.reset(); s.shutter.snap (foot (1.0)); s.g = tune (s.shutter.process (foot (1.0))); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { const double m = value (mix) / 100.0; return { m, 1.0 - m }; }
    void control() noexcept override { gain_ = blendLog (0.25, 9.0, value (wahLevel) / 10.0); }
    double foot (double t) const noexcept { return limitedTravel (between (position, t) / 10.0, value (min), value (max)); }
    double tune (double light) const noexcept { return std::tan (kPi * blendLog (330.0, 2500.0, light) / (rate() * kOver)); }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side]; constexpr Rail supply { 4.0, 1.4 };
        const double width = 2.0 * std::tan (kPi * 230.0 / (rate() * kOver));              // hertz between the shoulders, at every place
        for (int i = 0; i < n; ++i)
        {
            const double g = tune (s.shutter.process (foot ((place() + i + 1) * (1.0 / kTick)))), step = (g - s.g) / kOver;
            out[i] = s.over.process ((in[i] - 0.6 * s.thump.low (in[i])) * kFullScaleVolts, [&] (double x)
            {
                s.g += step; const double damp = width / (2.0 * s.g) * 1.0; const auto y = s.pole.run (x, s.g, damp);
                return supply (gain_ * (2.6 * damp * y.band + 0.20 * y.low));
            }) / kFullScaleVolts;
        }
    }
private:
    struct Side { dsp::Oversampler over; Pole2 pole; Shutter shutter; dsp::OnePole thump; double g = 0.01; };
    std::array<Side, 2> side_;
    double gain_ = 1.0;
};

class SpringWah : public FilterBlock
{
public:
    enum Param { position, contourMode, contour, contourLevel, offDelay, level };
    explicit SpringWah (const EffectInfo& i) : FilterBlock (i, kOver) { glide (position, 8.0); }
    double tailSeconds() const noexcept override { return 0.1; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Wah"; }                     // 1 while it is in
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }
protected:
    static constexpr int kOver = 2;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.dry.setFactor (kOver); s.shutter.prepare (rate()); } fade_ = 1.0 - std::exp (-1.0 / (0.006 * rate())); }
    void clear() noexcept override
    {
        away_ = value (position) > kHeel ? 0.0 : 1.0e9; in_ = value (position) > kHeel ? 1.0 : 0.0; shape_ = isOn (contourMode) ? 1.0 : 0.0; control();
        for (auto& s : side_) { s.over.reset(); s.dry.reset(); s.pole.reset(); s.throat.reset(); s.shelf.reset(); s.shutter.snap (value (position) / 10.0); s.g = tune (s.shutter.process (value (position) / 10.0)); s.in = in_; }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override
    {
        // The foot leaves the heel: in at once. It comes back: out when the time is over.
        away_ = value (position) > kHeel ? 0.0 : away_ + 1.0 / tickRate();
        in_ = away_ <= value (offDelay) * 0.001 ? 1.0 : 0.0;
        shape_ += (fresh() ? 1.0 : 1.0 - std::exp (-200.0 / tickRate())) * ((isOn (contourMode) ? 1.0 : 0.0) - shape_);
        // Contour shelves: to the left it takes the highs of the wah, to the right its lows.
        tilt_ = shape_ * (value (contour) - 5.0) / 5.0; gain_ = dsp::dbToGain (shape_ * value (contourLevel));
        for (auto& s : side_) { s.shelf.set (rate() * kOver, 750.0); s.throat.bandpass (rate() * kOver, 620.0, 1.1); }
        if (at_++ % 32 == 0) shown_.store ((float) in_, std::memory_order_relaxed);
    }
    double tune (double light) const noexcept { return std::tan (kPi * blendLog (260.0, 1750.0, light) / (rate() * kOver)); }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side]; constexpr Rail supply { 4.0, 2.2 };
        const double lows = dsp::dbToGain (std::min (0.0, -9.0 * tilt_)), highs = dsp::dbToGain (std::min (0.0, 9.0 * tilt_)), lift = gain_ * dsp::dbToGain (3.0 * std::abs (tilt_));
        for (int i = 0; i < n; ++i)
        {
            const double g = tune (s.shutter.process (between (position, (place() + i + 1) * (1.0 / kTick)) / 10.0)), step = (g - s.g) / kOver;
            const double wet = s.over.process (in[i] * kFullScaleVolts, [&] (double x)
            {
                s.g += step; const auto y = s.pole.run (x, s.g, 0.19);
                const double w = 0.42 * y.low + 0.30 * y.band + 0.35 * s.throat.process (x), l = s.shelf.low (w);
                return supply (lift * (lows * l + highs * (w - l)));
            }) / kFullScaleVolts, plain = s.dry.process (in[i], [] (double v) { return v; });
            s.in += fade_ * (in_ - s.in); if (std::abs (in_ - s.in) < 1.0e-5) s.in = in_;
            out[i] = s.in * wet + (1.0 - s.in) * plain;
        }
    }
private:
    static constexpr double kHeel = 0.15;
    struct Side { dsp::Oversampler over, dry; Pole2 pole; Shutter shutter; dsp::Biquad throat; dsp::OnePole shelf; double g = 0.01, in = 1.0; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double away_ = 0.0, in_ = 1.0, shape_ = 0.0, tilt_ = 0.0, gain_ = 1.0, fade_ = 1.0;
    int at_ = 0;
};
} // namespace

void addShutterWahs (Registry& r)
{
    {
        EffectInfo i;
        i.id = "filter.wah-shutter"; i.name = "Shutter Wah"; i.category = "Filter"; i.reference = "Morley PWO Power Wah";
        i.method = Method::behavioural;
        i.note = "The lamp, the shutter and the photocell, and what they do to the foot, are modelled from the maker's description: a wide sweep from the lows to a small amp's shout, and Wah Level from soft to overdriven. "
                 "The circuit could not be found: 330 Hz to 2.5 kHz, a peak 230 Hz wide and the times of the cell are ours. Mix, Heel and Toe are additions.";
        i.params = { knob ("position", "Pedal", 5.0f), knob ("wahLevel", "Wah Level", 5.5f), percent ("mix", "Mix", 100.0f), percent ("min", "Heel", 0.0f), percent ("max", "Toe", 100.0f) };
        addBlock<ShutterWah> (r, i);
    }
    {
        EffectInfo i;
        i.id = "filter.wah-spring"; i.name = "Spring Wah"; i.category = "Filter"; i.reference = "Morley Bad Horsie 2";
        i.method = Method::behavioural;
        i.note = "After the maker's manual: no switch, the wah is in as soon as the foot leaves the heel and goes out after an adjustable time, one second from the factory and up to 3.5; the Contour mode shelves the tone and sets a level of its own. "
                 "With Contour mode off it is the first Bad Horsie. The circuit is not published: the sweep of 260 Hz to 1.75 kHz, the bottom it keeps and the fixed hump at 620 Hz are ours. Level is an addition.";
        ParamSpec off = logDial ("offDelay", "Off Delay", Unit::milliseconds, 1.0f, 3500.0f, 1000.0f); off.skew = middleSkew (1.0, 3500.0, 1000.0);
        i.params = { knob ("position", "Pedal", 5.0f), toggle ("contourMode", "Contour Mode", false), knob ("contour", "Contour", 5.0f), decibels ("contourLevel", "Contour Level", -15.0f, 15.0f, 0.0f), off, decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
        addBlock<SpringWah> (r, i);
    }
}
} // namespace mr::filter
