// The blocks named after winds: well-known pedals that were missing, each solved from the values of its own circuit.
// In the order of Tests/DriveTestWinds.cpp.
#include "register.h"

#include "../../core/Effect.h"

namespace mr::drive
{
void addSimoomDistortion (Registry&);
void addHarmattanDistortion (Registry&);
void addBuranDistortion (Registry&);
void addPapagayoDistortion (Registry&);
void addTehuanoDistortion (Registry&);
void addWilliwawDistortion (Registry&);
void addNortherDrive (Registry&);
void addSolanoDrive (Registry&);
void addZephyrDrive (Registry&);
void addCierzoDrive (Registry&);
void addKonaDistortion (Registry&);
void addTramontaneDrive (Registry&);
void addFoehnDrive (Registry&);
void addMistralPreamp (Registry&);

void addWindDrives (Registry& r)
{
    addSimoomDistortion (r);
    addHarmattanDistortion (r);
    addBuranDistortion (r);
    addPapagayoDistortion (r);
    addTehuanoDistortion (r);
    addWilliwawDistortion (r);
    addNortherDrive (r);
    addSolanoDrive (r);
    addZephyrDrive (r);
    addCierzoDrive (r);
    addKonaDistortion (r);
    addTramontaneDrive (r);
    addFoehnDrive (r);
    addMistralPreamp (r);
}
} // namespace mr::drive
