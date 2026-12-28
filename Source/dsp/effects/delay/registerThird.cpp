#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace delay
{
// The last third of the specification, in its order.
void addRunaway (Registry&);
void addTapField (Registry&);
void addPrismTaps (Registry&);
void addSweptTape (Registry&);
void addTurningTape (Registry&);
void addSteppedFilter (Registry&);
void addSlowDawn (Registry&);
void addSlowTide (Registry&);
void addSlowReel (Registry&);
void addCorona (Registry&);
void addHeldChord (Registry&);
void addEvenSpread (Registry&);
void addSecondTake (Registry&);
void addLattice (Registry&);
void addStepRamp (Registry&);
void addLoopCatch (Registry&);
} // namespace delay

void registerDelayThird (Registry& r)
{
    delay::addRunaway (r);
    delay::addTapField (r);
    delay::addPrismTaps (r);
    delay::addSweptTape (r);
    delay::addTurningTape (r);
    delay::addSteppedFilter (r);
    delay::addSlowDawn (r);
    delay::addSlowTide (r);
    delay::addSlowReel (r);
    delay::addCorona (r);
    delay::addHeldChord (r);
    delay::addEvenSpread (r);
    delay::addSecondTake (r);
    delay::addLattice (r);
    delay::addStepRamp (r);
    delay::addLoopCatch (r);
}
} // namespace mr
