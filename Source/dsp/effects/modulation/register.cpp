#include "register.h"

namespace mr
{
namespace modulation
{
void addCompactChorus (Registry&);
void addEnsembleChorus (Registry&);
void addToneChorus (Registry&);
void addPitchVibrato (Registry&);
void addSlateFlanger (Registry&);
void addLongRangeFlanger (Registry&);
void addGlassFlanger (Registry&);
void addBatteryFlanger (Registry&);
void addPairedChorus (Registry&);
void addAmberPhaser (Registry&);
void addAmberTwinPhaser (Registry&);
void addCurrentPhaser (Registry&);
void addLamplightVibe (Registry&);
void addTwoTowerPhaser (Registry&);
void addSwingPhaser (Registry&);
void addNeonTremolo (Registry&);
void addValveBiasTremolo (Registry&);
void addSquareTremolo (Registry&);
void addBoutique (Registry&);
void addStudioMovers (Registry&);
void addIcons (Registry&);
void addBellRings (Registry&);
void addBreadKnife (Registry&);
void addTradewindTremolo (Registry&);
void addElevenShores (Registry&);
void addCompacts (Registry&);
void addCounterweightTremolo (Registry&);
void addSixCurrents (Registry&);
void addVibes (Registry&);
} // namespace modulation

// In the order of the specification.
void registerModulation (Registry& r)
{
    using namespace modulation;
    addCompactChorus (r);
    addEnsembleChorus (r);
    addToneChorus (r);
    addPitchVibrato (r);
    addSlateFlanger (r);
    addLongRangeFlanger (r);
    addGlassFlanger (r);
    addBatteryFlanger (r);
    addPairedChorus (r);
    addAmberPhaser (r);
    addAmberTwinPhaser (r);
    addCurrentPhaser (r);
    addLamplightVibe (r);
    addTwoTowerPhaser (r);
    addSwingPhaser (r);
    addNeonTremolo (r);
    addValveBiasTremolo (r);
    addSquareTremolo (r);
    addRotaryAndStudio (r);
    addMovement (r);
    addBoutique (r);
    addStudioMovers (r);
    addIcons (r);
    addBellRings (r);
    addBreadKnife (r);
    addTradewindTremolo (r);
    addElevenShores (r);
    addCompacts (r); // registerCompacts.cpp
    addCounterweightTremolo (r);
    addSixCurrents (r);
    addVibes (r); // registerVibes.cpp
}
} // namespace mr
