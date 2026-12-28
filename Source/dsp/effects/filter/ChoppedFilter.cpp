// Envelope filter made of twelve logic inverters and a switch.
//
// There is no op-amp in this box. Every stage is a logic gate bent back on itself with a resistor: a
// gain of some twenty-five, on a supply of five and a half volts that 3k has left over, with an end that
// comes softly. And nothing in the filter is variable: two analog switches open and close far above
// the audio range, and what changes is how long they stay shut: a tenth of the time at rest, all of it
// when somebody digs in.
//
//   filter     three stages of finite gain, solved together; the switch counts by its share of time
//   detector   two gates, a voltage doubler with 50 ms, a gate, a lag set by Attack, a gate
//   chopper    a triangle against the lag's output: the share of time, from the values round the oscillator
#include "FilterBlock.h"
#include "../drive/ChipDrive.h"

#include <atomic>

namespace mr::filter
{
namespace
{
// A gate with feedback round it. All voltages count from where it rests.
constexpr double kGate = 25.0, kSwing = 2.7;
// How much of its gain is left with y volts at the output.
inline double left (double y) noexcept { const double t = std::min (std::abs (y) / kSwing, 0.99995); return t < 1.0e-3 ? kGate : kGate * t / (0.5 * drive::chip::quickLog ((1.0 + t) / (1.0 - t))); }

class ChoppedCircuit
{
public:
    void prepare (double raised, int over) noexcept
    {
        const double rate = raised / over; perOver_ = 1.0 / over;
        g_ = 0.5 / (raised * 1.0e-9);
        in_.set (raised, 1.0 / (2.0 * kPi * 0.05e-6 * 166.0e3));                            // 0.05 uF into both paths
        out_.set (raised, 1.0 / (2.0 * kPi * 0.05e-6 * 200.0e3));
        r5_ = 0.5 / (rate * 0.05e-6); per9_ = 1.0 / (rate * 0.05e-6); fall_ = std::exp (-1.0 / (rate * 0.05e-6 * 1.0e6)); fs_ = rate;
        setThreshold (0.5); setAttack (0.2); reset();
    }
    void setThreshold (double turn) noexcept { second_ = 470.0e3 / (10.0e3 + 500.0e3 * (1.0 - turn)); second_ /= 1.0 + (1.0 + second_) / kGate; }
    void setAttack (double turn) noexcept    { lag_ = 1.0 - std::exp (-1.0 / (fs_ * 0.1e-6 * (1.0 + kLagGain) * (10.0e3 + 500.0e3 * turn))); }
    void setDull (double farads) noexcept    { const double g = std::tan (std::min (0.5 * perOver_ / (3.6e3 * farads * fs_), 1.4)); dull_ = g / (1.0 + g); }
    void reset() noexcept
    {
        in_.reset(); out_.reset(); band_ = low_ = q2_ = q3_ = f2_ = f3_ = tone_ = 0.0; e5_ = held_ = 0.0; slow_ = -kMiddle * kSwing; now_ = goal_ = part(); stride_ = 0.0;
    }
    void detect (double x) noexcept
    {
        const double a = bent (-4.1 * x), y = bent (-second_ * a);
        // Doubler that hangs from the supply: what swings beyond two junctions pulls the held voltage down.
        const double open = y - e5_;
        if (open > 0.6) e5_ = y - 0.6;
        else if (open < held_ - 0.6) { const double i = (open + 0.6 - held_) / (r5_ + per9_ * 0.5 + 2.0e3); held_ += i * per9_; e5_ += 2.0 * r5_ * i; }
        held_ *= fall_;
        const double third = bent (-kMiddle * (kSwing + held_));
        slow_ += lag_ * (third - slow_);
        now_ = goal_; goal_ = part(); stride_ = (goal_ - now_) * perOver_;
    }
    double run (double x) noexcept
    {
        x = in_.high (x); now_ += stride_;
        double y1 = 0.0, b = band_, l = low_;
        for (int n = 0; n < 2; ++n)
        {
            const double a1 = left (y1), p2 = 1.0 / left (b), p3 = 1.0 / left (l);
            const double c1 = 1.0 / 200.0e3 / (1.0 / 240.0e3 + (2.0 / 200.0e3 + 1.0 / 240.0e3) / a1);
            // band (1 + p2) = q2 - g i2, low (1 + p3) = q3 - g i3, i2 = share ((y1 + p2 band) / 47k + (1 + p2) band / 200k)
            const double g = g_ * now_, m = 1.0 / 47.0e3, d = p2 * m + (1.0 + p2) / 200.0e3;
            const double h2 = q2_ - g * f2_, h3 = q3_ - g * f3_;
            // (1 + p2 + g d) band - g m c1 low = h2 + g m c1 x;   g m band + (1 + p3 (1 + g m)) low = h3
            const double a = 1.0 + p2 + g * d, c = 1.0 + p3 * (1.0 + g * m), s = g * m * c1, r = h2 + s * x, det = 1.0 / (a * c + s * g * m);
            b = (r * c + s * h3) * det; l = (a * h3 - g * m * r) * det; y1 = -c1 * (x + l);
            b = std::clamp (b, -kSwing, kSwing); l = std::clamp (l, -kSwing, kSwing);
            if (n == 1) { f2_ = m * y1 + d * b; f3_ = m * (b + p3 * l); q2_ = (1.0 + p2) * b; q3_ = (1.0 + p3) * l; }
        }
        band_ = b; low_ = l;
        const double y = out_.high (-l), step = (y - tone_) * dull_, z = step + tone_; tone_ = z + step;
        return z;
    }
    double hertz() const noexcept { return now_ * std::sqrt (1.2) / (2.0 * kPi * 47.0e-6); }

private:
    static constexpr double kMiddle = 10.0 / 22.0 / (1.0 + 1.45 / kGate), kLagGain = 2.2 / (1.0 + 3.2 / kGate), kShut = 0.03;
    static double bent (double v) noexcept { return kSwing * std::tanh (v / kSwing); }
    // The triangle runs between -0.757 and 0.183 of the swing: 47k from it, 100k from its square wave, 62k and 100k from the supply.
    double part() const noexcept { return std::clamp ((0.757 - bent (-kLagGain * slow_) / kSwing) / 0.94, kShut, 1.0); }

    dsp::OnePole in_, out_;
    double g_ = 0.0, perOver_ = 1.0, r5_ = 0.0, per9_ = 0.0, fall_ = 1.0, fs_ = 48000.0, second_ = 1.0, lag_ = 1.0, dull_ = 1.0;
    double band_ = 0.0, low_ = 0.0, q2_ = 0.0, q3_ = 0.0, f2_ = 0.0, f3_ = 0.0, tone_ = 0.0, e5_ = 0.0, held_ = 0.0, slow_ = 0.0, now_ = 0.0, goal_ = 0.0, stride_ = 0.0;
};

class ChoppedFilter : public FilterBlock
{
public:
    enum Param { threshold, attack, tone, mix, level };
    explicit ChoppedFilter (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.4; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Filter"; }                  // hertz
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 2;                 // the gates bend gently
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { farads_ = selected (tone) == 0 ? 0.1e-6 : 0.01e-6; control(); for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        farads_ *= std::pow ((selected (tone) == 0 ? 0.1e-6 : 0.01e-6) / farads_, 1.0 - std::exp (-200.0 / tickRate()));
        for (auto& s : side_) { s.circuit.setThreshold (value (threshold) / 10.0); s.circuit.setAttack (value (attack) / 10.0); s.circuit.setDull (farads_); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            s.circuit.detect (in[i] * kFullScaleVolts);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.circuit.run (v); }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.hertz(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; ChoppedCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
    double farads_ = 0.1e-6;
};
} // namespace

void addChoppedFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-chopped"; i.name = "Chopped Filter"; i.category = "Filter"; i.reference = "MXR M-120 Envelope Filter";
    i.method = Method::circuit;
    i.note = "The filter of three logic gates, the detector and the share of time in which the switches are shut come from the values of a published drawing. The switches count as their mean: the oscillator itself, far above the audio range, is not run. "
             "The gates' gain of 25 and their supply of 5.5 V are estimates. The drawing has 0.1 uF at the output, which leaves a dark sound; Bright takes 0.01 uF there. Threshold opens the filter more easily the further it is turned. Bright, Mix and Level are additions.";
    i.params = { knob ("threshold", "Threshold", 6.0f), knob ("attack", "Attack", 2.0f), choice ("tone", "Tone", { "As drawn", "Bright" }, 0),
                 percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<ChoppedFilter> (r, i);
}
} // namespace mr::filter
