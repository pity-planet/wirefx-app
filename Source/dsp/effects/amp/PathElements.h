#pragma once
// The elements of a path at work. Everything a control moves goes through a Glide at the
// control step and then in a straight line from sample to sample.

#include "PathShapes.h"

#include <memory>

namespace mr::amp::path
{
// Positions of the controls, in the units of the display.
struct Settings
{
    const PathData* data = nullptr;
    const float* value = nullptr;
    double position (int param) const noexcept;             // 0 to 1
    int choice (int param) const noexcept { return (int) std::lround (value[param]); }
    double of (const Range&) const noexcept;                // the quantity itself: decibels, hertz ..
    bool active (const When& w) const noexcept { return w.param < 0 || ((w.mask >> choice (w.param)) & 1u) != 0; }
};

class Element
{
public:
    // rate: of the samples it will see; step: samples between two control steps; stride:
    // samples for one of the host's.
    struct Place { double rate = 48000.0, stepsPerSecond = 3000.0; int step = 16, stride = 1; };
    virtual ~Element() = default;
    virtual void aim (const Settings&) noexcept = 0;        // the controls have moved
    virtual bool step (bool now) noexcept = 0;              // one control step; now: be there. False when nothing moves
    virtual void run (int channel, double* x, int count) noexcept = 0;
    virtual void both (double* left, double* right, int count) noexcept { run (0, left, count); run (1, right, count); }
    virtual void commit() noexcept {}                       // after all channels: the walks go on from here
    virtual void reset() noexcept = 0;
    virtual void calm() noexcept {}                         // states too small to matter become zero
    virtual void share() noexcept = 0;                      // the second channel takes over the state of the first
    virtual double reduction() const noexcept { return 0.0; }
};
std::unique_ptr<Element> makeElement (const Part&, const Settings&, const Element::Place&, double powerTrim, double preampTrim);
inline bool isCurve (Kind k) noexcept
{
    return k == Kind::clip || k == Kind::triode || k == Kind::jfet || k == Kind::inverter || k == Kind::transformer || k == Kind::power;
}
} // namespace mr::amp::path
