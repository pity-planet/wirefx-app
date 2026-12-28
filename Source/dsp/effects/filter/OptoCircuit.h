#pragma once
// Parts of a filter swept by a lamp and two photocells: the input stage, the
// detector with its lamp driver, the photocell, and a two-integrator filter whose
// integrator resistors are photocells. Volts, ohms and seconds throughout.

#include "FilterDsp.h"

namespace mr::filter
{
// Inverting op-amp stage with a coupling capacitor in series with its input
// resistor: x - capacitor - r - inverting input, `feedback` to the output.
class InvertingStage
{
public:
    void prepare (double sampleRate, double farads, double feedback) noexcept { half_ = 0.5 / (sampleRate * farads); feedback_ = feedback; reset(); }
    void reset() noexcept { memory_ = 0.0; }
    void setInput (double ohms) noexcept { input_ = ohms; }
    double process (double x) noexcept
    {
        constexpr Rail supply {};
        double i = (x - memory_) / (input_ + half_), y = -feedback_ * i;
        const double held = supply (y);
        // At the rail the inverting input leaves ground and the feedback resistor joins the input's.
        if (held != y) { y = held; i = (x - memory_ - y) / (input_ + half_ + feedback_); }
        memory_ += 2.0 * half_ * i;         // trapezoidal: capacitor voltage plus half a step of current
        return y;
    }
private:
    double half_ = 0.0, feedback_ = 1.0, input_ = 1.0e4, memory_ = 0.0;
};

// Half-wave rectifier, storage capacitor and lamp driver.
class LampDetector
{
public:
    static constexpr double kStore = 4.7e-6, kLampOhms = 2.0e3; // the lamp resistor is not on the drawing: a middle value
    static constexpr double kFeedback = 1.0e6, kHighest = 7.4;   // the rail less a diode drop

    void prepare (double sampleRate) noexcept { step_ = 1.0 / sampleRate; half_ = 0.5 / (sampleRate * 2.2e-6); setTimes (330.0, 47.0e3); setDown (false); reset(); }
    void reset() noexcept { memory_ = envelope_ = 0.0; }
    void setTimes (double chargeOhms, double bleedOhms) noexcept
    {
        bleed_ = step_ / (bleedOhms * kStore); charge_ = step_ / (chargeOhms * kStore);
        falling_ = 1.0 / (1.0 + bleed_); rising_ = 1.0 / (1.0 + bleed_ + charge_);
    }
    void setDown (bool down) noexcept { down_ = down; input_ = down ? parallel (22.0e3, 12.0e3) : 22.0e3; }
    // From the input stage's output to the voltage on the storage capacitor.
    double process (double a) noexcept
    {
        // 2.2 uF into the rectifier. One diode holds the inverting input at ground on the
        // blocked half-wave; on the other it is lost when the output reaches its limit.
        double i = (a - memory_) / (input_ + half_), target = -kFeedback * i;
        if (target > kHighest) { target = kHighest; i = (a - memory_ - target) / (input_ + half_ + kFeedback); }
        memory_ += 2.0 * half_ * i;
        // The rectifier's loop keeps the capacitor from falling below ground although the
        // bleed resistor goes to -9 V.
        target = std::max (target, 0.0);
        envelope_ = target > envelope_ ? (envelope_ + charge_ * target - 9.0 * bleed_) * rising_ : (envelope_ - 9.0 * bleed_) * falling_;
        return envelope_;
    }
    void setEnvelope (double volts) noexcept { envelope_ = volts; }
    double envelope() const noexcept { return envelope_; }
    // Voltage across the lamp resistor. The driver has 8 V to spare for it and the lamp.
    double lampVolts() const noexcept { return std::clamp (down_ ? 7.2 - envelope_ : envelope_, 0.0, 6.3); }
    double lampAmps() const noexcept  { return lampVolts() / kLampOhms; }

private:
    double step_ = 1.0, half_ = 0.0, input_ = 22.0e3, memory_ = 0.0, bleed_ = 0.0, charge_ = 0.0, falling_ = 1.0, rising_ = 1.0, envelope_ = 0.0;
    bool down_ = false;
};

// Resistance over lamp current from the data sheet curve of a VTL5C3, which stands
// in for the original cell. Straight lines between the points on logarithmic axes;
// the first one goes on down to the dark resistance.
inline double photocellOhms (double amps) noexcept
{
    struct Point { double ma, ohms; };
    static constexpr Point curve[] { { 0.2, 400.0e3 }, { 0.5, 90.0e3 }, { 1.0, 30.0e3 }, { 3.0, 10.0e3 }, { 10.0, 4.0e3 }, { 40.0, 1.3e3 } };
    constexpr double dark = 10.0e6;
    const double ma = amps * 1000.0;
    if (ma < 1.0e-3) return dark;
    int k = 0;
    while (k < 4 && ma > curve[k + 1].ma) ++k;
    const Point &a = curve[k], &b = curve[k + 1];
    return std::min (dark, a.ohms * std::pow (ma / a.ma, std::log (b.ohms / a.ohms) / std::log (b.ma / a.ma)));
}

// The cell takes time: 2.5 ms to 63 % of a higher conductance. In the dark carriers
// recombine the slower the fewer are left, so the resistance climbs along a straight
// line, 100 k in 35 ms.
class Photocell
{
public:
    void prepare (double sampleRate) noexcept { up_ = 1.0 - std::exp (-1.0 / (0.0025 * sampleRate)); down_ = 100.0e3 / 0.035 / sampleRate; reset (0.0); }
    void reset (double amps) noexcept { g_ = 1.0 / photocellOhms (amps); }
    double process (double amps) noexcept   // siemens
    {
        const double goal = 1.0 / photocellOhms (amps);
        if (goal > g_) g_ += up_ * (goal - g_); else g_ = (g_ + down_ * goal * goal) / (1.0 + down_ * g_);
        return g_;
    }
private:
    double up_ = 1.0, down_ = 0.0, g_ = 1.0e-7;
};

// Summing amplifier and two inverting integrators:
//
//   hp = 2 v - lp,  v = (r a + 4.7 k bp) / (r + 4.7 k)      r: 12 k plus the peak pot
//   bp = -w / s hp,  lp = -w / s bp                          w = 1 / (R C)
//
// All three amplifiers stop at their rails. An integrator that stops loses its
// virtual ground, and its capacitor goes on charging from what is left.
class OptoFilter
{
public:
    struct Out { double hp, bp, lp; };
    void reset() noexcept { p1_ = p2_ = f1_ = f2_ = 0.0; }
    // Share of the input and of the band-pass in the summing amplifier's output.
    void setPeak (double ohms) noexcept { in_ = 2.0 * ohms / (4.7e3 + ohms); damp_ = 2.0 * 4.7e3 / (4.7e3 + ohms); }
    // g = tan (w / 2 fs)
    Out process (double a, double g) noexcept
    {
        const double h1 = p1_ + g_ * f1_, h2 = p2_ + g_ * f2_, x = in_ * a; // the memories, with the last step's own g
        // p1 and p2 are the voltages across the capacitors, bp = -p1 and lp = -p2.
        double p1 = (h1 + g * (x + h2)) / (1.0 + g * (damp_ + g)), p2 = h2 - g * p1;
        double hp = x - damp_ * p1 + p2;
        const double open = supply.open();
        if (std::abs (hp) <= open && std::abs (p1) <= open && std::abs (p2) <= open)
        {
            f1_ = hp; f2_ = -p1; p1_ = p1; p2_ = p2; g_ = g;
            return { hp, -p1, -p2 };
        }
        double s1 = 0.0, s2 = 0.0;
        for (int turn = 0; turn < 30; ++turn)
        {
            s1 = supply (p1); s2 = supply (p2);
            const double sum = x - damp_ * s1 + s2;
            hp = supply (sum);
            const double e1 = h1 + g * (hp - p1 + s1) - p1, e2 = h2 + g * (s2 - p2 - s1) - p2;
            const double d1 = supply.slope (p1), d2 = supply.slope (p2), dh = supply.slope (sum);
            const double m11 = 1.0 + g * (1.0 - d1 + dh * damp_ * d1), m12 = -g * dh * d2, m21 = g * d1, m22 = 1.0 + g * (1.0 - d2);
            const double inverse = 1.0 / (m11 * m22 - m12 * m21), t1 = (e1 * m22 - m12 * e2) * inverse, t2 = (m11 * e2 - m21 * e1) * inverse;
            p1 += t1; p2 += t2;
            if (std::abs (t1) + std::abs (t2) < 1.0e-9) break;
        }
        s1 = supply (p1); s2 = supply (p2); hp = supply (x - damp_ * s1 + s2);
        f1_ = hp - p1 + s1; f2_ = s2 - p2 - s1; p1_ = p1; p2_ = p2; g_ = g;
        return { hp, -s1, -s2 };
    }

private:
    static constexpr Rail supply {};        // 8 V, a type 4558 on two 9 V batteries
    double in_ = 1.0, damp_ = 1.0, p1_ = 0.0, p2_ = 0.0, f1_ = 0.0, f2_ = 0.0, g_ = 0.0;
};
} // namespace mr::filter
