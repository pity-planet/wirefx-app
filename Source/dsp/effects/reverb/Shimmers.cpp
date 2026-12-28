// Five reverbs with pitch voices in them. They differ in how often a sound is shifted
// and what may be tuned: two voices with a level each, two voices with their own
// regeneration in a tight or a broad kind, voices before or inside a ring, one soft
// octave through half a tank, one voice in one half of a figure of eight.
#include "Networks.h"
#include "PitchVoice.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

double longestDecay (const Curve& c) noexcept { return c.mid * std::max ({ 1.0, c.low, c.high }); }

// Waves longer than the window of a voice come out of it unshifted and in step with those
// that went in, and with a long decay an offset would build up without end. No voice may
// give any of that back.
constexpr double kStillHz = 40.0;

// Direction of the lines from `first`, every `stride`-th, with the signs of the output.
template <int N>
float listen (const float* v, int first, int stride, float k) noexcept
{
    float s = 0.0f;
    for (int i = first; i < N; i += stride) s += (i >> 1) % 2 ? -v[i] : v[i];
    return k * s;
}
template <int N>
void giveUp (float* v, int first, int stride, float amount) noexcept
{
    for (int i = first; i < N; i += stride) v[i] -= (i >> 1) % 2 ? -amount : amount;
}

} // namespace

} // namespace mr::reverb
