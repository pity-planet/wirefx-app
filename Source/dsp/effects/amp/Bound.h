#pragma once
// The last word on what an amplifier may put out, whatever happened inside. Full scale is
// far above rated power, so that no working amplifier ever gets here.
#include <algorithm>
#include <cmath>

namespace mr::amp
{
constexpr double kBroken = 30.0;                             // times full scale: no amplifier does that, its network has lost its way

// Untouched up to 2, never more than 3. What is no number becomes silence.
inline double bounded (double x) noexcept
{
    const double size = std::abs (x);
    if (size <= 2.0) return x;
    if (! std::isfinite (x)) return 0.0;
    return std::copysign (3.0 - 1.0 / (size - 1.0), x);
}
// The same behind the level control, which may add 20 dB.
inline float boundedOutput (double x) noexcept { return std::isfinite (x) ? (float) std::clamp (x, -8.0, 8.0) : 0.0f; }
} // namespace mr::amp
