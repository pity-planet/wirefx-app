#pragma once
// Side chain of a console bus compressor: rectifier, ratio network, timing.
//
//   |x| / R37 --+-- summing node of an inverting op-amp, at 0 V
//               +-- bias from -12 V                              F = Rf (|x| / 20k - 12 / Rb)
//               +-- feedback Rf from the point F, diode D4 to the op-amp's output
//   F, one diode down, one diode up through D6, attack resistor --> capacitor
//
// Voltages are written as positive although the drawing has them negative. The
// drop of D4 lowers the output as much as D6 takes, so compression starts where F
// leaves zero, not a diode drop later.

#include "Kernel.h"

namespace mr::dynamics
{
class BusSideChain
{
public:
    static constexpr double kVoltsPerDb = 0.1;       // at the buffer after the capacitor, inferred
    static constexpr double kRectifier = 20.0e3, kRail = 12.0;

    struct Ratio { double feedback, bias; bool knee; };
    // 1.5:1 is ours: the 2:1 position with half the feedback resistance.
    static Ratio ratio (int step) noexcept
    {
        const auto par = [] (double a, double b) { return a * b / (a + b); };
        switch (step)
        {
            case 0:  return { 0.5 * par (1.0e6, 270.0e3), 3.9e6, false };
            case 1:  return { par (1.0e6, 270.0e3), 3.9e6, true };
            case 2:  return { par (1.0e6, 510.0e3), 1.5e6, false };
            default: return { 1.0e6, 1.2e6, false };
        }
    }

    void prepare (double rate) noexcept    { rate_ = rate; setRelease (release_); }
    void setRatio (int step) noexcept      { set_ = ratio (step); }
    void setAttack (int step) noexcept     { constexpr double r[6] { 820.0, 2.7e3, 8.2e3, 27.0e3, 82.0e3, 270.0e3 }; attack_ = r[std::clamp (step, 0, 5)]; }
    void setRelease (int step) noexcept
    {
        constexpr double r[4] { 180.0e3, 270.0e3, 560.0e3, 1.2e6 };
        const double held = volts();
        const bool was = auto_;
        release_ = std::clamp (step, 0, 4);
        auto_ = release_ == 4;
        fastR_ = auto_ ? 91.0e3 : r[release_]; fastC_ = 0.47e-6;
        slowR_ = 750.0e3; slowC_ = 6.8e-6;
        if (was != auto_) { fast_ = auto_ ? 0.0 : held; slow_ = auto_ ? held : 0.0; } // the switch takes another capacitor
    }
    void reset() noexcept { fast_ = slow_ = junction_ = 0.0; }

    // F for a rectified level, with the diode that bends the 2:1 position a second time.
    double drive (double x) noexcept
    {
        const double i = x / kRectifier - kRail / set_.bias, f = set_.feedback * i;
        if (! set_.knee || f < 1.2) return f;
        // D7 from the summing node to the middle of 68k (to F) and 620k (to +12 V).
        const double g = 1.0 / 68.0e3 + 1.0 / 620.0e3;
        double through = 0.0;
        // f = Rf (i - i7); the middle node m = -v of the diode: (f - v) / 68k - (12 + v) / 620k = i7
        const double p = (f / 68.0e3 - kRail / 620.0e3) / g, k = -(1.0 + set_.feedback / 68.0e3) / g;
        bend_ = solvePort (p, k, bend_, diode_.vt, through, count_, [this] (double v, double& c, double& d) { diode_.eval (v, c, d); });
        return f - set_.feedback * through;
    }

    // One step with the rectified level x; returns the voltage at the buffer.
    double tick (double x) noexcept
    {
        const double t = 1.0 / rate_, load = 1.0 / 3.3e6;    // R13 sees the whole network
        const double now = fast_ + slow_;
        const double gf = fastC_ / t + 1.0 / fastR_, gs = slowC_ / t + 1.0 / slowR_;
        // Backward steps of the two capacitors for a charging current i.
        const double f0 = (fast_ * fastC_ / t - now * load) / gf, s0 = auto_ ? (slow_ * slowC_ / t - now * load) / gs : 0.0;
        const double z = 1.0 / gf + (auto_ ? 1.0 / gs : 0.0);
        double i = 0.0;
        const double f = drive (x);
        if (f > 0.0)
        {
            const double up = f + diode_.voltage (x / kRectifier - kRail / set_.bias);
            const double p = up - f0 - s0;
            if (p > 0.1) junction_ = solvePort (p, -(attack_ + z), junction_, diode_.vt, i, count_, [this] (double v, double& c, double& d) { diode_.eval (v, c, d); });
            i = std::max (i, 0.0);
        }
        fast_ = f0 + i / gf;
        slow_ = auto_ ? s0 + i / gs : 0.0;
        return volts();
    }

    double volts() const noexcept        { return fast_ + slow_; }
    long long failures() const noexcept  { return count_.failures; }

private:
    double rate_ = 96000.0, attack_ = 82.0e3, fastR_ = 180.0e3, fastC_ = 0.47e-6, slowR_ = 750.0e3, slowC_ = 6.8e-6;
    double fast_ = 0.0, slow_ = 0.0, junction_ = 0.0, bend_ = 0.0;
    int release_ = 0;
    bool auto_ = false;
    Ratio set_ = ratio (2);
    Junction diode_ {};
    SolverCount count_;
};
} // namespace mr::dynamics
