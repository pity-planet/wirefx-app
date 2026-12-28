// An optical compressor on a 9 V battery, solved from a drawing that builders have traced from the pedal.
//
//   in -- 10 nF, 1M -- follower -- 10k --+-- op-amp, gain of 2 to 22 by the trimmer --+-- 1k -- 1 uF -- 20k Volume -- out
//                                        |                                            |
//                          photocell of the VTL5C10                                 1k -- 20k Compress -- op-amp, gain of 8.7 -- 619 ohms -- its lamp
//                                                                                                              |
//                                                                     two diodes hold its output 1.1 V up: most of what the lamp needs to glow
//
// There is no rectifier and no capacitor between the wave and the lamp. The lamp sees the upper half of the wave as it is and is dark for the lower
// one, so all the memory of the pedal is in the cell, and what the cell cannot smooth stays in the note: a second harmonic that grows
// towards the low strings. What the lamp can get ends where the op-amp ends, a little more than a milliampere through 619 ohms: that is
// where the ratio, which has grown until then, goes back to one to one.
//
// The cell is of the kind the data sheet calls type 4. It is quick into the light, 1 ms, and comes back along a curve of its own: from
// a bright light by tens of ohms in a millisecond, and the darker it gets the more evenly, a decade in 0.4 s.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
// Resistance after the data sheet: 400 ohms at 2 mA, 3.8 times less from 0.5 to 5 mA, 400 kilohms at least after 10 s in the dark.
// Under half a milliampere the sheet only warns that it may be much higher; `kFaint` is ours.
class TypeFourCell
{
public:
    static constexpr double kDark = 2.0e-6, kSlope = 0.5798, kFaint = 5.0e-5;
    void prepare (double rate) noexcept { up_ = 1.0 - std::exp (-1.0 / (1.0e-3 * rate)); step_ = 1.0 / rate; }
    void reset() noexcept { g_ = kDark; }
    static double steady (double amps) noexcept
    {
        if (amps < 1.0e-8) return kDark;
        return kDark + fastExp (kSlope * std::log (amps / 2.0e-3)) / 400.0 * amps / (amps + kFaint);
    }
    double tick (double amps) noexcept
    {
        const double goal = steady (amps);
        if (goal > g_) g_ += up_ * (goal - g_);
        // 170 ms once it is dark, 2 kilohms at half of that: read from the turn-off curve of this material.
        else g_ -= std::min (1.0, step_ * (1.0 + 2.0e3 * g_) / 0.170) * (g_ - goal);
        return g_;
    }
    double now() const noexcept { return g_; }
private:
    double up_ = 1.0, step_ = 0.0, g_ = kDark;
};

class BareLampModel
{
public:
    static constexpr double kHalf = 4.2, kRail = 2.7;           // behind the diode in the supply; an LF353 ends 1.5 V before either end
    void prepare (double rate) noexcept
    {
        in_.set (rate, 1.0 / (2.0 * kPi * 10.0e-9 * 1.0e6)); out_.set (rate, 1.0 / (2.0 * kPi * 1.0e-6 * 21.0e3)); cell_.prepare (rate);
        // Two 1N4148 from the half supply, 4.7k to ground: what they drop is what the lamp's amplifier stands at.
        double v = 1.1; const Junction d; for (int n = 0; n < 20; ++n) v = 2.0 * d.voltage ((kHalf - v) / 4.7e3 - v / 10.0e3);
        idle_ = v; reset();
    }
    void reset() noexcept { in_.reset(); out_.reset(); cell_.reset(); led_ = 1.2; amps_ = 0.0; share_ = divide(); }
    void setCompress (double share) noexcept { sense_ = share * 20.0 / 21.0; }
    void setVolume (double share) noexcept   { volume_ = share * 20.0 / 21.0; }
    void setTrim (double gain) noexcept      { gain_ = gain; }
    double tick (double volts) noexcept
    {
        const double x = std::clamp (in_.high (volts), -kRail, kRail);
        const double y = std::clamp (gain_ * share_ * x, -kRail, kRail);
        // 10k back to an inverting input that sees 1.5k to the half supply and 10k to the diodes.
        const double lift = std::min (idle_ + sense_ * y * (1.0 + 10.0 / 1.5 + 1.0), kRail);
        amps_ = 0.0;
        if (lift > 1.25) led_ = solvePort (lift, -619.0, led_, lamp_.vt, amps_, count_, [this] (double v, double& i, double& d) { lamp_.eval (v, i, d); });
        cell_.tick (amps_); share_ = divide();
        return volume_ * out_.high (y);
    }
    double reduction() const noexcept { return std::max (0.0, 8.685889638 * std::log (kOpen / share_)); }
    double cellOhms() const noexcept  { return 1.0 / cell_.now(); }
private:
    static constexpr double kOpen = 1.0 / (1.0 + 10.0e3 * TypeFourCell::kDark);
    double divide() const noexcept { return 1.0 / (1.0 + 10.0e3 * cell_.now()); }
    Junction lamp_ { 4.2e-20, 2.0 * kVt };                       // 1.95 V at 1 mA, 2.2 V at 20 mA with its own resistance
    SolverCount count_;
    TypeFourCell cell_;
    dsp::OnePole in_, out_;
    double sense_ = 0.0, volume_ = 0.0, gain_ = 7.37, idle_ = 1.1, led_ = 1.2, amps_ = 0.0, share_ = kOpen;
};

class BareLamp final : public PedalBlock<BareLampModel>
{
public:
    enum Param { compress, volume, trim, mix };
    explicit BareLamp (const EffectInfo& info) : PedalBlock (info, { 4, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (BareLampModel& m, int index, double x) noexcept override
    {
        using circuit::Taper; using circuit::taperFraction;
        if (index == compress) m.setCompress (taperFraction (Taper::audio, 0.1 * x));
        else if (index == volume) m.setVolume (taperFraction (Taper::audio, 0.1 * x));
        else m.setTrim (dsp::dbToGain (x));
    }
};
} // namespace

void addBareLamp (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.bare-lamp"; i.name = "Bare Lamp"; i.reference = "Demeter COMP-1 Compulator"; i.method = Method::circuit;
    i.note = "Solved from the drawing builders have traced from the pedal, every part of it, with the cell after its data sheet (VTL5C10). No rectifier and no capacitor stand between the wave and the lamp: it lights with the upper half of the wave, and only the cell remembers. "
             "Trim is the trimmer in the side: 6 to 27 dB by the drawing, at 1.1 kilohms (17 dB) as it leaves the factory; the maker says about 20, and 26 at the most. The resistance of the cell under half a milliampere, the way it gets dark (read from the curve of a sister with the same material), "
             "the lamp's voltage at small currents and where the op-amps end are ours. Mix is an addition.";
    i.params = { knob ("compress", "Compress", 2.0f), knob ("volume", "Volume", 6.0f), linear ("trim", "Trim", Unit::decibel, 5.8f, 27.0f, 17.3f), mixParam() };
    addBlock<BareLamp> (r, i);
}
} // namespace mr::dynamics
