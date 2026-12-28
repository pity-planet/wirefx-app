// Vibes and choruses of a list of wishes: a vibe under the foot, a vibe on nine volts, a chorus on the mains.
#include "register.h"

namespace mr::modulation
{
void addTreadleSwirl (Registry&);
void addFireflyVibe (Registry&);
void addGoldenrodChorus (Registry&);

void addVibes (Registry& r)
{
    addTreadleSwirl (r);
    addFireflyVibe (r);
    addGoldenrodChorus (r);
}
} // namespace mr::modulation
