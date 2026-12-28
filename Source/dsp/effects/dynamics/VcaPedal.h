#pragma once
// Compression sustainer with a log-controlled current VCA in a feedback loop.
//
//   input buffer and VCA input network       linear
//   VCA                                      ideal: 6.1 mV per dB at its control port
//   current to voltage stage, inverter       linear, clipped at the rails
//   two detector halves                      one node each, at half the rate
//   memory capacitor, clamp diode, J201      integrated, square law
//   tone stage, level, output follower       linear, clipped at the rails
//
// Audio is counted from the 4.6 V bias rail, the control side from ground.

#include "Kernel.h"

namespace mr::dynamics
{
class VcaModel
{
public:
    static constexpr double kSupply = 9.24, kBias = 4.6, kVoltsPerDb = 0.0061;
    static constexpr double kMemory = 4.7e-6;
    static constexpr double kUp = 3.4, kDown = -3.4;            // NE5532 on this supply
    // The J201 is spread over 0.2 to 1 mA. This current puts its source at the published 6.74 V.
    static constexpr double kIdss = 0.85e-3, kPinch = 0.8;

    void prepare (double rate) noexcept
    {
        rate_ = rate;
        half_ = rate > 150000.0;
        const double detectorRate = half_ ? 0.5 * rate : rate;
        for (auto* h : { &upper_, &lower_ }) h->prepare (detectorRate, 47.0e3, 10.0e-9, 1.0e6, Junction {});
        step_ = 1.0 / (detectorRate * kMemory);

        Net<5, 2, 2, 1, 1> a;
        a.source (1, 0); a.r (1, 2, 10.0e3); a.c (2, 3, 22.0e-9); a.r (3, 0, 1.0e6);
        a.opamp (3, 4, 4); a.c (4, 5, 1.0e-6); a.r (5, 0, 10.0e3); a.out (0, 5);
        a.reduce (rate, input_);
        const double g = std::tan (3.14159265358979 * std::min (8841.9, 0.45 * rate) / rate); // R9 and C3
        pole_ = g / (1.0 + g);
        Net<4, 2, 1, 1, 1> inv;
        inv.source (1, 0); inv.c (1, 2, 1.0e-6); inv.r (2, 3, 100.0e3); inv.opamp (0, 3, 4); inv.r (3, 4, 100.0e3);
        inv.out (0, 4);
        inv.reduce (rate, inverter_);
        lean_ = dip_ = 0.0;
        buildTone (true); buildLevel (true);
    }

    void wear() noexcept { lean_ = 0.0085; dip_ = 0.040; }
    void setSustain (double position) noexcept        { top_ = kSupply * (22.0e3 + 20.0e3 * position) / 46.7e3; rest_ = restVoltage(); }
    void setRecharge (double fraction) noexcept       { recharge_ = 22.0e3 + 250.0e3 * fraction; rest_ = restVoltage(); }
    void setTone (double position) noexcept           { tone_ = position; buildTone (false); }
    void setLevel (double fraction) noexcept          { level_ = fraction; buildLevel (false); }

    void reset() noexcept
    {
        buildTone (true); buildLevel (true);
        const double zero[1] { 0.0 };
        input_.settle (zero); inverter_.settle (zero); toneNet_.settle (zero); levelNet_.settle (zero);
        upper_.rest (0.0); lower_.rest (0.0);
        stage_ = 0.0; memory_ = rest_; odd_ = false;
        gain_ = gainAt (memory_);
    }

    double tick (double volts) noexcept
    {
        const double u[1] { volts };
        const double in = std::clamp (input_.out (0, u), kDown, kUp);
        input_.advance (u);
        const double d = (cell (in * gain_) - stage_) * pole_, v = std::clamp (d + stage_, kDown, kUp);
        stage_ = std::clamp (v + d, kDown, kUp);

        const double w[1] { v };
        const double flipped = std::clamp (inverter_.out (0, w), -kBias, kSupply - 1.5 - kBias);
        inverter_.advance (w);
        odd_ = ! odd_;
        if (odd_ || ! half_)
        {
            const double pull = upper_.tick (v, count_) + lower_.tick (flipped, count_);
            memory_ = std::max (memory_ + step_ * (flow (memory_) - pull), 0.05);
            gain_ = gainAt (memory_);
        }

        const double t[1] { std::clamp (toneNet_.out (0, w), kDown, kUp) };
        toneNet_.advance (w);
        const double y = levelNet_.out (0, t);
        levelNet_.advance (t);
        return y;
    }

    double reduction() const noexcept           { return std::max (0.0, 8.685889638 * std::log (gainAt (rest_) / gain_)); }

    double memoryVolts() const noexcept         { return memory_; }
    double followerVolts() const noexcept       { return top_; }
    double controlVolts() const noexcept        { return kBias + (source (memory_) - kBias) / 16.0; }
    double gainDb() const noexcept              { return 8.685889638 * std::log (gain_); }
    long long failures() const noexcept         { return count_.failures; }

private:
    // The log cell runs in class AB: the two halves hand the wave over near zero, where the gain is a
    // little lower, and one half is a little stronger than the other.
    double cell (double v) const noexcept { const double r = v / 0.10; return v + lean_ * std::sqrt (v * v + 1.0e-6) - dip_ * v / (1.0 + r * r); }
    // Current into the memory capacitor from the supply and out of it through the clamp diode.
    double flow (double v) const noexcept
    {
        double i, d;
        clamp_.eval (v - top_, i, d);
        return (kSupply - v) / recharge_ - i;
    }
    double restVoltage() const noexcept
    {
        double lo = 0.0, hi = kSupply;
        for (int n = 0; n < 50; ++n) { const double v = 0.5 * (lo + hi); (flow (v) > 0.0 ? lo : hi) = v; }
        return lo;
    }
    // Source of the J201: its current flows through 10k to ground and 16k to the bias rail.
    static double source (double gate) noexcept
    {
        constexpr double a = 1.0 / 10.0e3 + 1.0 / 16.0e3, b = kBias / 16.0e3;
        const double c = a * (gate + kPinch) - b;
        if (c <= 0.0) return b / a;
        const double z = (std::sqrt (a * a * kPinch * kPinch + 4.0 * kIdss * c) - a * kPinch) / (2.0 * kIdss);
        return gate + kPinch - kPinch * z;
    }
    static double gainAt (double gate) noexcept { return fastExp ((source (gate) - kBias) / 16.0 / kVoltsPerDb * 0.11512925464970228); }

    void buildTone (bool rest) noexcept
    {
        Net<6, 2, 1, 1, 1> n;
        n.source (1, 0); n.r (1, 2, 10.0e3); n.opamp (2, 3, 6); n.r (3, 6, 10.0e3);
        n.pot (2, 4, 3, 20.0e3, tone_); n.r (4, 5, 4.7e3); n.c (5, 0, 27.0e-9); n.out (0, 6);
        if (rest) n.reduce (rate_, toneNet_); else n.reduceMoving (rate_, toneNet_);
    }
    void buildLevel (bool rest) noexcept
    {
        Net<8, 2, 3, 1, 1> n;
        n.source (1, 0); n.c (1, 2, 47.0e-9); n.r (2, 3, 10.0e3); n.pot (0, 4, 3, 50.0e3, level_);
        n.c (4, 5, 47.0e-9); n.r (5, 0, 1.0e6); n.opamp (5, 6, 6);
        n.c (6, 7, 1.0e-6); n.r (7, 8, 1.0e3); n.r (8, 0, 100.0e3); n.out (0, 8);
        if (rest) n.reduce (rate_, levelNet_); else n.reduceMoving (rate_, levelNet_);
    }

    Net<5, 2, 2, 1, 1>::Model input_ {};
    Net<4, 2, 1, 1, 1>::Model inverter_ {};
    Net<6, 2, 1, 1, 1>::Model toneNet_ {};
    Net<8, 2, 3, 1, 1>::Model levelNet_ {};
    PulseHalf upper_, lower_;
    double lean_ = 0.0, dip_ = 0.0;
    Junction clamp_ {};
    SolverCount count_;
    double rate_ = 96000.0, step_ = 0.0, pole_ = 1.0, top_ = 6.33, recharge_ = 234.0e3, rest_ = 6.7, tone_ = 0.5, level_ = 0.3;
    double stage_ = 0.0, memory_ = 6.7, gain_ = 1.0;
    bool half_ = true, odd_ = false;
};
} // namespace mr::dynamics
