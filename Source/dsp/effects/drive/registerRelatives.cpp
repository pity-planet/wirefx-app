// The relatives that came last: the BluesBreaker and its descendants, a Centaur with an equalizer, two of Keeley's,
// the BOSS and JHS double, and a bass drive with three characters. Kit/evidence/31-drives-a.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addBreakerDrives (Registry&);
void addMarigoldDrive (Registry&);
void addHawthornDrive (Registry&);
void addTwinflowerDrive (Registry&);
void addFoxgloveDrive (Registry&);
void addDriftwoodDrive (Registry&);

void addRelatives (Registry& r)
{
    addBreakerDrives (r);
    addMarigoldDrive (r);
    addHawthornDrive (r);
    addTwinflowerDrive (r);
    addFoxgloveDrive (r);
    addDriftwoodDrive (r);
}
} // namespace mr::drive
