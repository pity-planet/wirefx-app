// Envelope filter around one op-amp, whose swept resistor is a saturated transistor.
//
//   detector: one half-wave through a second op-amp on a single supply, a diode, 10 uF
//   filter:   47k into two capacitors of 5 nF and 470k round the op-amp; from the point between
//             the capacitors to ground, the transistor
//
// A transistor without collector voltage is a small resistor that obeys its base current, but only
// for some ten millivolts. The wave that stands there is larger, and the transistor holds one half of
// it far better than the other. That is where the rasp of this box comes from, and it is solved here.
#include "FilterBlock.h"
#include "../dynamics/Kernel.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
class DuckCircuit
{
public:
    // The base current is worked out once per sample: what stands behind it is a slow capacitor.
    void prepare (double rate, int over) noexcept
    {
        step_ = 1.0 / rate; g_ = 2.0 * rate * 5.0e-9; dryG_ = 1.0 / (470.0e3 + 0.5 / (rate * 10.0e-9)); dryR_ = 0.5 / (rate * 10.0e-9);
        half_ = 0.5 / (rate * 50.0e-9); perOver_ = 1.0 / over;
        a_ = 1.0 / kIn + 2.0 * g_ + g_ * g_ * kBack;
        reset();
    }
    void reset() noexcept { h1_ = h2_ = dry_ = in_ = v_ = 0.0; now_ = goal_ = 1.0e-9; stride_ = 0.0; store_ = 0.4; }
    void setRange (double share) noexcept { share_ = share; series_ = 47.0e3 + 100.0e3 * share * (1.0 - share); }
    void setHold (double times) noexcept  { hold_ = times; }

    // `bass`: how much of the direct path is there, 0 to 1. Returns the op-amp's output, turned upright again.
    double run (double x, double bass) noexcept
    {
        now_ += stride_; const double base = now_;
        charge (x);
        const double leak = (x - dry_) * dryG_; dry_ += 2.0 * dryR_ * leak;
        const double direct = bass * leak;
        // One unknown, the voltage at the transistor, while the op-amp holds its input at ground.
        double b = x / kIn + h1_ + h2_ + g_ * kBack * (h2_ - direct), v = solve (a_, b, v_, base);
        double out = -kBack * (g_ * v - h2_ + direct), low = 0.0;
        if (std::abs (out) > kRail)
        {
            // At its limit the op-amp lets go of that input, which then follows through its capacitor.
            out = std::copysign (kRail, out);
            const double s = 1.0 / (g_ + 1.0 / kBack), free = (direct - h2_ + out / kBack) * s, tie = g_ * s;
            b = x / kIn + h1_ + g_ * out + h2_ + g_ * free;
            v = solve (1.0 / kIn + 2.0 * g_ - g_ * tie, b, v_, base); low = free + tie * v;
        }
        h1_ = 2.0 * g_ * (v - out) - h1_; h2_ = 2.0 * g_ * (v - low) - h2_; v_ = v;
        return -out;
    }
    double micro() const noexcept { return now_ * 1.0e6; }

private:
    static constexpr double kIn = 47.0e3, kBack = 470.0e3, kRail = 3.4;                 // volts either way, on 9 V
    static constexpr double kForward = 400.0, kReverse = 3.0;                           // a BC239C, and what is usual backwards
    static constexpr double kTrim = 0.55, kTrack = 25.0e3;                              // the trimmer inside, set by ear in the factory

    void charge (double x) noexcept
    {
        // Inverting stage of 2.2M over 47k that can only go up from ground: every other half-wave is lost.
        constexpr double back = 2.2e6, top = 7.6;
        const double drive = share_ * x - in_; double i = drive / (series_ + half_), y = -back * i;
        if (y < 0.0) { y = 0.0; i = drive / (series_ + half_ + back); }
        else if (y > top) { y = top; i = (drive - top) / (series_ + half_ + back); }
        in_ += 2.0 * half_ * i;
        const double amps = std::min (std::max (y - 0.58 - store_, 0.0) / 150.0, 0.020);  // 100 ohms and what the op-amp can give
        const double bleed = std::max (store_ - 0.55, 0.0);
        store_ += (amps - bleed / (kTrack * hold_)) * step_ / 10.0e-6;
    }

public:
    void aim() noexcept
    {
        const double u = (kTrim * std::max (store_ - 0.55, 0.0) - 0.62) / 0.045, soft = u > 20.0 ? u : u < -20.0 ? 0.0 : std::log1p (std::exp (u));
        now_ = goal_; goal_ = soft * 0.045 / (22.0e3 + kTrack * kTrim * (1.0 - kTrim)) + 1.0e-9; stride_ = (goal_ - now_) * perOver_;
    }

private:
    // a v + ic (v) = b, with the transistor's current for its base current.
    static double solve (double a, double b, double v, double base) noexcept
    {
        if (base < 2.0e-9) return b / a;                                                   // in the dark there is no transistor
        for (int n = 0; n < 40; ++n)
        {
            const double e = dynamics::fastExp (std::clamp (-v / kVt, -60.0, 60.0)), d = 1.0 / (1.0 / kForward + e / kReverse), i = base * d;
            const double c = i * (1.0 - e * (1.0 + 1.0 / kReverse));
            const double slope = (i * e * (1.0 + 1.0 / kReverse) + c * d * e / kReverse) / kVt;
            double way = (b - a * v - c) / (a + slope);
            way = std::clamp (way, -4.0 * kVt - 0.5 * std::abs (v), 4.0 * kVt + 0.5 * std::abs (v));
            v += way;
            if (std::abs (way) < 1.0e-5) break;                                              // the next one would be a hundredth of a microvolt
        }
        return v;
    }
    double step_ = 1.0, g_ = 0.0, dryG_ = 0.0, dryR_ = 0.0, half_ = 0.0, a_ = 1.0, share_ = 0.3, series_ = 68.0e3, hold_ = 1.0;
    double h1_ = 0.0, h2_ = 0.0, dry_ = 0.0, in_ = 0.0, v_ = 0.0, store_ = 0.0, now_ = 0.0, goal_ = 0.0, stride_ = 0.0, perOver_ = 1.0;
};

class DuckCall : public FilterBlock
{
public:
    enum Param { range, bass, hold, mix, level };
    explicit DuckCall (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.4; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Base"; }                   // microampere
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 4;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } bass_ = isOn (bass) ? 1.0 : 0.0; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        for (auto& s : side_) { s.circuit.setRange (value (range) / 10.0); s.circuit.setHold (value (hold)); }
        from_ = fresh() ? (isOn (bass) ? 1.0 : 0.0) : bass_; bass_ = from_ + (fresh() ? 1.0 : 1.0 - std::exp (-250.0 / tickRate())) * ((isOn (bass) ? 1.0 : 0.0) - from_);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double b = from_ + (bass_ - from_) * (place() + i + 1) / kTick;
            s.circuit.aim();
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double v) { return s.circuit.run (v, b); }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.micro(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; DuckCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double bass_ = 0.0, from_ = 0.0;
};
} // namespace

void addDuckCall (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-duck"; i.name = "Duck Call"; i.category = "Filter"; i.reference = "Electro-Harmonix Doctor Q";
    i.method = Method::circuit;
    i.note = "Solved from a published drawing: detector, storage capacitor and the filter with its transistor, whose limits on both half-waves are part of the sound. "
             "The trimmer inside, the transistor's gain backwards and the op-amp's limits are typical values. In the drawing the Bass switch sends the input a second way round the filter; "
             "it is taken to do so beside the filter, not instead of it. Low notes and hot pickups want Range near its start. Hold, Mix and Level are additions.";
    i.params = { knob ("range", "Range", 4.0f), toggle ("bass", "Bass", false), logDial ("hold", "Hold", Unit::ratio, 0.25f, 4.0f, 1.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -3.0f) };
    addBlock<DuckCall> (r, i);
}
} // namespace mr::filter
