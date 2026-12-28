// Two pedals that were here once, left because each was too near to a block that stays, and come back with a machine of their own. Kit/evidence/33-r03-pedals.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addSlipwayBoost (Registry&);
void addRatlineDrive (Registry&);

void addR03 (Registry& r)
{
    addSlipwayBoost (r);
    addRatlineDrive (r);
}
} // namespace mr::drive
