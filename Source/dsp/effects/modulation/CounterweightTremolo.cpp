// Counterweight Tremolo. A sound that is never digitized, and a computer that moves it. First comes a transistor stage whose
// feedback is so large that it stays straight until its supply is used up. Behind it the sound is parted into what lies below
// and what lies above one frequency; a pot runs from the one half to the other, and in its middle both add up to what came in.
// The wave turns the loudness (S), that pot (H), from where Tone stands down to the dark, or both (B).
//
//   in > class A stage (Drive) > low half, high half > pot between them (Tone, H) > gain (Depth, S) > Volume
//
// The wave has two halves with a shape each, and Sway says how much of the time the first one takes. The dips can hand Volume,
// Tone, Rate, Depth and Sway to a second hand (RampDips.h); Drive then sets how fast.
#include "RampDips.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct CounterweightControl { double lift, up, down, high, open, loud, dry, wet; };

struct CounterweightVoice
{
    static constexpr double kPart = 620.0, kLoop = 260.0;          // Hz where the halves part; gain of the stage without its feedback. Both ours.
    void prepare (double rate, int) { *this = CounterweightVoice(); part.set (rate, kPart); couple.set (rate, 3.4); leave.set (rate, 7.2); }
    void reset() noexcept { part.reset(); couple.reset(); leave.reset(); }
    // The stage: what its output is short of is multiplied by kLoop, and the output cannot leave the supply. y = f (loop (x - y / lift)),
    // f bends towards `up` and `down`. Written for what drives f, so that the solution lies within a few steps of Newton.
    static double stage (double x, double lift, double up, double down) noexcept
    {
        const double loop = kLoop * lift / (kLoop + lift) * (1.0 + kLoop / lift), back = loop / lift, reach = x >= 0.0 ? up : down, want = loop * x, line = want / (1.0 + back);
        double u = std::abs (line) < 0.8 * reach ? line / std::sqrt (1.0 - (line / reach) * (line / reach)) : want - std::copysign (back * reach * 0.96, x);
        if (std::abs (u) < std::abs (line)) u = line;
        for (int k = std::abs (line) < 0.55 * reach ? 3 : 0; k < 5; ++k) { const double q = u / reach, s = 1.0 + q * q, r = std::sqrt (s), g = u + back * u / r - want; u -= g / (1.0 + back / (s * r)); }
        return u / std::sqrt (1.0 + (u / reach) * (u / reach));
    }
    double run (double x, const CounterweightControl& c) noexcept
    {
        const double v = stage (std::clamp (couple.high (x), -20.0, 20.0), c.lift, c.up, c.down), low = part.low (v);
        return leave.high (2.0 * ((1.0 - c.high) * low + c.high * (v - low)) * c.open) * c.loud * c.wet + x * c.dry;
    }
    dsp::OnePole part, couple, leave;
};

class CounterweightTremolo : public SweptPedal<CounterweightVoice, CounterweightControl>
{
public:
    enum Param { drive, volume, tone, rate, depth, sway, mode, left, right, dipVolume, dipTone, dipRate, dipDepth, dipSway, bounce, sweepTo, supply, mix, trim, spread, notes };
    explicit CounterweightTremolo (const EffectInfo& i) : SweptPedal (i, { mix, trim, spread, notes }, 4) { hertz_ = dips::Dial::of (i.params[rate]); }

private:
    static constexpr int kLook = 16;
    static constexpr double kSlowest = 0.4, kFastest = 25.0;       // ours; the manual only says that it can get very fast
    void build() override
    {
        SweptPedal::build(); switched_.prepare (fs());
        for (auto& l : wave_) for (auto& x : l) x.seconds (fs(), 0.0011);
        for (auto* l : { &lift_, &loud_, &tone_, &depth_, &sway_, &up_, &down_ }) l->seconds (fs(), 0.012);
        for (auto* l : { &dark_, &soft_ }) l->seconds (fs(), 0.010);
    }
    bool ramps() const noexcept { for (int k = dipVolume; k <= dipSway; ++k) if (picked (k) != dips::off) return true; return false; }
    void panel() noexcept override { look(); }
    void look() noexcept
    {
        const bool ramped = ramps(), top = picked (sweepTo) == 1; if (ramped) hand_.speed (0.1 * value (drive));
        const auto at = [&] (int p, int dip) { return hand_.turned (0.1 * value (p), picked (dip), top); };
        // While it sets the speed of the ramp the stage stands at its least.
        liftTo_ = dsp::dbToGain (ramped ? 0.0 : 2.0 * value (drive)); loudTo_ = taperFraction (Taper::audio, at (volume, dipVolume));
        toneTo_ = at (tone, dipTone); depthTo_ = at (depth, dipDepth); swayTo_ = at (sway, dipSway);
        const double hz = hertz_.value (hand_.turned (hertz_.place (value (rate)), picked (dipRate), top)); turn_.setHz (picked (dipRate) == dips::off ? sweepHz (notes, hz, kSlowest, kFastest) : hz);
        const bool more = picked (supply) == 1; upTo_ = more ? 7.7 : 3.3; downTo_ = more ? 8.2 : 3.9;
        softTo_ = picked (mode) <= 1 ? 1.0 : 0.0; darkTo_ = picked (mode) >= 1 ? 1.0 : 0.0;
    }
    void clear() noexcept override
    {
        hand_.begin(); switched_.clear(); left_ = 0; look();
        lift_.snap (liftTo_); loud_.snap (loudTo_); tone_.snap (toneTo_); depth_.snap (depthTo_); sway_.snap (swayTo_); up_.snap (upTo_); down_.snap (downTo_); soft_.snap (softTo_); dark_.snap (darkTo_);
        SweptPedal::clear();
    }
    void frame (double& l, double& r) noexcept override
    {
        if (switched_.hear (l, r)) hand_.begin();
        if (--left_ <= 0) { left_ = kLook; hand_.move (kLook / fs(), picked (bounce) == 1); if (ramps()) look(); }
        SweptPedal::frame (l, r);
    }
    // 1 is loud. First half: sine, triangle, square, up. Second half: square, triangle, sine, down.
    double shape (double p) const noexcept
    {
        const double s = 0.03 + 0.94 * sway_.value();
        if (p < s) { const double u = p / s; return picked (left) == 0 ? 0.5 - 0.5 * std::cos (kPi * u) : picked (left) == 1 ? u : 1.0; }
        const double u = (p - s) / (1.0 - s); return picked (right) == 0 ? 0.0 : picked (right) == 1 ? 1.0 - u : 0.5 + 0.5 * std::cos (kPi * u);
    }
    void start (size_t s, double p) noexcept override { const double w = shape (p); for (auto& x : wave_[s]) x.snap (w); hear (s, w); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { lift_.next (liftTo_); loud_.next (loudTo_); tone_.next (toneTo_); depth_.next (depthTo_); sway_.next (swayTo_); up_.next (upTo_); down_.next (downTo_); soft_.next (softTo_); dark_.next (darkTo_); }
        hear (s, wave_[s][1].next (wave_[s][0].next (shape (p))));
    }
    void hear (size_t s, double w) noexcept
    {
        const double gone = depth_.value() * (1.0 - w), high = 0.03 + 0.94 * tone_.value() * (1.0 - dark_.value() * gone);
        now_[s] = { lift_.value(), up_.value(), down_.value(), high, 1.0 - soft_.value() * gone, loud_.value(), 0.0, 1.0 };
    }
    CounterweightControl control (int s) noexcept override { auto c = now_[(size_t) s]; c.dry = dryNow_; c.wet = wetNow_; return c; }

    std::array<std::array<Lag, 2>, 2> wave_; std::array<CounterweightControl, 2> now_ {};
    Lag lift_, loud_, tone_, depth_, sway_, up_, down_, soft_, dark_;
    dips::Hand hand_; dips::SwitchedOn switched_; dips::Dial hertz_;
    double liftTo_ = 1.0, loudTo_ = 1.0, toneTo_ = 0.5, depthTo_ = 0.6, swayTo_ = 0.5, upTo_ = 3.3, downTo_ = 3.9, softTo_ = 1.0, darkTo_ = 0.0; int left_ = 0;
};
} // namespace

void addCounterweightTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.counterweight-tremolo"; i.name = "Counterweight Tremolo";
    i.reference = "Chase Bliss Gravitas"; i.method = Method::behavioural;
    i.note = "Volume tremolo, harmonic tremolo or both, as printed in the manual: a discrete class A boost first, then a tone circuit that is even at noon and runs from a low-pass to a high-pass; in H the wave moves that circuit from where Tone stands towards the dark, as far as Depth says. "
             "Sway shifts the middle of the wave, each half has its own shape, and the dip switches turn Volume, Tone, Rate, Depth and Sway once or to and fro, with Drive as their speed. The manual sets Volume fully up and the level with Drive, and 18 V for more headroom. The divisions 1, 2, 4 and 3, 6, 8 (whole, half, quarter note; quarter triplet, eighth, sixteenth) are Note here. "
             "Not published are the values of the circuit, so ours are: 20 dB at the end of Drive, 620 Hz between the halves, the range of Rate (0.4 to 25 Hz) and of the ramp, and where its supply ends. Mix, Trim, Spread and Note are additions.";
    i.params = {
        knob ("drive", "Drive (Ramp)", 1.6f), knob ("volume", "Volume", 10.0f), knob ("tone", "Tone", 5.0f), hertz ("rate", "Rate", 0.4f, 25.0f, 4.2f, 0.30f, true), knob ("depth", "Depth", 6.0f), knob ("sway", "Sway", 5.0f),
        choice ("mode", "S / B / H", { "Standard", "Both", "Harmonic" }, 0), choice ("left", "Left Wave", { "Sine", "Triangle", "Square" }, 0), choice ("right", "Right Wave", { "Square", "Triangle", "Sine" }, 2),
        dips::way ("dip-volume", "Ramp Volume"), dips::way ("dip-tone", "Ramp Tone"), dips::way ("dip-rate", "Ramp Rate"), dips::way ("dip-depth", "Ramp Depth"), dips::way ("dip-sway", "Ramp Sway"), dips::bounce(), dips::sweep(),
        choice ("supply", "Supply", { "9 V", "18 V" }, 0), percent ("mix", "Mix", 100.0f), decibels ("trim", "Trim", -12.0f, 12.0f, 0.0f), degrees ("spread", "Spread", 0.0f), note(),
    };
    addBlock<CounterweightTremolo> (r, i);
}
} // namespace mr::modulation
