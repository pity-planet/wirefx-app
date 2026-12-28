// More pedals of one maker, named after the ropes and sails that belong to the knots of registerWamplerA.cpp. Kit/evidence/33-b01-wampler-b.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addHawserFuzz (Registry&);
void addMizzenDrive (Registry&);
void addSheepshankDrive (Registry&);
void addForesailDrive (Registry&);
void addMainsailDrive (Registry&);

void addWamplerB (Registry& r)
{
    addHawserFuzz (r);
    addMizzenDrive (r);
    addSheepshankDrive (r);
    addForesailDrive (r);
    addMainsailDrive (r);
}
} // namespace mr::drive
