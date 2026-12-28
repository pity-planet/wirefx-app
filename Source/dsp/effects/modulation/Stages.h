#pragma once
// Phase-shifting stages other than the plain op-amp all-pass in Modulation.h, and
// the lamp that steers some of them.

#include "Modulation.h"

namespace mr::modulation
{
// All-pass stage whose resistor is a junction FET, as in the orange phasers.
struct FetStage : AllPass
{
    // 5.7 mA with the gate at its source, pinched off at -2.6 V: read from the curves that a
    // paper of the DAFx-14 conference shows of a FET measured in this very circuit.
    static constexpr double kBeta = 5.7e-3 / (2.6 * 2.6);

    static double conductance (double overdrive) noexcept { return 2.0 * kBeta * overdrive; } // for a small signal

    // Voltage at the + pin. `overdrive` is how far the gate stands above pinch-off, `fixed`
    // the conductance of the resistor beside the channel. The channel current is
    // beta (2 o v - v v) up to v = o and constant beyond, so the sum of currents is a
    // quadratic or a straight line in v.
    double fetPin (double in, double fixed, double overdrive) const noexcept
    {
        const double current = g * in - x, sum = g + fixed;
        const double beyond = (current - kBeta * overdrive * overdrive) / sum;
        if (beyond >= overdrive) return beyond;
        const double b = sum + 2.0 * kBeta * overdrive;
        return 2.0 * current / (b + std::sqrt (std::max (0.0, b * b - 4.0 * kBeta * current)));
    }
    double runFet (double in, double fixed, double overdrive) noexcept
    {
        const double p = fetPin (in, fixed, overdrive);
        settle (in, p);
        return 2.0 * p - in;
    }
};

// The transconductor sees input and output through 27k each against 1k, a 29th of
// their sum, and charges the capacitor between them until that sum is zero.
struct CurrentStage
{
    static constexpr double kFarads = 6.8e-9, kTwoVt = 2.0 * circuit::kVt;

    void prepare (double rate, double inputOhms) noexcept
    {
        const double sum = 1.0 / inputOhms + 1.0 / 27.0e3 + 1.0 / 1.0e3;
        fromIn = 1.0 / inputOhms / sum / kTwoVt; fromOut = 1.0 / 27.0e3 / sum / kTwoVt;
        half = 1.0 / (2.0 * rate * kFarads);
        reset();
    }
    void reset() noexcept { volts = current = 0.0; }
    // Control current that puts the corner at `hz`.
    static double currentFor (double hz) noexcept { return 2.0 * kPi * hz * kFarads * kTwoVt * 27.0e3 * (2.0 / 27.0e3 + 1.0 / 1.0e3); }

    double run (double in, double bias) noexcept
    {
        const double held = volts - half * current, p = (fromIn + fromOut) * in + fromOut * held, m = fromOut * half * bias;
        double s = p / (1.0 + m);
        for (int k = 0; k < 2; ++k) { const double t = soft (s); s -= (s + m * t - p) / (1.0 + m * (1.0 - t * t)); }
        current = bias * soft (s);
        volts = held - half * current + 1.0e-30;
        return in + volts;
    }
    // Output for a small signal: slope * in + offset.
    double slope (double bias) const noexcept  { return 1.0 - half * bias * (fromIn + fromOut) / (1.0 + fromOut * half * bias); }
    double offset (double bias) const noexcept { const double held = volts - half * current; return held * (1.0 - half * bias * fromOut / (1.0 + fromOut * half * bias)); }

    double fromIn = 0.0, fromOut = 0.0, half = 0.0, volts = 0.0, current = 0.0;
};

// Both phases of the splitter meet at the base of the next one: the collector
// through the phase capacitor, the emitter through 1 uF, the photocell and 4.7k.
struct VibeStage
{
    static constexpr double kCollector = 4.7e3; // source resistance of the upper phase

    void prepare (double rate, double farads) noexcept { h = 1.0 / (2.0 * rate * farads); hc = 1.0 / (2.0 * rate * 1.0e-6); reset(); }
    void reset() noexcept { v1 = i1 = v2 = i2 = 0.0; }
    double run (double collector, double emitter, double cellOhms, double sourceOhms = kCollector) noexcept
    {
        const double e1 = v1 + h * i1, e2 = v2 + hc * i2, g1 = 1.0 / (sourceOhms + h), g2 = 1.0 / (cellOhms + 4.7e3 + hc);
        const double v = (g1 * (collector - e1) + g2 * (emitter - e2)) / (g1 + g2);
        i1 = g1 * (collector - v - e1); i2 = g2 * (emitter - v - e2);
        v1 = e1 + h * i1; v2 = e2 + hc * i2 + 1.0e-30;
        return v;
    }
    double h = 0.0, hc = 0.0, v1 = 0.0, i1 = 0.0, v2 = 0.0, i2 = 0.0;
};

// Lamp and photocells for one side. The filament is heated by the square of the
// current and cools by radiation, so it is slow when dim; its light rises steeply
// with temperature and the cells turn that into a resistance. The five figures are fitted to
// what a paper of the DAFx-19 conference measured on an original: the hollow at Intensity 7 and
// 2 Hz (100 Hz to 6.8 kHz, up in 0.16 s and down in 0.23 s), and cells that go from
// 6 to 13 kilohms when lit to 2.6 to 4.2 megohms in the dark.
struct Lamp
{
    void prepare (double fs) noexcept { dt = 1.0 / (0.0256 * fs); cell.prepare (fs, 0.015, 0.024); }
    static double steady (double current) noexcept { return std::max (0.12, std::pow (std::max (current, 0.0), 2.0 / 3.0)); }
    static double ohms (double t) noexcept { return std::min (4.0e6, 4.4e3 * std::pow (t, -8.0)); }
    void snap (double current) noexcept { heat = steady (current); cell.snap (ohms (heat)); }
    double next (double current) noexcept
    {
        heat = std::max (0.12, heat + dt * heat * (current * current - heat * heat * heat));
        return cell.next (ohms (heat));
    }
    double dt = 0.0, heat = 0.5;
    Photocell cell;
};
} // namespace mr::modulation
