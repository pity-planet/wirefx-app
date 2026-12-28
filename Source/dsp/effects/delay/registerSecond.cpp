#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace delay
{
// The second third of the specification, in its order.
void addRackLine (Registry&);
void addCourtesyEcho (Registry&);
void addRoughConverter (Registry&);
void addRewind (Registry&);
void addVolley (Registry&);
void addBackhandVolley (Registry&);
void addTwinLines (Registry&);
void addHaloEcho (Registry&);
void addStaircase (Registry&);
void addHarmonySteps (Registry&);
void addTouchBloom (Registry&);
void addGyre (Registry&);
void addReverie (Registry&);
void addFourShot (Registry&);
void addShards (Registry&);
void addEchoRoom (Registry&);
} // namespace delay

void registerDelaySecond (Registry& r)
{
    delay::addRackLine (r);
    delay::addCourtesyEcho (r);
    delay::addRoughConverter (r);
    delay::addRewind (r);
    delay::addVolley (r);
    delay::addBackhandVolley (r);
    delay::addTwinLines (r);
    delay::addHaloEcho (r);
    delay::addStaircase (r);
    delay::addHarmonySteps (r);
    delay::addTouchBloom (r);
    delay::addGyre (r);
    delay::addReverie (r);
    delay::addFourShot (r);
    delay::addShards (r);
    delay::addEchoRoom (r);
}
} // namespace mr
