#pragma once
// The part of a cabinet that no microphone setting changes: one type of driver in
// one box. The equations are "responseSteps" 1 to 5 in research/specs/cab.json;
// steps 6 to 14 are in Builder.cpp.

#include "Kinds.h"

#include <complex>
#include <optional>
#include <vector>

namespace mr::cab
{
using Complex = std::complex<double>;

constexpr double kSound = 343.0;            // speed of sound, m/s
constexpr double kTau = 6.283185307179586476925;

// The square of |2 J1(x) / x|, which says how much a disc sends to the side.
class DiscTable
{
public:
    // The table is made once, by the first prepare().
    static const DiscTable& get();
    double squared (double x) const noexcept
    {
        const double at = x * kPerUnit;
        if (at >= (double) kSize) return 1.27324 / (x * x * x); // the middle of the ripples
        const int i = (int) at;
        return (double) value_[i] + (at - i) * (double) (value_[i + 1] - value_[i]);
    }
    // The same with a floor, for a source that is never perfectly even.
    double soft (double x, double floor) const noexcept { return (squared (x) + floor * floor) / (1.0 + floor * floor); }

private:
    DiscTable();
    static constexpr int kPerUnit = 128, kSize = 64 * kPerUnit;
    std::vector<float> value_;
};

// The frequencies a response is calculated at: 0 .. fs / 2 in even steps.
struct Grid
{
    void prepare (double sampleRate);
    double sampleRate = 48000.0, step = 0.0;
    int length = 0, bins = 0;       // of the transform; bins = length / 2 + 1
    std::vector<double> hz;         // the first one is a third of a step, not zero
    std::vector<double> logHz;
};

// Our own small live room, metres. Floor, ceiling, left, right, behind the microphone.
struct Room
{
    static constexpr double length = 5.2, width = 4.1, height = 2.7, cabinetFromWall = 1.7, behind = 0.6;
    static constexpr double reflects[5] { 0.75, 0.55, 0.55, 0.55, 0.5 };
    static constexpr double upTo[5] { 8000.0, 4000.0, 5000.0, 5000.0, 4000.0 };
};

struct Geometry
{
    double edges[4] {};             // from the driver with the microphone to left, right, bottom, top
    double others[7] {};            // distances to the other drivers, nearest first
    int numOthers = 0;
    double driverHeight = 0.0;      // above the bottom of the box
    double inside[3] {};            // width, height, depth
    struct Wave { double hz, db; } waves[9] {}; // standing waves, as heard by this driver
    int numWaves = 0;
    double panelHz = 0.0, panelDb = 0.0;
};

// Volume velocity of the cone and of the port at low frequencies, against the same
// driver far above its resonance.
struct LowEnd
{
    enum class Kind { flat, closed, vented } kind = Kind::flat; // an open box counts as closed: only the numbers differ
    double resonance = 0.0, q = 1.0;                            // of the driver in its box; of the driver alone when vented
    double tuning = 0.0, load = 0.0;

    struct Flow { double coneRe, coneIm, portRe, portIm; };
    Flow at (double hz) const noexcept;
};

class Source
{
public:
    // One driver type of a cabinet. `otherDriver` takes Cabinet::otherDriver instead of Cabinet::driver.
    Source (const Cabinet&, bool otherDriver);
    // A small sound source in free air, for the blocks that are a microphone only.
    static Source point (double height);

    // Allocates.
    void prepare (const Grid&);

    LowEnd lowEnd (double damping) const noexcept;
    double qTotal (double damping) const noexcept;
    double coneDb (double hz) const noexcept;   // break-up and upper limit
    double boxDb (double hz) const noexcept;    // standing waves, panel or air column
    double radiatingRadius (double hz) const noexcept;

    bool isPoint = false;
    Cabinet box;
    Driver unit {};                 // with the changes of this cabinet
    Geometry geometry;
    double radius = 0.05;           // of the cone, metres
    int count = 1;                  // drivers in the box
    double load = 0.0;              // compliance of the driver against that of its share of the box
    std::optional<Construction> construction; // when the cabinet has a body
    const Cone* character = nullptr;

    // Per bin of the grid.
    std::vector<float> fixedLog;    // cone and box, natural logarithm of the magnitude
    std::vector<float> active;      // radius that still radiates
    std::vector<float> disc;        // |2 J1 (x) / x| for x = k * active
    std::vector<float> directRe, directIm, behindRe, behindIm; // of the construction

private:
    Source() = default;
    void measure();
};

// A peaking section of the analogue world, as a ratio of power.
inline double peakPower (double hz, double centre, double q, double gain40 /* 10^(dB / 40) */) noexcept
{
    const double x = hz / centre, r = 1.0 - x * x, up = x * gain40 / q, down = x / (gain40 * q);
    return (r * r + up * up) / (r * r + down * down);
}

// dB of an on-axis curve: straight lines over the logarithm of the frequency.
double curveDb (const Microphone&, double hz) noexcept;
} // namespace mr::cab
