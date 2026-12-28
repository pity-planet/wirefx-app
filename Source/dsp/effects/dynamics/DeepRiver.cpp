// A studio limiter of the sixties made small for a bass: one transistor shorts the signal, what comes out opens it.
//
// The maker's manual says how it is built and gives five figures; nobody has published the circuit. What makes it itself is in here:
//
//   In is the gain of a preamp of single transistors, which runs out of room on 9 volts sooner than on 18
//   the short is a field effect transistor whose gate gets half of the drain's wave back, so it bends only what is left over;
//     wide open it takes 38 dB, the most the manual names
//   the loop hears the output through one capacitor and the HPF pot: the lower the string, the higher its threshold
//   a transistor junction charges the memory, so the knee is as soft as that junction is wide against the threshold
//   Ratio turns loop gain and threshold together: twice the input gives 19 % or 3.5 % more
//   one pot for both times: the slower it grips, the sooner it lets go
//   Dry goes round all of it
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class DeepRiverModel
{
public:
    void prepare (double rate) noexcept { rate_ = rate; in_.set (rate, 4.0); out_.set (rate, 5.0); setHpf (0.0); setTimes (0.5); reset(); }
    void reset() noexcept { in_.reset(); out_.reset(); held_ = 0.0; memory_ = 0.0; }
    void setDry (double g) noexcept     { dry_ = g; }
    void setOut (double g) noexcept     { level_ = g; }
    void setIn (double g) noexcept      { drive_ = g; }
    void setSupply (double v) noexcept  { cut_ = 0.36 * v - 0.4; sink_ = 0.44 * v - 0.7; }
    // 0: out of the way at 12 Hz, 1: 600 Hz. One capacitor, so 6 dB for each octave.
    void setHpf (double p) noexcept     { const double g = kPi * 12.0 * std::pow (50.0, p) / rate_; pass_ = 1.0 / (1.0 + g); keep_ = 2.0 * g / (1.0 + g); }
    void setRatio (double p) noexcept
    {
        // The figures of the manual are for twice the input: they are met round 11 dB of grip, which needs kMiddle volts at the gate.
        // The slope there is 1 + 0.718 (1 + threshold / kMiddle); the soft junction takes some of it back, which is why it starts above 4.
        const double ratio = 4.75 * std::pow (4.3, p);
        start_ = kMiddle * ((ratio - 1.0) / 0.718 - 1.0); sense_ = (start_ + kMiddle) / kLevel;
    }
    void setTimes (double p) noexcept
    {
        fill_ = 1.0 / (3.5e-4 * std::pow (60.0, p) * rate_); empty_ = std::exp (-1.0 / (0.95 * std::pow (0.065, p) * rate_));
    }

    double tick (double volts) noexcept
    {
        const double x = in_.high (volts), e = stage (drive_ * x);
        memory_ *= empty_;
        double slope = 0.0, y = cell (e, slope);
        // The capacitor of the filter: what it lets through of this step, and what is left on it.
        const double h = pass_ * (y - held_), a = sense_ * std::abs (h) - start_ - memory_;
        const double w = a > 12.0 * kSoft ? a : (a < -12.0 * kSoft ? 0.0 : kSoft * std::log1p (std::exp (a / kSoft)));
        if (w > 0.0)
        {
            // One step that already knows how much the output falls while the memory fills.
            const double part = w / (w + kSoft), loop = sense_ * pass_ * std::abs (slope);
            memory_ = std::min (kOpen, memory_ + fill_ * w / (1.0 + fill_ * part * (1.0 + loop)));
            y = cell (e, slope);
        }
        held_ += keep_ * (y - held_);
        // Dry meets the squeezed wave in front of the output stage, which is one transistor again.
        return out_.high (stage (dry_ * volts + level_ * y));
    }
    double reduction() const noexcept { return 8.685889638 * std::log1p (kShort * memory_); }

private:
    static constexpr double kShort = 78.4, kOpen = 1.0, kMiddle = 2.548 / kShort, kSoft = 0.0065, kLevel = 0.08;
    // The divider of the series resistor and the channel. Half of the drain's wave at the gate makes the channel a straight
    // resistor; a twentieth is missing there, and the channel pinches where the wave is large against what opens it.
    double cell (double e, double& slope) const noexcept
    {
        const double s = 1.0 + kShort * memory_, y = e / s, d = 0.12 * y, open = memory_ + 0.02;
        const double bent = kShort * memory_ * (0.05 * d / open + 0.22 * d * d / (open * open + d * d)), z = y * (1.0 + bent / s);
        slope = kShort * y / s;
        return z;
    }
    // A transistor in class A: below it runs out of current, softly; above it meets the supply. A little more on one side all the way.
    double stage (double x) const noexcept
    {
        const double y = x + 0.006 * x * x / cut_;
        if (y > -0.55 * cut_ && y < 0.7 * sink_) return y;
        const double soft = 0.07 * cut_, hard = 0.03 * sink_;
        return y < 0.0 ? -cut_ + soft * std::log1p (std::exp (std::min ((y + cut_) / soft, 60.0))) : sink_ - hard * std::log1p (std::exp (std::min ((sink_ - y) / hard, 60.0)));
    }
    dsp::OnePole in_, out_;
    double rate_ = 192000.0, dry_ = 0.0, level_ = 1.0, drive_ = 1.0, cut_ = 6.0, sink_ = 7.2, pass_ = 1.0, keep_ = 0.0, start_ = 0.1, sense_ = 1.0, fill_ = 0.01, empty_ = 1.0;
    double held_ = 0.0, memory_ = 0.0;
};

class DeepRiver final : public PedalBlock<DeepRiverModel>
{
public:
    enum Param { dry, out, in, ratio, times, hpf, supply };
    explicit DeepRiver (const EffectInfo& info) : PedalBlock (info, { 4, -1, -1, 1500.0, 0.0 }) {}
protected:
    void control (DeepRiverModel& m, int index, double x) noexcept override
    {
        const double p = 0.1 * x;
        switch (index)
        {
            case dry:    m.setDry (circuit::taperFraction (circuit::Taper::audio, p) * 1.6); break;
            case out:    m.setOut (circuit::taperFraction (circuit::Taper::audio, p) * 44.0); break;
            case in:     m.setIn (dsp::dbToGain (-26.0 + 47.0 * p)); break;
            case ratio:  m.setRatio (p); break;
            case times:  m.setTimes (p); break;
            case hpf:    m.setHpf (p); break;
            default:     m.setSupply (x > 0.5 ? 18.0 : 9.0); break;
        }
    }
};
} // namespace

void addDeepRiver (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.deep-river"; i.name = "Deep River"; i.reference = "Origin Effects Cali76 Compact Bass"; i.method = Method::behavioural;
    i.note = "A feedback limiter with a field effect transistor as the short, built round the figures of the maker's manual: 19 % more output for twice the input with Ratio at the left, 3.5 % at the right, a threshold that moves along, 38 dB at the most, 9 or 18 volts. "
             "Att/Rel is one knob for both times, clockwise slower to grip and quicker to let go; HPF keeps the low strings out of what the loop hears, Dry adds the bass as it came. "
             "The manual gives no times and no corner, and the circuit is not published: a grip of 0.1 to 2.3 ms, a way back of 1.1 s to 80 ms (63 % of 10 dB), 12 to 600 Hz with 6 dB per octave, and how the transistors bend are ours. No Mix is added, Dry and Out are one.";
    i.params = { knob ("dry", "Dry", 3.0f), knob ("out", "Out", 5.0f), knob ("in", "In", 5.0f), knob ("ratio", "Ratio", 3.0f), knob ("times", "Att/Rel", 5.0f), knob ("hpf", "HPF", 3.5f), choices ("supply", "Supply", { "9 V", "18 V" }, 1) };
    addBlock<DeepRiver> (r, i);
}
} // namespace mr::dynamics
