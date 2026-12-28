// Envelope filter with a real envelope: attack, decay, depth and a listening device of its own.
//
// Where others follow the string, this one draws a curve. The string only fills a capacitor through
// Attack while Decay empties it at the same time, so the two are not independent: with Attack beyond
// Decay the capacitor never fills and nothing moves. The trigger can listen without the low end, or not at
// all; then Intensity is a treadle. The filter bites back: its resonance runs into a pair of diodes.
#include "FilterBlock.h"
#include "../dynamics/Kernel.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
class CourseCircuit
{
public:
    void prepare (double raised, int over) noexcept
    {
        const double rate = raised / over; fs_ = rate; perOver_ = 1.0 / over; wire_ = kPi / raised;
        half_.highpass (rate, 150.0, 0.7071); setTimes (0.01, 0.2); reset();
    }
    void setTimes (double attack, double decay) noexcept { fill_ = 1.0 - std::exp (-1.0 / (attack * fs_)); empty_ = std::exp (-1.0 / (decay * fs_)); }
    void setSense (double gain) noexcept { sense_ = gain; }
    void setColour (double q) noexcept   { damp_ = 1.0 / q; }
    void setSweep (double base, double octaves, bool down) noexcept { base_ = std::log2 (base); octaves_ = octaves; down_ = down; }
    void reset() noexcept { half_.reset(); store_ = cell_ = 0.0; now_ = goal_ = tune(); stride_ = 0.0; b_ = l_ = fb_ = fl_ = 0.0; }
    // bandwidth 0: the trigger is off, 1: without the low end, 2: everything
    void detect (double x, int bandwidth) noexcept
    {
        const double heard = half_.process (x), a = std::min (std::abs (bandwidth == 1 ? heard : x) * sense_, 6.0);
        store_ *= empty_;
        if (a > store_) store_ += fill_ * (a - store_);
        const double want = bandwidth == 0 ? 1.0 : std::min (store_ / 2.5, 1.0);
        const double slow = 1.0 - std::exp (-1.0 / ((want > cell_ ? 0.0025 : 0.012) * fs_)); cell_ += slow * (want - cell_);
        now_ = goal_; goal_ = tune(); stride_ = (goal_ - now_) * perOver_;
    }
    struct Out { double low, band, high; };
    Out run (double x) noexcept
    {
        now_ += stride_; const double g = now_, hb = b_ + g * fb_, hl = l_ + g * fl_;
        // The diodes stand across the resonance: beyond a volt they take what the filter would keep.
        double b = (hb + g * (x - hl)) / (1.0 + g * (damp_ + g)), bite = 0.0;
        for (int n = 0; n < 4; ++n)
        {
            const double q = dynamics::fastExp (std::clamp (b / kKnee, -12.0, 12.0)), r = 1.0 / q, c = 0.5 * kBite * (q - r), d = 0.5 * kBite * (q + r) / kKnee;
            const double miss = hb + g * (x - hl - g * b - damp_ * b - c) - b, way = miss / (1.0 + g * (g + damp_ + d));
            b += way; bite = c + d * way; if (std::abs (way) < 1.0e-5) break;
        }
        const double l = hl + g * b, h = x - l - damp_ * b - bite;
        fb_ = h; fl_ = b; b_ = std::clamp (b, -8.0, 8.0); l_ = std::clamp (l, -8.0, 8.0);
        return { l_, b_, std::clamp (h, -8.0, 8.0) };
    }
    double hertz() const noexcept { return std::atan (now_) / wire_; }

private:
    static constexpr double kKnee = 0.45, kBite = 0.004;
    double tune() const noexcept { return std::tan (std::min (std::exp2 (base_ + octaves_ * (down_ ? 1.0 - cell_ : cell_)) * wire_, 1.4)); }
    dsp::Biquad half_;
    double fs_ = 48000.0, perOver_ = 1.0, wire_ = 0.0, fill_ = 1.0, empty_ = 1.0, sense_ = 1.0, damp_ = 0.3, base_ = 7.0, octaves_ = 3.0;
    double store_ = 0.0, cell_ = 0.0, now_ = 0.01, goal_ = 0.01, stride_ = 0.0, b_ = 0.0, l_ = 0.0, fb_ = 0.0, fl_ = 0.0;
    bool down_ = false;
};

class SixCourse : public FilterBlock
{
public:
    enum Param { sens, attack, decay, colour, intensity, mix, trigger, direction, range, mode, level };
    explicit SixCourse (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 1.0; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Filter"; }                  // hertz
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 2;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { step_ = selected (range); control(); for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    // Blend is the pedal's own: the filter against what the trigger hears.
    Blend blend() const noexcept override { const double g = dsp::dbToGain (value (level)), m = value (mix) / 10.0; return { g * m, g * (1.0 - m) }; }
    void control() noexcept override
    {
        const double c = fresh() ? 1.0 : 1.0 - std::exp (-200.0 / tickRate()); step_ += c * (selected (range) - step_);
        for (auto& s : side_)
        {
            s.circuit.setSense (blendLog (0.5, 60.0, value (sens) / 10.0)); s.circuit.setTimes (blendLog (0.0015, 0.6, value (attack) / 10.0), blendLog (0.02, 2.5, value (decay) / 10.0));
            s.circuit.setColour (blendLog (0.7, 14.0, value (colour) / 10.0)); s.circuit.setSweep (90.0 * std::exp2 (step_), 0.45 * value (intensity), selected (direction) == 1);
        }
        for (int k = 0; k < 3; ++k) { from_[k] = fresh() ? (selected (mode) == k ? 1.0 : 0.0) : to_[k]; to_[k] = from_[k] + c * ((selected (mode) == k ? 1.0 : 0.0) - from_[k]); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side]; const int hears = selected (trigger);
        for (int i = 0; i < n; ++i)
        {
            const double t = (place() + i + 1) * (1.0 / kTick), lp = dsp::lerp (from_[0], to_[0], t), bp = dsp::lerp (from_[1], to_[1], t), hp = dsp::lerp (from_[2], to_[2], t), x = in[i] * kFullScaleVolts;
            s.circuit.detect (x, hears);
            out[i] = s.over.process (x, [&] (double v) { const auto y = s.circuit.run (v); return lp * y.low + bp * y.band + hp * y.high; }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.hertz(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; CourseCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double step_ = 1.0, from_[3] {}, to_[3] {};
};
} // namespace

void addSixCourse (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-course"; i.name = "Six Course"; i.category = "Filter"; i.reference = "Lovetone Meatball";
    i.method = Method::behavioural;
    i.note = "Built from a magazine's test and the makers' words: the trigger that can listen without what lies below 150 Hz or be switched off, four ranges an octave apart, Colour as resonance, Intensity as depth, and Attack that must stay below Decay. "
             "No circuit is published; the depth of up to four and a half octaves, all times and the diodes that hold the resonance are ours. The effects loop and the pedal inputs are left out. It comes in the settings its makers suggest to begin with. Level is an addition.";
    i.params = { knob ("sens", "Sensitivity", 7.5f), knob ("attack", "Attack", 1.0f), knob ("decay", "Decay", 5.8f), knob ("colour", "Colour", 8.5f), knob ("intensity", "Intensity", 7.5f), knob ("blend", "Blend", 10.0f),
                 choice ("trigger", "Trigger", { "Off", "Half", "Full" }, 2), choice ("direction", "Sweep", { "Up", "Down" }, 1), choice ("range", "Range", { "Lo", "Mid 1", "Mid 2", "Hi" }, 1), choice ("mode", "Filter", { "LP", "BP", "HP" }, 0),
                 decibels ("level", "Level", -24.0f, 12.0f, -4.0f) };
    addBlock<SixCourse> (r, i);
}
} // namespace mr::filter
