#include "registerFillB.h"

#include "../../core/Effect.h"

namespace mr::drive
{
void addEstuaryBass (Registry&);
void addSaxifrageDrive (Registry&);
void addPorphyryDistortion (Registry&);
void addWazaMetal (Registry&);
void addArboretumDrive (Registry&);
void addCopalBass (Registry&);
void addPumiceDistortion (Registry&);

void addFillB (Registry& r)
{
    addEstuaryBass (r);
    addSaxifrageDrive (r);
    addPorphyryDistortion (r);
    addWazaMetal (r);
    addArboretumDrive (r);
    addPumiceDistortion (r);
    addCopalBass (r);
}
} // namespace mr::drive
