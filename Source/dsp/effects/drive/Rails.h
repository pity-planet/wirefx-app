#pragma once
// The curve of a gain stage that runs into its supply, for the drives built stage by stage.

#include "Shapes.h"

namespace mr::drive
{
// A transistor stage between its rails: straight, a parabola of width 2 bend around the
// ceiling, then flat, with another ceiling for each half. With the integral that
// fuzz::Averaged needs.
struct Rails
{
    double up = 1.0, down = 1.0, bend = 0.4;
    double value (double x) const noexcept    { const double c = x >= 0.0 ? up : down; return c * shapes::hard (x / c, bend); }
    double integral (double x) const noexcept
    {
        const double c = x >= 0.0 ? up : down, a = std::abs (x) / c, o = a - (1.0 - bend);
        if (o <= 0.0) return c * c * 0.5 * a * a;
        if (o < 2.0 * bend) return c * c * (0.5 * a * a - o * o * o / (12.0 * bend));
        const double t = 1.0 + bend;
        return c * c * (0.5 * t * t - bend * bend / 1.5 + a - t);
    }
};
} // namespace mr::drive
