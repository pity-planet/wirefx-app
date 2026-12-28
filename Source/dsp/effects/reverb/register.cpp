#include "register.h"

#include "Block.h"

namespace mr
{
namespace reverb
{
// Halls.cpp
void addOpenHall (Registry&);
void addMellowHall (Registry&);
void addSwirlHall (Registry&);
void addMotionHall (Registry&);
void addBigSpace (Registry&);
void addLongSpace (Registry&);
void addOrbitHall (Registry&);
void addSkyWash (Registry&);
// Plates.cpp
void addBrightSheet (Registry&);
void addMotionPlate (Registry&);
void addTwinLoop (Registry&);
void addStudioPlate (Registry&);
void addQuickSheet (Registry&);
// Rooms.cpp
void addWarmRoom (Registry&);
void addOffMic (Registry&);
void addMotionRoom (Registry&);
void addNearAir (Registry&);
void addEchoChamber (Registry&);
void addStairwell (Registry&);
void addTiledBath (Registry&);
void addDeepCavern (Registry&);
void addSmallSpace (Registry&);
// TwoSpaces.cpp
void addTwoSpaces (Registry&);
// Swells.cpp
void addSlowBloom (Registry&);
void addGlintBloom (Registry&);
void addShapedTail (Registry&);
void addRepeatHaze (Registry&);
void addGrainPad (Registry&);
// Shimmers.cpp
void addTwinVoice (Registry&);
void addHalo (Registry&);
void addIntervalTank (Registry&);
void addOctaveHaze (Registry&);
void addOvertone (Registry&);
// SpringTanks.cpp
void addComboSpring (Registry&);
void addDripTank (Registry&);
void addBoxedSprings (Registry&);
void addLooseCoil (Registry&);
// BrownTank.cpp
void addBrownTank (Registry&);
// EventHorizon.cpp
void addEventHorizon (Registry&);
// ScatterCave.cpp, GatedBurst.cpp
void addScatterCave (Registry&);
void addGatedBurst (Registry&);
// Cumulus.cpp, VastNave.cpp, NightDrift.cpp
void addCumulus (Registry&);
void addVastNave (Registry&);
void addNightDrift (Registry&);
// StudioSpaces.cpp
void addStudioSpaces (Registry&);
// BoutiqueReverbs.cpp
void addBoutiqueReverbs (Registry&);
// Reverses.cpp
void addReverses (Registry&);
// FlipAnchor.cpp
void addFlipAnchor (Registry&);
// WeatherMap.cpp
void addWeatherMap (Registry&);
// registerWantedRoom.cpp
void addWantedRoom (Registry&);
void addFlyingFaders (Registry&);
// registerWalrus.cpp
void addWalrus (Registry&);
} // namespace reverb

void addIconReverbs (Registry&);
void registerReverb (Registry& r)
{
    using namespace reverb;
    addOpenHall (r);    addMellowHall (r);  addMotionHall (r);  addBigSpace (r);    addLongSpace (r);
    addSwirlHall (r);   addOrbitHall (r);   addSkyWash (r);     addDeepCavern (r);
    addWarmRoom (r);    addOffMic (r);      addMotionRoom (r);  addNearAir (r);     addSmallSpace (r);
    addEchoChamber (r); addStairwell (r);   addTiledBath (r);
    addBrightSheet (r); addMotionPlate (r); addStudioPlate (r); addTwinLoop (r);    addQuickSheet (r);
    addTwoSpaces (r);
    addComboSpring (r); addBrownTank (r);   addDripTank (r);    addBoxedSprings (r); addLooseCoil (r);
    addSlowBloom (r);   addGlintBloom (r);  addShapedTail (r);  addRepeatHaze (r);  addGrainPad (r);
    addTwinVoice (r);   addHalo (r);        addIntervalTank (r); addOctaveHaze (r); addOvertone (r);
    addEventHorizon (r);
    addScatterCave (r); addGatedBurst (r);
    addCumulus (r);     addVastNave (r);    addNightDrift (r);
    addStudioSpaces (r);
    addBoutiqueReverbs (r);
    addReverses (r);
    addIconReverbs (r); // IconReverbs.cpp
    addFlipAnchor (r);
    addWeatherMap (r);
    addWantedRoom (r); // registerWantedRoom.cpp
    addFlyingFaders (r);
    addWalrus (r); // registerWalrus.cpp
}
} // namespace mr
