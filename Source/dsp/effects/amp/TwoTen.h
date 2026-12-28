#pragma once
// A small transistor combo that is a computer inside: two jacks, two of everything, two ten-inch loudspeakers (TwoTen.cpp).
#include "../../core/Effect.h"

namespace mr::amp::ten
{
void registerTwoTen (Registry&);
// What the drawing gives as parts, as factors at a frequency, for the test: the filter of Line Out, that of Phones for the near and the far side, and how far
// the loudspeaker's own resistance shows at the power amplifier.
double lineOut (double hz) noexcept;
double phones (double hz, bool across) noexcept;
double intoLoudspeaker (double hz) noexcept;
} // namespace mr::amp::ten
