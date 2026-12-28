#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace dynamics
{
void addOtaSquash (Registry&);
void addShuntJfet (Registry&);
void addVcaSustain (Registry&);
void addPhotoSustain (Registry&);
void addFetLimiters (Registry&);
void addOpticalLeveler (Registry&);
void addBusVca (Registry&);
void addSlowBow (Registry&);
void addRackCompressors (Registry&);
void addCleanCompressors (Registry&);
void addSteadySlope (Registry&);
void addRisingSlope (Registry&);
void addEarlyLimiter (Registry&);
void addThreeRooms (Registry&);
void addThreeLocks (Registry&);
void addFinalCoat (Registry&);
void addVoicedSustain (Registry&);
void addStringSense (Registry&);
void addLowStringSense (Registry&);
void addBoostComp (Registry&);
void addGates (Registry&);
void addSwells (Registry&);
void addFeedback (Registry&);
void addBassControl (Registry&);
void addLaterPedals (Registry&);
void addCapstan (Registry&);
void addDeepRiver (Registry&);
void addFourRungs (Registry&);
void addPartedStrings (Registry&);
void addBroadCrossing (Registry&);
void addBareLamp (Registry&);
void addStopLine (Registry&);
void addThreeFalls (Registry&);
void addStillEngine (Registry&);
} // namespace dynamics

void registerDynamics (Registry& r)
{
    dynamics::addOtaSquash (r);
    dynamics::addShuntJfet (r);
    dynamics::addVcaSustain (r);
    dynamics::addPhotoSustain (r);
    dynamics::addFetLimiters (r);
    dynamics::addOpticalLeveler (r);
    dynamics::addBusVca (r);
    dynamics::addSlowBow (r);
    dynamics::addRackCompressors (r);
    dynamics::addCleanCompressors (r);
    dynamics::addSteadySlope (r);
    dynamics::addRisingSlope (r);
    dynamics::addEarlyLimiter (r);
    dynamics::addThreeRooms (r);
    dynamics::addThreeLocks (r);
    dynamics::addFinalCoat (r);
    dynamics::addVoicedSustain (r);
    dynamics::addStringSense (r);
    dynamics::addLowStringSense (r);
    dynamics::addBoostComp (r);
    dynamics::addGates (r);
    dynamics::addSwells (r);
    dynamics::addFeedback (r);
    dynamics::addBassControl (r);
    dynamics::addLaterPedals (r);
    dynamics::addCapstan (r);
    dynamics::addDeepRiver (r);
    dynamics::addFourRungs (r);
    dynamics::addPartedStrings (r);
    dynamics::addBroadCrossing (r);
    dynamics::addBareLamp (r);
    dynamics::addStopLine (r);
    dynamics::addThreeFalls (r);
    dynamics::addStillEngine (r);
}
} // namespace mr
