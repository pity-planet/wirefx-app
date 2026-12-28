#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace grain
{
void addSwarm (Registry&);
void addSharedClock (Registry&);
void addThreeHeads (Registry&);
void addHandTape (Registry&);
void addWornLayers (Registry&);
void addLongMemory (Registry&);
void addTouchSampler (Registry&);
void addCrossStitch (Registry&);
void addEightGlitches (Registry&);
void addShortCatch (Registry&);
} // namespace grain

void registerGrain (Registry& r)
{
    grain::addSwarm (r);
    grain::addSharedClock (r);
    grain::addThreeHeads (r);
    grain::addHandTape (r);
    grain::addWornLayers (r);
    grain::addLongMemory (r);
    grain::addTouchSampler (r);
    grain::addCrossStitch (r);
    grain::addEightGlitches (r);
    grain::addShortCatch (r);
}
} // namespace mr
