// Eight large spaces. They differ in what a hall can differ in: with or without
// audible walls, how the sound builds up, how the resonances are kept from standing
// still, and how the lines are joined.
#include "HallSets.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

double longestDecay (const Curve& c) noexcept { return c.mid * std::max ({ 1.0, c.low, c.high }); }

} // namespace

} // namespace mr::reverb
