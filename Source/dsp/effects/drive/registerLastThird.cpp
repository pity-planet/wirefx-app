// The behavioural types from Broad Distortion to Ferric Drive, in the order of
// research/specs/drive.json.
#include "register.h"

#include "../../core/Effect.h"

namespace mr::drive
{
void addBroadDistortion (Registry&);
void addSingingDistortion (Registry&);
void addRegisterDistortion (Registry&);
void addIronDistortion (Registry&);
void addLowDrive (Registry&);
void addRegisterBass (Registry&);
void addLowDistortion (Registry&);
void addSplitDrive (Registry&);
void addLowIron (Registry&);
void addWorkshopDrive (Registry&);
void addForward (Registry&);
void addHeavyFinish (Registry&);
void addAnvilDistortion (Registry&);
void addAlleyDistortion (Registry&);
void addLagoonDrive (Registry&);
void addStrataDistortion (Registry&);
void addDeltaDistortion (Registry&);
void addHarborDrive (Registry&);
void addVelvetPreamp (Registry&);
void addFoundryDrive (Registry&);
void addBoulderDrive (Registry&);
void addPaperHorn (Registry&);
void addGridCrusher (Registry&);
void addMorphDrive (Registry&);
void addQuarryDistortion (Registry&);
void addCairnDrive (Registry&);
void addFerricDrive (Registry&);

void addLastThird (Registry& r)
{
    addBroadDistortion (r);
    addSingingDistortion (r);
    addRegisterDistortion (r);
    addIronDistortion (r);
    addLowDrive (r);
    addRegisterBass (r);
    addLowDistortion (r);
    addSplitDrive (r);
    addLowIron (r);
    addWorkshopDrive (r);
    addForward (r);
    addHeavyFinish (r);
    addAnvilDistortion (r);
    addAlleyDistortion (r);
    addLagoonDrive (r);
    addStrataDistortion (r);
    addDeltaDistortion (r);
    addHarborDrive (r);
    addVelvetPreamp (r);
    addFoundryDrive (r);
    addBoulderDrive (r);
    addPaperHorn (r);
    addGridCrusher (r);
    addMorphDrive (r);
    addQuarryDistortion (r);
    addCairnDrive (r);
    addFerricDrive (r);
}
} // namespace mr::drive
