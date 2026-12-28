#include "register.h"

#include "UtilityDsp.h"

namespace mr
{
namespace utility
{
void addLevelTrim (Registry&);
void addTreadleLevel (Registry&);
void addPlacement (Registry&);
void addStereoDesk (Registry&);
void addFieldWidener (Registry&);
void addPathAlign (Registry&);
void addTouchLane (Registry&);
void addHeldFrame (Registry&);
void addRayDive (Registry&);
void addVowelTreadle (Registry&);
void addExitEq (Registry&);
void addSliceCarousel (Registry&);
} // namespace utility

void registerUtility (Registry& r)
{
    utility::addLevelTrim (r);
    utility::addTreadleLevel (r);
    utility::addPlacement (r);
    utility::addStereoDesk (r);
    utility::addFieldWidener (r);
    utility::addPathAlign (r);
    utility::addTouchLane (r);
    utility::addHeldFrame (r);
    utility::addRayDive (r);
    utility::addVowelTreadle (r);
    utility::addExitEq (r);
    utility::addSliceCarousel (r);
}
} // namespace mr
