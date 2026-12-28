#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace cab
{
void addSingleCabinets (Registry&);
void addDoubleCabinets (Registry&);
void addQuadCabinets (Registry&);
void addNeutralCabinets (Registry&);
void addBassCabinets (Registry&);
void addMoreBassCabinets (Registry&);
void addVoices (Registry&);           // made of the neutral cabinets
void addMatchingCabinet (Registry&);  // made of cabinets from all tables above
void addFilePlayer (Registry&);
void addSoloMicrophones (Registry&);
} // namespace cab

void registerCab (Registry& r)
{
    cab::addSingleCabinets (r);
    cab::addDoubleCabinets (r);
    cab::addQuadCabinets (r);
    cab::addNeutralCabinets (r);
    cab::addBassCabinets (r);
    cab::addMoreBassCabinets (r);
    cab::addVoices (r);
    cab::addMatchingCabinet (r);
    cab::addFilePlayer (r);
    cab::addSoloMicrophones (r);
}
} // namespace mr
