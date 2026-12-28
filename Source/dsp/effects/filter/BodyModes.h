#pragma once
// Bodies of string instruments, worked out from their size. The two lowest resonances
// are two masses on springs that share one cushion of air: the plug of air in the sound
// hole and the top plate. The numbers of the reference guitar are measurements printed in
// a paper (Savart Journal, article 19): 116, 130 and 219 Hz. Other bodies scale from it
// the way plates do: frequency with thickness over area, mass with area and thickness.
// All other geometries are our own. No recorded response is used anywhere.

#include "Sections.h"

#include <vector>

namespace mr::filter::voicing
{
struct Mode { double hz = 100.0, q = 10.0, gain = 1.0; };   // gain: against the top mode
constexpr int kModes = 6;                                   // air, top, four plate modes
using Modes = std::array<Mode, kModes>;

struct Geometry { double litres, holeRadiusMm, lowerBoutMm, thickness, loss = 1.0; }; // thickness and loss against the reference

namespace bodies
{
constexpr Geometry small       { 10.0, 47.5, 355.0, 1.00 };
constexpr Geometry standard    { 14.2, 50.8, 386.0, 1.06 };
constexpr Geometry dreadnought { 16.6, 50.8, 397.0, 1.10 };
constexpr Geometry jumbo       { 19.0, 52.5, 430.0, 1.18 };
constexpr Geometry hollow      { 17.0, 29.0, 419.0, 1.75, 1.4 };    // arched top, small holes, more loss
constexpr Geometry hollowBass  { 20.5, 29.0, 405.0, 1.95, 1.4 };
constexpr Geometry acousticBass { 24.0, 52.5, 432.0, 1.30 };
}

// Two coupled oscillators in SI units.
struct AirAndTop
{
    double volume, hole, plate;                 // m^3, m^2, m^2 (moving area)
    double plateMass, plateStiffness, plateLoss, airMass, airLoss;

    static constexpr double kSound = 343.0, kDensity = 1.205;
    double cushion() const noexcept { return kDensity * kSound * kSound / volume; }
    double airHz() const noexcept   { return std::sqrt (cushion() * hole * hole / airMass) / (2.0 * kPi); }
    double topHz() const noexcept   { return std::sqrt (plateStiffness / plateMass) / (2.0 * kPi); }

    struct Matrix { Complex top, air; double both; };
    Matrix at (Complex s) const noexcept
    {
        const double k = cushion();
        return { plateMass * s * s + plateLoss * s + plateStiffness + k * plate * plate, airMass * s * s + airLoss * s + k * hole * hole, k * plate * hole };
    }
    // Sound pressure far away for a force on the bridge, without the constant factors.
    double radiated (double hz) const noexcept
    {
        const Complex s (0.0, 2.0 * kPi * hz);
        const Matrix m = at (s);
        return std::abs (s * s * (plate * m.air - hole * m.both) / (m.top * m.air - m.both * m.both));
    }
    // Resonances of the pair, lower one first: zeros of the determinant, by Newton's
    // method from the loss-free solution.
    std::array<Mode, 2> resonances() const noexcept
    {
        const double k = cushion(), a = (plateStiffness + k * plate * plate) / plateMass, b = k * hole * hole / airMass;
        const double c = k * k * plate * plate * hole * hole / (plateMass * airMass), mean = 0.5 * (a + b), apart = std::sqrt (0.25 * (a - b) * (a - b) + c);
        std::array<Mode, 2> out;
        for (size_t i = 0; i < 2; ++i)
        {
            Complex s (0.0, std::sqrt (i == 0 ? mean - apart : mean + apart));
            for (int turn = 0; turn < 12; ++turn)
            {
                const Matrix m = at (s);
                const Complex slope = (2.0 * plateMass * s + plateLoss) * m.air + m.top * (2.0 * airMass * s + airLoss);
                s -= (m.top * m.air - m.both * m.both) / slope;
            }
            const double w = std::abs (s);
            out[i] = { w / (2.0 * kPi), -0.5 * w / s.real(), radiated (w / (2.0 * kPi)) };
        }
        return out;
    }
};

inline AirAndTop airAndTop (const Geometry& g) noexcept
{
    // The measured guitar: 11.83 l, plate 0.0665 kg on 99.95 kN/m, air plug 1.18 g.
    constexpr AirAndTop guitar { 0.01183, 0.008107, 0.03747, 0.06653, 9.995e4, 8.994, 0.001182, 0.03803 };
    constexpr double bout = 0.375, neck = 2.382;    // the plug is 2.382 hole radii long, as in the measured guitar
    const double radius = g.holeRadiusMm * 1.0e-3, area = (g.lowerBoutMm * 1.0e-3 / bout) * (g.lowerBoutMm * 1.0e-3 / bout);
    AirAndTop b;
    b.volume = g.litres * 1.0e-3;
    b.hole = kPi * radius * radius;
    b.plate = guitar.plate * area;
    b.plateMass = guitar.plateMass * area * g.thickness;
    const double w = 2.0 * kPi * guitar.topHz() * g.thickness / area;
    b.plateStiffness = b.plateMass * w * w;
    b.plateLoss = guitar.plateLoss * area * g.thickness * g.loss;
    b.airMass = AirAndTop::kDensity * b.hole * neck * radius;
    b.airLoss = guitar.airLoss * b.hole / guitar.hole;
    return b;
}

// Natural frequency of a simply supported plate against its lowest one. The top is 1.15
// times as long as wide and, with its braces, six times as stiff along the grain.
inline double plateRatio (int along, int across) noexcept
{
    const auto root = [] (double m, double n)
    {
        const double x = m * m / (1.15 * 1.15), y = n * n;
        return std::sqrt (6.0 * x * x + 2.4 * x * y + y * y);
    };
    return root (along, across) / root (1.0, 1.0);
}

inline Modes modesOf (const Geometry& g) noexcept
{
    const AirAndTop b = airAndTop (g);
    const auto low = b.resonances();
    const double plate = b.topHz();
    // How far the higher modes carry and how long they ring is our choice.
    return { { { low[0].hz, low[0].q, low[0].gain / low[1].gain }, { low[1].hz, low[1].q, 1.0 },
               { plate * plateRatio (1, 2), 25.0, dsp::dbToGain (-9.0) }, { plate * plateRatio (2, 1), 28.0, dsp::dbToGain (-12.0) },
               { plate * plateRatio (1, 3), 30.0, dsp::dbToGain (-6.0) }, { plate * plateRatio (2, 3), 32.0, dsp::dbToGain (-12.0) } } };
}

// A double bass: 190 l behind 145 cm^2 of f-holes, a plate of 1 kg that moves 0.2 m^2.
// The free plate (104 Hz) and the depth of the holes (48 mm) are fitted so that the
// coupled pair falls on published averages of full-size basses, 65 and 110 Hz. The plate
// modes are spread over the published range of 150 to 400 Hz.
inline AirAndTop uprightAirAndTop() noexcept
{
    constexpr double hole = 0.0145, air = AirAndTop::kDensity * hole * 0.048, plate = 2.0 * kPi * 104.0, whistle = 2.0 * kPi * 68.8;
    return { 0.190, hole, 0.20, 1.0, plate * plate, plate / 14.0, air, whistle * air / 18.0 };
}
inline Modes uprightModes() noexcept
{
    const auto low = uprightAirAndTop().resonances();
    return { { { low[0].hz, low[0].q, low[0].gain / low[1].gain }, { low[1].hz, low[1].q, 1.0 },
               { 150.0, 16.0, dsp::dbToGain (-6.0) }, { 196.0, 18.0, dsp::dbToGain (-7.0) }, { 257.0, 20.0, dsp::dbToGain (-8.0) }, { 336.0, 20.0, dsp::dbToGain (-9.0) } } };
}

// Response of the modes in parallel. `inTurn` gives every other mode the opposite sign:
// alone, the modes then leave no holes between them, as in the coupled equations. Next to
// the direct sound all signs are equal, which can only add.
inline Complex responseOf (const Modes& modes, double hz, bool inTurn) noexcept
{
    Complex sum = 0.0;
    for (int i = 0; i < kModes; ++i)
    {
        const Mode& m = modes[(size_t) i];
        const Complex h = m.gain / Complex (1.0, m.q * (hz / m.hz - m.hz / hz));
        sum += inTurn && (i & 1) != 0 ? -h : h;
    }
    return sum;
}

class ModeBank
{
public:
    void prepare (double sampleRate, const Modes& modes, bool inTurn) noexcept
    {
        for (size_t i = 0; i < (size_t) kModes; ++i)
        {
            band_[i].bandpass (sampleRate, modes[i].hz, modes[i].q);
            gain_[i] = inTurn && (i & 1) != 0 ? -modes[i].gain : modes[i].gain;
        }
        reset();
    }
    void reset() noexcept { for (auto& b : band_) b.reset(); }
    double process (double x) noexcept
    {
        double sum = 0.0;
        for (size_t i = 0; i < (size_t) kModes; ++i) sum += gain_[i] * band_[i].process (x);
        return sum;
    }
    // The four plate modes with a weight of their own each, for a wide image.
    double process (double x, const std::array<double, kModes>& weight) noexcept
    {
        double sum = 0.0;
        for (size_t i = 0; i < (size_t) kModes; ++i) sum += weight[i] * gain_[i] * band_[i].process (x);
        return sum;
    }
private:
    std::array<dsp::Biquad, kModes> band_;
    std::array<double, kModes> gain_ {};
};

// Above 1.5 kHz a body has too many modes to count. A row of short all-pass loops, all
// losing 60 dB in 15 ms, spreads that range in time without a tone of its own.
class DenseField
{
public:
    static constexpr double kFrom = 1500.0, kDecay = 0.015;
    void prepare (double sampleRate)                    // allocates
    {
        constexpr double ms[] { 0.53, 0.83, 1.27, 1.90 };
        for (size_t i = 0; i < loops_.size(); ++i)
        {
            const auto n = (size_t) std::max (1.0, std::round (ms[i] * 1.0e-3 * sampleRate));
            loops_[i].memory.assign (n, 0.0);
            loops_[i].back = std::pow (10.0, -3.0 * (double) n / (kDecay * sampleRate));
        }
        cut_.highpass (sampleRate, kFrom, 0.7071);
        reset();
    }
    void reset() noexcept
    {
        cut_.reset();
        for (auto& l : loops_) { std::fill (l.memory.begin(), l.memory.end(), 0.0); l.at = 0; }
    }
    double process (double x) noexcept
    {
        x = cut_.process (x);
        for (auto& l : loops_)
        {
            double& slot = l.memory[l.at];
            const double delayed = slot, in = x + l.back * delayed;
            slot = in;
            if (++l.at == l.memory.size()) l.at = 0;
            x = delayed - l.back * in;
        }
        return x;
    }
private:
    struct Loop { std::vector<double> memory { 0.0 }; size_t at = 0; double back = 0.0; };
    std::array<Loop, 4> loops_;
    dsp::Biquad cut_;
};
} // namespace mr::filter::voicing
