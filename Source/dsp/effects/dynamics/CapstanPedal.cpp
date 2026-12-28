// A sustainer of the family round a transconductance amplifier, but with op-amps where its ancestors have single transistors, a clean way
// beside it and a treble control for what a squeezed guitar loses.
//
// No trace has been published. What the maker and those who have measured or compared the pedal say decides what is in here:
//
//   the gain is an OTA in a feedback loop, as in the Dyna Comp and the Ross       a tanh cell whose bias current is the gain
//   it loses no bass and hears all of it                                          no emphasis in front, a small lift below 160 Hz inside the loop
//   less noise and a clean top                                                    more signal at the cell than the 1:68 of the ancestors, no cable-loaded output
//   Attack is how fast the clamping starts; the fast end pops in                  a resistor between the rectifier and the memory, and the way back shorter at that end
//   Blend is the clean signal beside the squeezed one, half and half in the middle
//   Tone does nothing at zero and then only adds treble
//
// The rectifier is an op-amp's: both half-waves alike and a sharp threshold. With a slow Attack the loop has less gain, so the ratio falls as well.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class CapstanModel
{
public:
    void prepare (double rate) noexcept
    {
        rate_ = rate; in_.set (rate, 5.0); out_.set (rate, 4.0); lift_.set (rate, 160.0); shelf_.set (rate, 2600.0); times(); reset();
    }
    void reset() noexcept { in_.reset(); out_.reset(); lift_.reset(); shelf_.reset(); memory_ = kFull; bias_ = quiet_ = amps (kFull); }
    void setSustain (double p) noexcept { track_ = 15.0e3 + 750.0e3 * std::pow (1.0 - p, 2.2); quiet_ = amps (kFull); bias_ = amps (memory_); }
    void setAttack (double p) noexcept  { attack_ = p; times(); }
    void setTone (double p) noexcept    { air_ = fromDb (13.0 * p) - 1.0; }
    void setBlend (double p) noexcept   { wet_ = p; }
    void setVolume (double g) noexcept  { level_ = g; }
    // 0: 9 V, 1: 18 V. Only the op-amps feel it; the cell and the memory are fed from a voltage of their own.
    void setSupply (double p) noexcept  { knee_ = 2.4 + 4.5 * p; }

    double tick (double volts) noexcept
    {
        const double x = in_.high (volts);
        // The cell: its pair bends from some 20 mV, and it gets a 24th of what comes in.
        const double e = fastExp (std::clamp (x / (24.0 * kVt), -60.0, 60.0)), cell = kLoad * bias_ * (e - 1.0) / (e + 1.0);
        double v = cell + kLift * lift_.low (cell);
        v = rails (v);
        // The rectifier charges against the memory whatever stands above its threshold.
        const double over = std::abs (v) - kThreshold;
        if (over > 0.0) memory_ -= fall_ * over * std::min (1.0, 4.0 * (memory_ - kFloor));
        memory_ += rise_ * (kFull - memory_);
        memory_ = std::max (memory_, kFloor);
        bias_ = amps (memory_);
        const double y = wet_ * out_.high (v) + (1.0 - wet_) * x;
        return level_ * rails (3.0 * (y + air_ * shelf_.high (y)));      // the Volume control stands behind the last op-amp
    }
    double reduction() const noexcept { return std::max (0.0, 8.685889638 * std::log (quiet_ / bias_)); }

private:
    static constexpr double kFull = 8.6, kFloor = 1.32, kThreshold = 0.42, kLoad = 220.0e3, kLift = 0.22, kFarads = 4.7e-6;
    // A current source: what the memory has above two junctions, through the Sustain track.
    double amps (double volts) const noexcept { return (volts - 1.3) / track_; }
    // Op-amps that stop a volt before the supply.
    double rails (double x) const noexcept { const double a = std::abs (x); return a < knee_ ? x : std::copysign (knee_ + 1.1 * std::tanh ((a - knee_) / 1.1), x); }
    void times() noexcept
    {
        // 120 ohms to 13k in front of the memory; 0.35 s to 1.4 s for the way back.
        fall_ = 1.0 / (rate_ * kFarads * 120.0 * std::pow (108.0, attack_));
        rise_ = 1.0 / (rate_ * 0.35 * std::pow (4.0, attack_));
    }
    dsp::OnePole in_, out_, lift_, shelf_;
    double rate_ = 192000.0, attack_ = 0.3, fall_ = 0.0, rise_ = 0.0, track_ = 200.0e3, memory_ = kFull, bias_ = 1.0e-5, quiet_ = 1.0e-5;
    double air_ = 0.0, wet_ = 0.7, level_ = 1.0, knee_ = 2.4;
};

class Capstan final : public PedalBlock<CapstanModel>
{
public:
    enum Param { sustain, tone, attack, volume, blend, supply };
    explicit Capstan (const EffectInfo& info) : PedalBlock (info, { 4, -1, -1, 1500.0, 0.0 }) {}
protected:
    void control (CapstanModel& m, int index, double x) noexcept override
    {
        if (index == supply) { m.setSupply (x); return; }
        x *= 0.1;
        switch (index)
        {
            case volume:  m.setVolume (circuit::taperFraction (circuit::Taper::audio, x)); break;
            case sustain: m.setSustain (x); break;
            case tone:    m.setTone (x); break;
            case attack:  m.setAttack (x); break;
            default:      m.setBlend (x); break;
        }
    }
};
} // namespace

void addCapstan (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.capstan"; i.name = "Capstan"; i.reference = "Wampler Ego Compressor"; i.method = Method::behavioural;
    i.note = "Volume, Sustain, Tone, Attack and Blend as on the pedal, each doing what the maker's manual says. That a transconductance amplifier in a feedback loop does the work, that no bass is lost and that Tone reaches only the treble is what others found who compared it; "
             "no trace was found, so the loop is ours: the cell and how much it gets, the lift of 2 dB below 160 Hz, a rectifier with a threshold of 0.42 V, 4.7 uF behind 0.12 to 13 kilohms, and a way back of 0.35 to 1.4 s that follows Attack. "
             "Tone at zero changes nothing and adds up to 13 dB above some 2.6 kHz. 9 or 18 V, as the maker allows; that only the op-amps gain by it is our assumption.";
    i.params = { knob ("sustain", "Sustain", 5.0f), knob ("tone", "Tone", 3.0f), knob ("attack", "Attack", 3.0f), knob ("volume", "Volume", 6.5f), knob ("blend", "Blend", 7.0f), choices ("voltage", "Voltage", { "9 V", "18 V" }, 0) };
    addBlock<Capstan> (r, i);
}
} // namespace mr::dynamics
