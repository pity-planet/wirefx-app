// The boutique reverbs. Each has a network, a class and a file of its own.
#include "Block.h"

namespace mr::reverb
{
void addUmbra (Registry&);
void addAirOrgan (Registry&);
void addFourClimates (Registry&);
void addWornAndWhole (Registry&);
void addHeldBreath (Registry&);
void addTwinReversal (Registry&);
void addResonantDrift (Registry&);
void addVelvetBlur (Registry&);
void addCrackedSpring (Registry&);
void addClearEight (Registry&);
void addRackEight (Registry&);
void addSixChambers (Registry&);
void addNoiseWall (Registry&);
void addColdClock (Registry&);

void addBoutiqueReverbs (Registry& r)
{
    addUmbra (r); addAirOrgan (r); addFourClimates (r); addWornAndWhole (r); addHeldBreath (r);
    addTwinReversal (r); addResonantDrift (r); addVelvetBlur (r); addCrackedSpring (r); addClearEight (r);
    addRackEight (r); addSixChambers (r); addNoiseWall (r); addColdClock (r);
}
} // namespace mr::reverb
