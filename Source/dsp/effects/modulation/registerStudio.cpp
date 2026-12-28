// Blocks 19 to 36 of the specification, in its order.
#include "register.h"

namespace mr::modulation
{
void addSeesawTremPan (Registry&);
void addCrossoverTremolo (Registry&);
void addStepTremolo (Registry&);
void addTallRotary (Registry&);
void addShortRotary (Registry&);
void addDrumRotary (Registry&);
void addThreeRotary (Registry&);
void addFreeRotary (Registry&);
void addStudioChorus (Registry&);
void addSweetChorus (Registry&);
void addSplitChorus (Registry&);
void addVoicesChorus (Registry&);
void addStillWaterChorus (Registry&);
void addMirrorChorus (Registry&);
void addThreeLineChorus (Registry&);
void addStudioFlanger (Registry&);
void addStudioPhaser (Registry&);
void addStudioVibrato (Registry&);

void addRotaryAndStudio (Registry& r)
{
    addSeesawTremPan (r);
    addCrossoverTremolo (r);
    addStepTremolo (r);
    addTallRotary (r);
    addShortRotary (r);
    addDrumRotary (r);
    addThreeRotary (r);
    addFreeRotary (r);
    addStudioChorus (r);
    addSweetChorus (r);
    addSplitChorus (r);
    addVoicesChorus (r);
    addStillWaterChorus (r);
    addMirrorChorus (r);
    addThreeLineChorus (r);
    addStudioFlanger (r);
    addStudioPhaser (r);
    addStudioVibrato (r);
}
} // namespace mr::modulation
