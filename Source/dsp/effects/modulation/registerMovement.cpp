// Blocks 37 to 53 of the specification.
#include "register.h"

namespace mr::modulation
{
void addStudioTremolo (Registry&);
void addTouchPanner (Registry&);
void addPatternSlicer (Registry&);
void addWarpVibe (Registry&);
void addTouchFlanger (Registry&);
void addEndlessPhaser (Registry&);
void addSaucerWarble (Registry&);
void addTwinSweep (Registry&);
void addTumbleFilter (Registry&);
void addCarrierRing (Registry&);
void addTrackingRing (Registry&);
void addRampRing (Registry&);
void addFrequencyShift (Registry&);
void addTapeColour (Registry&);
void addChewedTape (Registry&);
void addLooseDouble (Registry&);
void addStillDetune (Registry&);

void addMovement (Registry& r)
{
    addStudioTremolo (r);
    addTouchPanner (r);
    addPatternSlicer (r);
    addWarpVibe (r);
    addTouchFlanger (r);
    addEndlessPhaser (r);
    addSaucerWarble (r);
    addTwinSweep (r);
    addTumbleFilter (r);
    addCarrierRing (r);
    addTrackingRing (r);
    addRampRing (r);
    addFrequencyShift (r);
    addTapeColour (r);
    addChewedTape (r);
    addLooseDouble (r);
    addStillDetune (r);
}
} // namespace mr::modulation
