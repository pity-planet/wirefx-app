#include "register.h"

namespace mr
{
// One function per block, in the order of research/specs/filter.json. A new block
// needs one line here and one below: see Docs/filter-engine.md.
namespace filter
{
void addRingCoreWah (Registry&);
void addCubeCoreWah (Registry&);
void addCupCoreWah (Registry&);
void addBufferedWah (Registry&);
void addBrightTreadle (Registry&);
void addDeepTreadle (Registry&);
void addLowSwingWah (Registry&);
void addLongThrowWah (Registry&);
void addDarkContourWah (Registry&);
void addStraightLineWah (Registry&);
void addBassFocusWah (Registry&);
void addStudioWah (Registry&);
void addResonantPedalFilter (Registry&);
void addLowKeepBassWah (Registry&);
void addExpressionWah (Registry&);
void addLampFilter (Registry&);
void addLadderFollower (Registry&);
void addDiceFilter (Registry&);
void addStepWah (Registry&);
void addMirrorWah (Registry&);
void addBassFilters (Registry&);        // BassFilters.cpp
void addFollowers (Registry&);          // Followers.cpp
void addSwitchyard (Registry&);         // Switchyard.cpp
void addTreadleTrio (Registry&);        // TreadleTrio.cpp
} // namespace filter

void registerFilter (Registry& r)
{
    filter::addRingCoreWah (r);
    filter::addCubeCoreWah (r);
    filter::addCupCoreWah (r);
    filter::addBufferedWah (r);
    filter::addBrightTreadle (r);
    filter::addDeepTreadle (r);
    filter::addLowSwingWah (r);
    filter::addLongThrowWah (r);
    filter::addDarkContourWah (r);
    filter::addStraightLineWah (r);
    filter::addBassFocusWah (r);
    filter::addStudioWah (r);
    filter::addResonantPedalFilter (r);
    filter::addLowKeepBassWah (r);
    filter::addExpressionWah (r);
    filter::addLampFilter (r);
    filter::addLadderFollower (r);
    filter::addDiceFilter (r);
    filter::addStepWah (r);
    filter::addMirrorWah (r);
    registerFilterSweeps (r);
    registerFilterVoicings (r);
    filter::addBassFilters (r);
    filter::addFollowers (r);
    filter::addSwitchyard (r);
    filter::addTreadleTrio (r);
}
} // namespace mr
