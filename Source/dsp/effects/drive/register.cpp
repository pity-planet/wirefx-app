#include "register.h"
#include "registerFillB.h"

#include "../../core/Effect.h"

namespace mr
{
void addMossDrive (Registry&);

namespace drive
{
void addAmberDrive (Registry&);
void addCedarDrive (Registry&);
void addFernDrive (Registry&);
void addMapleDrive (Registry&);
void addThistleDrive (Registry&);
void addSlateDistortion (Registry&);
void addShaleDistortion (Registry&);
void addBasaltDistortion (Registry&);
void addGraniteDistortion (Registry&);
void addFlintDistortion (Registry&);
void addMonsoonDistortion (Registry&);
void addDrizzleBoost (Registry&);
void addBrickDistortion (Registry&);
void addPebbleDistortion (Registry&);
void addGravelDrive (Registry&);
void addCanyonDistortion (Registry&);
void addGlacierDistortion (Registry&);
void addQuartzDistortion (Registry&);
void addJuniperDrive (Registry&);
void addDoubleJuniper (Registry&);
void addLinenBoost (Registry&);
void addPoppyDrive (Registry&);
void addHeatherBoost (Registry&);
void addEmberDrive (Registry&);
void addBirchDrive (Registry&);
void addClayDrive (Registry&);
void addBoutiqueDrives (Registry&);
void addBluesVariants (Registry&);
void addRatVariants (Registry&);
void addTubeScreamerVariants (Registry&);
void addBossVariants (Registry&);
void addRelatives (Registry&);
void addIconDrivesA (Registry&);
void addWindDrives (Registry&);
void addWamplerA (Registry&);
void addWamplerC (Registry&);
void addWamplerB (Registry&);
void addWholePedals (Registry&);
void addKeeleyDrives (Registry&);
void addGain06 (Registry&);
void addHornbeamPreamp (Registry&);
void addTwinstemDrive (Registry&);
void addSextantDrive (Registry&);
void addR03 (Registry&);
} // namespace drive

// In the order of research/specs/drive.json.
void registerDrive (Registry& r)
{
    addMossDrive (r);
    drive::addAmberDrive (r);
    drive::addCedarDrive (r);
    drive::addFernDrive (r);
    drive::addMapleDrive (r);
    drive::addThistleDrive (r);
    drive::addSlateDistortion (r);
    drive::addShaleDistortion (r);
    drive::addBasaltDistortion (r);
    drive::addGraniteDistortion (r);
    drive::addFlintDistortion (r);
    drive::addMonsoonDistortion (r);
    drive::addDrizzleBoost (r);
    drive::addBrickDistortion (r);
    drive::addPebbleDistortion (r);
    drive::addGravelDrive (r);
    drive::addCanyonDistortion (r);
    drive::addGlacierDistortion (r);
    drive::addQuartzDistortion (r);
    drive::addJuniperDrive (r);
    drive::addDoubleJuniper (r);
    drive::addLinenBoost (r);
    drive::addPoppyDrive (r);
    drive::addHeatherBoost (r);
    drive::addEmberDrive (r);
    drive::addBirchDrive (r);
    drive::addClayDrive (r);
    drive::addSecondThird (r);
    drive::addLastThird (r);
    drive::addBoutiqueDrives (r);
    drive::addBluesVariants (r);
    drive::addRatVariants (r);
    drive::addTubeScreamerVariants (r);
    drive::addBossVariants (r);
    drive::addRelatives (r);
    drive::addIconDrivesA (r);
    drive::addFillB (r);
    drive::addWindDrives (r);
    drive::addWamplerA (r);
    drive::addWamplerC (r);
    drive::addWamplerB (r);
    drive::addWholePedals (r);
    drive::addKeeleyDrives (r);
    drive::addGain06 (r);
    drive::addHornbeamPreamp (r);
    drive::addTwinstemDrive (r);
    drive::addSextantDrive (r);
    drive::addR03 (r);       // registerR03.cpp
}
} // namespace mr
