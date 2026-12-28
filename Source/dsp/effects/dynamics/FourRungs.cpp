// A bass compressor after the studio limiter with four ratios, but made of op-amps on a supply of its own.
//
// No drawing is published. The maker's sheet gives the figures that are built in here, and they shape the engine:
//
//   attack 20 to 800 us, release 50 ms to 1.1 s, clockwise faster
//   ratios 4, 8, 12, 20 on a switch, each with a threshold of its own, as on the model: a resistor ladder for both
//   +14 dBV may come in and 9.2 dBV go out at the most, 31 dB of gain, less than 0.5 % of distortion at 20 dB of reduction
//   +-1 dB from 20 Hz to 20 kHz
//
// Its own are three things that no curve shows. The rectifier is an op-amp's: no knee of a junction, but it can give no more than its supply,
// so a hard stroke fills the memory at a steady pace. The transistor does nothing until its gate has come up to where it begins to conduct:
// after a rest the first stroke finds an empty memory and gets through, the next ones do not. And the memory empties through that same dead way,
// so the gain comes back faster and faster and then stands.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class FourRungsModel
{
public:
    void prepare (double rate) noexcept { rate_ = rate; in_.set (rate, 6.0); out_.set (rate, 6.0); air_.set (rate, 44000.0); setAttack (0.5); setRelease (0.5); setRatio (0); reset(); }
    void reset() noexcept { in_.reset(); out_.reset(); air_.reset(); gate_ = 0.0; }
    void setIn (double share) noexcept  { drive_ = 6.0 * share; }
    void setOut (double share) noexcept { level_ = 5.92 * share; }
    void setRatio (int step) noexcept
    {
        constexpr double ratio[4] { 4.0, 8.0, 12.0, 20.0 }, level[4] { 0.30, 0.37, 0.42, 0.48 };
        const int k = std::clamp (step, 0, 3);
        const double all = kTen * ((ratio[k] - 1.0) / 0.684 - 1.0);         // threshold of the loop, of which the gate's dead way is a part
        bias_ = all - kDead; sense_ = (all + kTen) / level[k];
    }
    void setAttack (double p) noexcept  { fill_ = 1.0 / (kFillShare * 8.0e-4 * std::pow (0.025, p) * rate_); }
    void setRelease (double p) noexcept { empty_ = std::exp (-1.0 / (kEmptyShare * 1.1 * std::pow (0.05 / 1.1, p) * rate_)); }

    double tick (double volts) noexcept
    {
        const double e = rails (drive_ * in_.high (volts), 8.6), a = std::abs (e);
        gate_ *= empty_;
        const double from = gate_;
        double s = 1.0 + shortAt (gate_);
        if (wants (a / s) > gate_)
        {
            // gate = from + fill (wanted (gate) - gate): what is wanted falls while the gate rises, so there is one answer.
            for (int n = 0; n < 6; ++n)
            {
                const double open = gate_ - kDead, w = wants (a / s);
                const double fall = open > 0.0 && w < kRail - bias_ ? -sense_ * a / (s * s) * kShort / ((1.0 + kLeast * open) * (1.0 + kLeast * open)) : 0.0;
                const double step = (from + fill_ * (w - gate_) - gate_) / (1.0 + fill_ * (1.0 - fall));
                gate_ = std::max (from, gate_ + step); s = 1.0 + shortAt (gate_);
                if (std::abs (step) < 1.0e-6) break;
            }
        }
        double y = e / s;
        y -= 0.055 * y * y * y * (s - 1.0) / s;                             // what the gate's share of the wave does not take out of the channel
        return rails (air_.low (level_ * out_.high (kMakeUp * y)), 4.08);    // 9.2 dBV
    }
    double reduction() const noexcept { return 8.685889638 * std::log1p (shortAt (gate_)); }

private:
    static constexpr double kShort = 10.0, kLeast = 0.09, kTen = 0.2163, kDead = 0.62, kRail = 8.0, kMakeUp = 1.0;
    // From the time constants of the parts to the times of the sheet: 63 % of 10 dB, up and down again.
    static constexpr double kFillShare = 2.6, kEmptyShare = 4.4;
    double shortAt (double gate) const noexcept { const double open = gate - kDead; return open > 0.0 ? kShort * open / (1.0 + kLeast * open) : 0.0; }
    double wants (double out) const noexcept    { return std::min (sense_ * out, kRail) - bias_; }
    static double rails (double x, double top) noexcept
    {
        const double a = std::abs (x), k = 0.95 * top; if (a <= k) return x;
        return std::copysign (k + 0.05 * top * std::tanh ((a - k) / (0.05 * top)), x);
    }
    dsp::OnePole in_, out_, air_;
    double rate_ = 192000.0, drive_ = 1.0, level_ = 1.0, bias_ = 0.0, sense_ = 1.0, fill_ = 1.0, empty_ = 1.0, gate_ = 0.0;
};

class FourRungs final : public PedalBlock<FourRungsModel>
{
public:
    enum Param { output, release, attack, input, ratio, mix };
    explicit FourRungs (const EffectInfo& info) : PedalBlock (info, { 4, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (FourRungsModel& m, int index, double x) noexcept override
    {
        using circuit::Taper; using circuit::taperFraction;
        switch (index)
        {
            case output:  m.setOut (taperFraction (Taper::audio, 0.1 * x)); break;
            case input:   m.setIn (taperFraction (Taper::audio, 0.1 * x)); break;
            case attack:  m.setAttack (0.1 * x); break;
            case release: m.setRelease (0.1 * x); break;
            default:      m.setRatio ((int) std::lround (x)); break;
        }
    }
};
} // namespace

void addFourRungs (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.four-rungs"; i.name = "Four Rungs"; i.reference = "MXR M87 Bass Compressor"; i.method = Method::behavioural;
    i.note = "Built round the maker's sheet: attack 20 to 800 us, release 50 ms to 1.1 s, both faster clockwise, ratios of 4, 8, 12 and 20 to 1 on a switch, 31 dB of gain, +14 dBV in and +9.2 dBV out at the most, flat from 20 Hz to 20 kHz. "
             "A transistor in a feedback loop is what the studio limiter it follows has; the drawing of the pedal is not published. The rectifier that gives no more than its supply, the way the gate has to come before the transistor conducts, and the threshold of each ratio are ours. "
             "One page of the manual says Release gets longer clockwise, two others the opposite; those stand here. Mix is an addition.";
    i.params = { knob ("output", "Output", 5.8f), knob ("release", "Release", 5.0f), knob ("attack", "Attack", 5.0f), knob ("input", "Input", 5.0f), choices ("ratio", "Ratio", { "4", "8", "12", "20" }, 0), mixParam() };
    addBlock<FourRungs> (r, i);
}
} // namespace mr::dynamics
