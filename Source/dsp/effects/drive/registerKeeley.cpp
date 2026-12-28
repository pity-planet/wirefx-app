// Drives of one maker, named after tools for two hands. Kit/evidence/33-b02-keeley-a.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addSickleBoost (Registry&);
void addTandemDrive (Registry&);

void addKeeleyDrives (Registry& r)
{
    addSickleBoost (r);
    addTandemDrive (r);
}
} // namespace mr::drive
