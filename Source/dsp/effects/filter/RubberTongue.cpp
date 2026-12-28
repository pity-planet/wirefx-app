// Envelope filter whose string is heard at its own level while something else decides how far it opens.
//
// It comes from the designer of the first famous one, twenty years later, and answers its two
// weaknesses: Gain there drives the filter and its detector together, here only the detector, unless
// Boost is pressed; and the supply of 24 volts leaves the filter clean until Boost asks for the old
// chewing. The detector looks at both half-waves, and Response puts a lag of two different kinds
// between it and the light.
#include "FilterBlock.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
class TongueCircuit
{
public:
    void prepare (double raised, int over) noexcept
    {
        const double rate = raised / over; fs_ = rate; perOver_ = 1.0 / over; wire_ = kPi / raised;
        catch_ = 1.0 - std::exp (-1.0 / (0.0004 * raised)); drop_ = std::exp (-1.0 / (0.022 * raised));
        setResponse (false); reset();
    }
    // Fast: the cell alone. Slow: a lag in front of it, the same way up as down.
    void setResponse (bool slow) noexcept { lag_ = slow ? 1.0 - std::exp (-1.0 / (0.030 * fs_)) : 1.0 - std::exp (-1.0 / (0.0008 * fs_)); fall_ = 1.0 - std::exp (-1.0 / ((slow ? 0.110 : 0.006) * fs_)); }
    void setGain (double detector, double signal) noexcept { sense_ = detector; push_ = signal; }
    void setPeak (double q) noexcept      { damp_ = 1.0 / q; }
    void setSweep (double low, double high, bool down) noexcept { lowest_ = std::log (low); span_ = std::log (high / low); down_ = down; }
    void reset() noexcept { top_ = lamp_ = 0.0; cell_ = down_ ? 1.0 : 0.0; now_ = goal_ = tune(); stride_ = 0.0; b_ = l_ = fb_ = fl_ = 0.0; }
    // The rectifier has corners: it runs at the raised rate, so that they do not come back as a slow wobble.
    void rectify (double x) noexcept { const double a = std::min (std::abs (x) * sense_, 10.0); top_ = a > top_ ? top_ + catch_ * (a - top_) : top_ * drop_; }
    void detect() noexcept
    {
        lamp_ += (top_ > lamp_ ? lag_ : fall_) * (top_ - lamp_);
        // The light saturates: 5 volts at the detector are all the lamp can use. A cell opens in milliseconds and closes the slower the darker it gets.
        const double u = lamp_ / 1.9, light = u * u / (1.0 + u * u), goal = down_ ? 1.0 - light : light;
        const double up = 1.0 - std::exp (-1.0 / (0.0030 * fs_)), dark = (0.18 + cell_) / (0.020 * fs_);
        cell_ += goal > cell_ ? up * (goal - cell_) : std::max (goal - cell_, dark * (goal - cell_) - 1.0e-6);
        now_ = goal_; goal_ = tune(); stride_ = (goal_ - now_) * perOver_;
    }
    struct Out { double low, band, high; };
    Out run (double x) noexcept
    {
        now_ += stride_; const double g = now_, in = push_ * x;
        // Trapezoidal, both integrators at once; at their limits they stop taking.
        const double hb = b_ + g * fb_, hl = l_ + g * fl_;
        double b = (hb + g * (in - hl)) / (1.0 + g * (damp_ + g)), l = hl + g * b;
        b = kRail (b); l = kRail (l);
        const double h = kRail (in - l - damp_ * b);
        fb_ = h; fl_ = b; b_ = b; l_ = l;
        return { l, b, h };
    }
    double hertz() const noexcept { return std::atan (now_) / wire_; }
    double light() const noexcept { return cell_; }

private:
    static constexpr Rail kRail { 10.0, 4.0 };       // 24 V, and op-amps that round off before they stop
    double tune() const noexcept { return std::tan (std::min (std::exp (lowest_ + span_ * cell_) * wire_, 1.4)); }
    double fs_ = 48000.0, perOver_ = 1.0, wire_ = 0.0, catch_ = 1.0, drop_ = 0.0, lag_ = 1.0, fall_ = 1.0, sense_ = 1.0, push_ = 1.0, damp_ = 0.3, lowest_ = 5.0, span_ = 2.0;
    double top_ = 0.0, lamp_ = 0.0, cell_ = 0.0, now_ = 0.01, goal_ = 0.01, stride_ = 0.0, b_ = 0.0, l_ = 0.0, fb_ = 0.0, fl_ = 0.0;
    bool down_ = false;
};

class RubberTongue : public FilterBlock
{
public:
    enum Param { gain, boost, response, drive, range, peak, mode, level };
    explicit RubberTongue (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.4; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Filter"; }                  // hertz
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 4;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { low_ = isOn (range) ? 1.0 : 0.0; push_ = isOn (boost) ? 1.0 : 0.0; control(); for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override
    {
        const double c = fresh() ? 1.0 : 1.0 - std::exp (-200.0 / tickRate()), sense = blendLog (0.6, 60.0, value (gain) / 11.0);
        low_ += c * ((isOn (range) ? 1.0 : 0.0) - low_); push_ += c * ((isOn (boost) ? 1.0 : 0.0) - push_);
        const double q = blendLog (0.8, 9.0, value (peak) / 11.0), octave = std::exp2 (1.35 * low_);
        for (auto& s : side_)
        {
            s.circuit.setGain (sense, dsp::lerp (1.0, std::max (1.0, 0.35 * sense), push_)); s.circuit.setPeak (q); s.circuit.setResponse (isOn (response));
            s.circuit.setSweep (150.0 * octave, 2100.0 * octave, isOn (drive));
        }
        for (int k = 0; k < 4; ++k) { from_[k] = fresh() ? (selected (mode) == k ? 1.0 : 0.0) : to_[k]; to_[k] = from_[k] + c * ((selected (mode) == k ? 1.0 : 0.0) - from_[k]); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double t = (place() + i + 1) * (1.0 / kTick), lp = dsp::lerp (from_[0], to_[0], t), bp = dsp::lerp (from_[1], to_[1], t), hp = dsp::lerp (from_[2], to_[2], t), both = dsp::lerp (from_[3], to_[3], t);
            const double x = in[i] * kFullScaleVolts;
            s.circuit.detect();
            out[i] = s.over.process (x, [&] (double v) { s.circuit.rectify (v); const auto y = s.circuit.run (v); return lp * y.low + (bp + both) * y.band + hp * y.high + both * v; }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.hertz(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; TongueCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double low_ = 0.0, push_ = 0.0, from_[4] {}, to_[4] {};
};
} // namespace

void addRubberTongue (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-tongue"; i.name = "Rubber Tongue"; i.category = "Filter"; i.reference = "Electro-Harmonix Q-Tron+";
    i.method = Method::behavioural;
    i.note = "Follows the maker's manual: what each switch does, that Gain moves only the detector until Boost is on, and what Mix mode adds. The circuit is not published: the sweep of four octaves, the resonance of 0.8 to 9 and both response times are ours. "
             "On the first Q-Tron the response is always Fast. The effects loop is left out; Level is an addition.";
    ParamSpec g = knob ("gain", "Gain", 6.0f), p = knob ("peak", "Peak", 6.0f); g.max = p.max = 11.0f;
    i.params = { g, choice ("boost", "Boost", { "Normal", "Boost" }, 0), choice ("response", "Response", { "Fast", "Slow" }, 0), choice ("drive", "Drive", { "Up", "Down" }, 0),
                 choice ("range", "Range", { "Lo", "Hi" }, 0), p, choice ("mode", "Mode", { "LP", "BP", "HP", "Mix" }, 1), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<RubberTongue> (r, i);
}
} // namespace mr::filter
