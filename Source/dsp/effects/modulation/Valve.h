#pragma once
// Triode current after the plate curves published by Norman Koren, with slopes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace mr::modulation
{
struct Valve
{
    double mu, ex, kg1, kp, kvb;

    struct Current { double amperes, perGrid, perPlate; };
    Current at (double grid, double plate) const noexcept
    {
        if (plate <= 0.1) return { 0.0, 0.0, 1.0e-9 };
        const double root = std::sqrt (kvb + plate * plate), a = kp * (1.0 / mu + grid / root);
        const double up = a > 40.0 ? a : std::log1p (std::exp (a)), slope = a > 40.0 ? 1.0 : 1.0 / (1.0 + std::exp (-a));
        const double e = plate / kp * up;
        if (e < 1.0e-9) return { 0.0, 0.0, 1.0e-9 };
        const double i = 2.0 * std::pow (e, ex) / kg1, d = ex * i / e;
        return { i, d * plate * slope / root, d * (up / kp - plate * plate * grid * slope / (root * root * root)) };
    }
};
inline constexpr Valve kEcc82 { 21.5, 1.3, 1180.0, 84.0, 300.0 };

// The same currents without a logarithm or a power per call. The formula is a product of
// two curves, one of the plate voltage alone; both are worked out beforehand with their
// slopes and joined by cubics. Exact to about one part in a million.
class QuickValve
{
public:
    explicit QuickValve (const Valve& v) : v_ (v)
    {
        for (int i = 0; i <= kNodes; ++i)
        {
            const double a = kLow + kStepA * i, up = std::log1p (std::exp (a)), slope = 1.0 / (1.0 + std::exp (-a)), p = kStepP * i;
            drive_[(size_t) i] = { std::pow (up, v.ex), kStepA * v.ex * std::pow (up, v.ex - 1.0) * slope };
            const double scale = 2.0 / v.kg1 * std::pow (1.0 / v.kp, v.ex);
            plate_[(size_t) i] = i == 0 ? Node { 0.0, 0.0 } : Node { scale * std::pow (p, v.ex), kStepP * scale * v.ex * std::pow (p, v.ex - 1.0) };
        }
    }
    Valve::Current at (double grid, double plate) const noexcept
    {
        const double y = plate / kStepP;
        if (y < 4.0 || y >= kNodes) return v_.at (grid, plate);                 // the curve is too sharp near zero volts
        const double root = std::sqrt (v_.kvb + plate * plate), lean = v_.kp / root, a = v_.kp / v_.mu + lean * grid, x = (a - kLow) / kStepA;
        if (x < 0.0) return { 0.0, 0.0, 1.0e-9 };
        if (x >= kNodes) return v_.at (grid, plate);
        const Node d = read (drive_, x), p = read (plate_, y);
        const double steep = p.value * d.slope / kStepA;
        return { p.value * d.value, steep * lean, p.slope / kStepP * d.value - steep * lean * grid * plate / (root * root) };
    }

private:
    struct Node { double value = 0.0, slope = 0.0; };
    static constexpr int kNodes = 512;
    static constexpr double kLow = -32.0, kStepA = 0.125, kStepP = 0.75;       // up to 32 and to 384 V
    static Node read (const std::array<Node, kNodes + 1>& t, double x) noexcept
    {
        const size_t i = (size_t) x;
        const double f = x - (double) i, e = t[i + 1].value - t[i].value, c = 3.0 * e - 2.0 * t[i].slope - t[i + 1].slope, d = t[i].slope + t[i + 1].slope - 2.0 * e;
        return { t[i].value + f * (t[i].slope + f * (c + f * d)), t[i].slope + f * (2.0 * c + 3.0 * f * d) };
    }
    Valve v_;
    std::array<Node, kNodes + 1> drive_ {}, plate_ {};
};
inline const QuickValve kQuickEcc82 { kEcc82 };

// Both halves of the ECC82: one cathode resistor, 10k in each plate, then 47k with
// 33 nF and 12k in common.
struct Modulator
{
    static constexpr double kCathode = 1.5e3, kPlate = 10.0e3, kUpper = 12.0e3, kSupply = 210.0;

    void prepare (double rate) noexcept
    {
        conductance = 2.0 * rate * 33.0e-9;
        lower = 1.0 / (conductance + 1.0 / 47.0e3);
        // Rest: the capacitor carries nothing.
        ia = ib = 0.8e-3;
        const double keep = lower;
        lower = 47.0e3; held = 0.0;
        for (int k = 0; k < 200; ++k) solve (0.0, 0.0, 1);
        lower = keep;
        rest = ia + ib;
        heldRest = conductance * 47.0e3 * rest;
        iaRest = ia; ibRest = ib;
        reset();
    }
    void reset() noexcept { ia = iaRest; ib = ibRest; held = heldRest; }

    void solve (double gridA, double gridB, int rounds) noexcept
    {
        for (int k = 0; k < rounds; ++k)
        {
            const double i = ia + ib, cathode = kCathode * i, common = kSupply - kUpper * i - lower * (i + held) - cathode;
            const auto a = kQuickEcc82.at (std::min (gridA - cathode, 0.3), common - kPlate * ia);
            const auto b = kQuickEcc82.at (std::min (gridB - cathode, 0.3), common - kPlate * ib);
            const double load = kUpper + lower + kCathode;
            const double sa = a.perGrid * kCathode + a.perPlate * load, sb = b.perGrid * kCathode + b.perPlate * load;
            const double aa = 1.0 + sa + a.perPlate * kPlate, bb = 1.0 + sb + b.perPlate * kPlate;
            const double fa = ia - a.amperes, fb = ib - b.amperes, d = aa * bb - sa * sb;
            ia = std::max (0.0, ia - (fa * bb - fb * sa) / d);
            ib = std::max (0.0, ib - (fb * aa - fa * sb) / d);
        }
    }
    // Signal at the open end of the 12k resistor.
    double run (double gridA, double gridB) noexcept
    {
        // Starting from the last sample one round is enough for a quiet signal.
        for (int k = 0; k < 4; ++k)
        {
            const double a = ia, b = ib;
            solve (gridA, gridB, 1);
            if (std::abs (ia - a) + std::abs (ib - b) < 4.0e-6) break;
        }
        const double i = ia + ib, across = lower * (i + held);
        held = 2.0 * conductance * across - held;
        return -kUpper * (i - rest);
    }
    double plate() const noexcept { const double i = iaRest + ibRest; return kSupply - (kUpper + 47.0e3) * i - kPlate * iaRest; }
    double cathode() const noexcept { return kCathode * (iaRest + ibRest); }

    double conductance = 0.0, lower = 0.0, held = 0.0, heldRest = 0.0, ia = 0.0, ib = 0.0, iaRest = 0.0, ibRest = 0.0, rest = 0.0;
};
} // namespace mr::modulation
