#pragma once
// Optical compressor with a tilt behind it.
//
//   follower, 100k into the photocell                       a divider that only the light moves
//   op-amp, gain of 3 to 33 set by Comp                     what comes out is what is judged: more gain, more compression
//   two transistors, one for each half-wave, behind 0.1 kHz they start at a junction's 0.6 V, and that is the threshold
//   2.2 uF, 3.3k and the lamp                               the transistors pull, the lamp follows within 7 ms
//   tilt                                                    one op-amp, one pot, two capacitors: the centre lies near 900 Hz
//
// The photocell is the one named in the parts list, with the curve and speeds of its data sheet.

#include "Kernel.h"
#include "../filter/OptoCircuit.h"

namespace mr::dynamics
{
class TiltLight
{
public:
    static constexpr double kSupply = 8.65, kRail = 3.7, kLamp = 1.75;
    void prepare (double rate) noexcept
    {
        rate_ = rate; half_ = rate > 80000.0; const double slow = half_ ? 0.5 * rate : rate;
        in_.set (rate, 4.0); couple_.set (rate, 3.4); hear_.set (slow, 101.0); ear_.set (slow, 106.0);
        for (auto* h : { &up_, &down_ }) h->prepare (slow, 100.0, 10.0e-9, 220.0e3, Junction {});
        step_ = 1.0 / (slow * 2.2e-6); cell_.prepare (slow); r6_ = 0.5 / (rate * 1.0e-6);
        buildTilt (true); reset();
    }
    void setComp (double p) noexcept  { back_ = 6.4e3 + 100.0e3 * p; }
    void setTilt (double p) noexcept  { tilt_ = p; buildTilt (false); }
    void setVolume (double share) noexcept { volume_ = share * 100.0 / 110.0; }
    void reset() noexcept
    {
        in_.reset(); couple_.reset(); hear_.reset(); ear_.reset(); up_.rest (0.0); down_.rest (0.0);
        const double zero[1] { 0.0 }; tiltNet_.settle (zero); e6_ = 0.0; node_ = kSupply - kLamp; amps_ = 0.0; odd_ = false; cell_.reset (0.0); share_ = divide();
    }
    double tick (double volts) noexcept
    {
        const double x = couple_.high (in_.high (volts)) * share_;
        // 3.3k and 1 uF below the inverting input, 6.4k and the track above it.
        const double leg = (x - e6_) / (3.3e3 + r6_); e6_ += 2.0 * r6_ * leg;
        const double y = std::clamp (x + back_ * leg, -kRail, kRail);
        odd_ = ! odd_;
        if (odd_ || ! half_)
        {
            const double pull = std::min (up_.tick (hear_.high (y), count_) + down_.tick (-ear_.high (y), count_), std::max (node_ - 0.08, 0.0) / 40.0);
            amps_ = std::max (kSupply - kLamp - node_, 0.0) / 3.3e3;
            node_ = std::max (node_ + step_ * (amps_ - pull), 0.05);
            cell_.process (amps_); share_ = divide();
        }
        const double u[1] { y }, z = std::clamp (tiltNet_.out (0, u), -kRail, kRail); tiltNet_.advance (u);
        return -volume_ * z;
    }
    double reduction() const noexcept { return std::max (0.0, -8.685889638 * std::log (share_ / kOpen)); }
    double lampAmps() const noexcept  { return amps_; }
    long long failures() const noexcept { return count_.failures; }
private:
    static constexpr double kOpen = 475.0e3 / 575.0e3;
    double divide() noexcept { const double g = cell_.now() + 1.0 / 475.0e3; return 1.0 / (1.0 + 100.0e3 * g); }
    void buildTilt (bool rest) noexcept
    {
        Net<7, 2, 2, 1, 1> n;                       // 1 in, 2 and 3 the ends of the track, 4 its wiper, 5 out, 6 and 7 inside the two series pairs
        n.source (1, 0); n.r (1, 2, 47.5e3); n.r (2, 6, 15.0e3); n.c (6, 5, 5.6e-9); n.c (1, 7, 5.6e-9); n.r (7, 3, 15.0e3); n.r (3, 5, 47.5e3);
        n.pot (2, 4, 3, 50.0e3, tilt_); n.opamp (0, 4, 5); n.out (0, 5);
        if (rest) n.reduce (rate_, tiltNet_); else n.reduceMoving (rate_, tiltNet_);
    }
    // The data sheet's cell, and what it stands at without a step.
    struct Eye : filter::Photocell { double g = 1.0e-7; double process (double amps) noexcept { return g = filter::Photocell::process (amps); } void reset (double amps) noexcept { filter::Photocell::reset (amps); g = 1.0 / filter::photocellOhms (amps); } double now() const noexcept { return g; } };
    dsp::OnePole in_, couple_, hear_, ear_;
    PulseHalf up_, down_;
    SolverCount count_;
    Eye cell_;
    Net<7, 2, 2, 1, 1>::Model tiltNet_ {};
    double rate_ = 96000.0, step_ = 0.0, r6_ = 0.0, back_ = 50.0e3, tilt_ = 0.5, volume_ = 0.5, e6_ = 0.0, node_ = 7.0, amps_ = 0.0, share_ = kOpen;
    bool half_ = true, odd_ = false;
};
} // namespace mr::dynamics
