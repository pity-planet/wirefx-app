// Reverbs that everybody asks for by name. Every one has an engine of its own in its own file.
#include "../../core/Effect.h"

namespace mr
{
namespace reverb
{
void addOneKnob (Registry&);
void addSliderHall (Registry&);
void addWanderingHall (Registry&);
void addMatrixChamber (Registry&);
void addHungSteel (Registry&);
void addLeverRoom (Registry&);
void addPresetNinety (Registry&);
void addNinetyNine (Registry&);
void addFourInARow (Registry&);
void addPocketHall (Registry&);
void addSwayingHall (Registry&);
void addDozenSpaces (Registry&);
void addClearEvening (Registry&);
} // namespace reverb

void addIconReverbs (Registry& r)
{
    reverb::addOneKnob (r);
    reverb::addSliderHall (r);
    reverb::addWanderingHall (r);
    reverb::addMatrixChamber (r);
    reverb::addHungSteel (r);
    reverb::addLeverRoom (r);
    reverb::addPresetNinety (r);
    reverb::addNinetyNine (r);
    reverb::addFourInARow (r);
    reverb::addPocketHall (r);
    reverb::addSwayingHall (r);
    reverb::addDozenSpaces (r);
    reverb::addClearEvening (r);
}
} // namespace mr
