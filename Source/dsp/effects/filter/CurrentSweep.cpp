// Envelope filter with two transconductance amplifiers.
//
// The filter is the textbook one, two integrators in a loop. What is not in the textbook: at rest a
// trickle through 1M keeps both amplifiers barely alive and the filter shut near 50 Hz; the detector
// listens to the pick and not to the string, through 1 nF and 150k; and its rectifier is a pump that
// lifts 22 uF with 4.7 uF, so a stroke opens the filter in steps, one for each wave, over the whole
// range. Coming down there is only what the amplifiers themselves draw.
#include "FilterBlock.h"
#include "../dynamics/Kernel.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
class CurrentCircuit
{
public:
    // The detector runs once per sample, the filter at the raised rate.
    void prepare (double raised, int over) noexcept
    {
        const double rate = raised / over; rate_ = rate; perOver_ = 1.0 / over; per_ = 0.5 / (raised * 10.0e-9);
        inK_ = 0.5 / (raised * 1.0e-6 * 11.0e3 + 0.5); pickK_ = 0.5 / (rate * 1.0e-9 * 150.0e3 + 0.5);
        r3_ = 0.5 / (rate * 100.0e-9); r4_ = 0.5 / (rate * 4.7e-6); per5_ = 1.0 / (rate * 22.0e-6);
        reset();
    }
    void setSense (double ohms) noexcept { leg_ = 4.7e3 + ohms; const double gain = 1.0 + kBack / leg_; slow_ = 1.0 - std::exp (-2.0 * kPi * std::min (1.0e6 / gain, 0.4 * rate_) / rate_); }
    void setRange (double ohms) noexcept
    {
        const double ring = 1.0 / (22.0e3 + ohms), all = 1.0e-3 + 1.0 / 22.0e3 + ring;
        fromLow_ = 1.0 / 22.0e3 / all * kPer; fromBand_ = ring / all * kPer;
    }
    void setHold (double times) noexcept { perHold_ = 1.0 / times; }
    void reset() noexcept
    {
        in_ = pick_ = leg3_ = amp_ = e4_ = diode_ = band_ = low_ = f1_ = f2_ = 0.0;
        // Where the trickle and the load meet.
        double lo = 0.8, hi = 2.0; for (int i = 0; i < 50; ++i) { const double v = 0.5 * (lo + hi); ((8.7 - v) / 1.0e6 > 2.0 * bias (v) ? lo : hi) = v; } store_ = lo;
        amps_ = now_ = bias (store_); stride_ = 0.0;
    }
    // What opens it: gain of 10 to 200 behind a high-pass at 1 kHz, then the pump.
    void detect (double x) noexcept
    {
        const double t = (x - pick_) * pickK_, d = t + pick_; pick_ = d + t; const double p = x - d;
        const double i3 = (p - leg3_) / (leg_ + r3_); leg3_ += 2.0 * r3_ * i3;
        amp_ += slow_ * (std::clamp (p + kBack * i3, -kRail, kRail) - amp_);
        const double open = amp_ - e4_; double i = 0.0;
        if (open > store_ + 0.2) diode_ = dynamics::solvePort (open - store_, -(kOhms + r4_ + 0.5 * per5_), std::max (diode_, 0.0), kDiode.vt, i, count_, conduct);
        else if (open < -0.2)  { diode_ = dynamics::solvePort (-open, -(kOhms + r4_), std::max (diode_, 0.0), kDiode.vt, i, count_, conduct); i = -i; }
        else diode_ = 0.0;
        e4_ += 2.0 * r4_ * i;
        store_ += per5_ * (std::max (i, 0.0) + ((8.7 - store_) / 1.0e6 - 2.0 * amps_) * (store_ > 1.3 ? perHold_ : 1.0));
        now_ = amps_; amps_ = bias (store_); stride_ = (amps_ - now_) * perOver_;
    }
    struct Out { double band, low; };
    // band = h1 + g tanh (input - low - band), low = h2 + g tanh (band)
    Out run (double x) noexcept
    {
        now_ += stride_;
        const double t = (x - in_) * inK_, d = t + in_; in_ = d + t; const double u = (x - d) * kPer / 11.0;
        const double g = now_ * per_, h1 = band_ + g * f1_, h2 = low_ + g * f2_;
        double v = band_, a = 0.0, b = 0.0;
        for (int n = 0; n < 12; ++n)
        {
            const auto s2 = bend (v * kPer / 23.0); const double l = h2 + g * s2.y; b = s2.y;
            const auto s1 = bend (u - fromLow_ * l - fromBand_ * v); a = s1.y;
            const double miss = h1 + g * s1.y - v, slope = 1.0 + g * s1.dy * (fromBand_ + fromLow_ * g * s2.dy * kPer / 23.0), way = miss / slope;
            v += way;
            if (std::abs (way) < 1.0e-5) break;
        }
        f1_ = a; f2_ = b;
        band_ = std::clamp (v, -kSwing, kSwing); low_ = std::clamp (h2 + g * b, -kSwing, kSwing);
        return { band_, low_ };
    }
    double hertz() const noexcept { return amps_ / 10.0e-9 / (2.0 * kPi) * std::sqrt (fromLow_ * kPer / 23.0); }
    long long failures() const noexcept { return count_.failures; }

private:
    static constexpr double kPer = 1.0 / (2.0 * kVt), kBack = 1.0e6, kRail = 3.4, kSwing = 3.6, kOhms = 120.0;
    // tanh and its slope from one exponential.
    static TanhSlope bend (double x) noexcept { const double y = 1.0 - 2.0 / (dynamics::fastExp (2.0 * std::clamp (x, -40.0, 40.0)) + 1.0); return { y, 1.0 - y * y }; }
    static constexpr dynamics::Junction kDiode {};
    static constexpr auto conduct = [] (double v, double& i, double& d) { kDiode.eval (v, i, d); };
    // Current into one of the two bias pins: two junctions to ground behind 10k.
    static double bias (double volts) noexcept
    {
        const double u = (volts - 1.20) / 0.052;
        return (u > 30.0 ? u : std::log1p (std::exp (u))) * 0.052 / 10.0e3;
    }
    dynamics::SolverCount count_;
    double rate_ = 1.0, per_ = 0.0, inK_ = 0.0, pickK_ = 0.0, r3_ = 0.0, r4_ = 0.0, per5_ = 0.0, leg_ = 50.0e3, slow_ = 1.0, fromLow_ = 0.0, fromBand_ = 0.0, perHold_ = 1.0;
    double in_ = 0.0, pick_ = 0.0, leg3_ = 0.0, amp_ = 0.0, e4_ = 0.0, diode_ = 0.0, store_ = 1.2, amps_ = 0.0, now_ = 0.0, stride_ = 0.0, perOver_ = 1.0, band_ = 0.0, low_ = 0.0, f1_ = 0.0, f2_ = 0.0;
};

class CurrentSweep : public FilterBlock
{
public:
    enum Param { sense, range, mode, hold, mix, level };
    explicit CurrentSweep (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.4; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Filter"; }                  // hertz
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 4;
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { control(); for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        for (auto& s : side_) { s.circuit.setSense (100.0e3 * (1.0 - value (sense) / 10.0)); s.circuit.setRange (100.0e3 * value (range) / 10.0); s.circuit.setHold (value (hold)); }
        const double want = selected (mode) == 0 ? 0.0 : 1.0;
        from_ = fresh() ? want : to_; to_ = from_ + (fresh() ? 1.0 : 1.0 - std::exp (-300.0 / tickRate())) * (want - from_);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double l = from_ + (to_ - from_) * (place() + i + 1) / kTick;
            s.circuit.detect (in[i] * kFullScaleVolts);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double v) { const auto y = s.circuit.run (v); return y.band + l * (y.low - y.band); }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.hertz(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; CurrentCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double from_ = 0.0, to_ = 0.0;
};
} // namespace

void addCurrentSweep (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-current"; i.name = "Current Sweep"; i.category = "Filter"; i.reference = "DOD FX25 Envelope Filter";
    i.method = Method::circuit;
    i.note = "Both transconductance amplifiers with their bent curves, the pick detector and its charge pump are solved from the values of a published redrawing of the FX25. "
             "The buffers on the chip are ideal, their offsets and the chip's spread are left out. Which of the two outputs the first series used is not certain: band-pass is the setting to begin with, low-pass is the later FX25B's side. "
             "Hold, Mix and Level are additions.";
    i.params = { knob ("sense", "Sensitivity", 6.0f), knob ("range", "Range", 5.0f), choice ("mode", "Output", { "Band", "Low" }, 0),
                 logDial ("hold", "Hold", Unit::ratio, 0.25f, 4.0f, 1.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -2.0f) };
    addBlock<CurrentSweep> (r, i);
}
} // namespace mr::filter
