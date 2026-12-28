// The octave, pitch and freeze devices with an engine of their own, one function each.
#include "../../core/Effect.h"

namespace mr::pitch
{
void addLowSwitch (Registry&);
void addSpliceBox (Registry&);
void addShiftPedals (Registry&);
void addStandingAir (Registry&);
void addNineTapes (Registry&);
void addTenDoors (Registry&);

void addCollected (Registry& r)
{
    addLowSwitch (r);
    addSpliceBox (r);
    addShiftPedals (r);
    addStandingAir (r);
    addNineTapes (r);
    addTenDoors (r);
}
} // namespace mr::pitch
