// Drives and distortions of one maker, named after knots and what is on a ship. Kit/evidence/33-b01-wampler-a.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addBowlineDrive (Registry&);
void addHalyardDrive (Registry&);
void addMarlinspikeDistortion (Registry&);
void addBulwarkDistortion (Registry&);
void addCarrickDrive (Registry&);

void addWamplerA (Registry& r)
{
    addBowlineDrive (r);
    addHalyardDrive (r);
    addMarlinspikeDistortion (r);
    addBulwarkDistortion (r);
    addCarrickDrive (r);
}
} // namespace mr::drive
