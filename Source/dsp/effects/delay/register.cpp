#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace delay
{
// One per block, in the file of the block. In the order of the specification.
void addDuskBucket (Registry&);
void addLongBucket (Registry&);
void addThreeHeadLoop (Registry&);
void addPlainLoop (Registry&);
void addSlidingHead (Registry&);
void addValveSlidingHead (Registry&);
void addSteelDrum (Registry&);
void addAmberLine (Registry&);
void addWornReel (Registry&);
void addSlickDisk (Registry&);
void addClearLine (Registry&);
void addDriftDuck (Registry&);
void addRippleLine (Registry&);
void addChorusedEcho (Registry&);
void addTiltEcho (Registry&);
void addFeltEcho (Registry&);
void addGrainDrift (Registry&);
// Boutique and rack units, each with an engine of its own.
void addFerricEcho (Registry&);
void addCascadeTaps (Registry&);
void addNightBucket (Registry&);
void addPreampRack (Registry&);
void addGrainSwarm (Registry&);
void addFrostSlices (Registry&);
// ClockTower.cpp
void addClockTower (Registry&);
void addChalkLine (Registry&);
void addSixtyFourTaps (Registry&);
void addStudioEchoes (Registry&);
// Delays that are half a looper.
void addLoopDelays (Registry&);
void addSaltReel (Registry&);
// registerWantedRoom.cpp
void addWantedRoom (Registry&);
void addCrescentBucket (Registry&);
} // namespace delay

void addBoutiqueDelays (Registry&);
void addIconDelays (Registry&);
void registerDelay (Registry& r)
{
    delay::addDuskBucket (r);
    delay::addLongBucket (r);
    delay::addThreeHeadLoop (r);
    delay::addPlainLoop (r);
    delay::addSlidingHead (r);
    delay::addValveSlidingHead (r);
    delay::addSteelDrum (r);
    delay::addAmberLine (r);
    delay::addWornReel (r);
    delay::addSlickDisk (r);
    delay::addClearLine (r);
    delay::addDriftDuck (r);
    delay::addRippleLine (r);
    delay::addChorusedEcho (r);
    delay::addTiltEcho (r);
    delay::addFeltEcho (r);
    delay::addGrainDrift (r);
    registerDelaySecond (r);
    registerDelayThird (r);
    delay::addFerricEcho (r);
    delay::addCascadeTaps (r);
    delay::addNightBucket (r);
    delay::addPreampRack (r);
    delay::addGrainSwarm (r);
    delay::addFrostSlices (r);
    delay::addSixtyFourTaps (r);
    addBoutiqueDelays (r); // BoutiqueRegister.cpp
    delay::addStudioEchoes (r);
    delay::addLoopDelays (r);
    addIconDelays (r); // IconDelays.cpp
    delay::addSaltReel (r);
    delay::addClockTower (r); // ClockTower.cpp
    delay::addChalkLine (r); // ChalkLine.cpp
    delay::addWantedRoom (r); // registerWantedRoom.cpp
    delay::addCrescentBucket (r);
}
} // namespace mr
