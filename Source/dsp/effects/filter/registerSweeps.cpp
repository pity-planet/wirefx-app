// Resonators, moved and parked filters, circuit and band equalisers: blocks 21 to 39 of
// research/specs/filter.json, in its order.
#include "register.h"

namespace mr
{
namespace filter
{
void addResonatorBank (Registry&);
void addTouchSweep (Registry&);
void addFollowFilter (Registry&);
void addRackFollower (Registry&);
void addBloomFilter (Registry&);
void addCycleSweep (Registry&);
void addPulseFilter (Registry&);
void addSevenOrbits (Registry&);
void addParkedFilter (Registry&);
void addGyratorTen (Registry&);
void addCoilFive (Registry&);
void addBassTone (Registry&);
void addBassGraphicSix (Registry&);
void addOctaveSeven (Registry&);
void addBassGraphicSeven (Registry&);
void addSixStage (Registry&);
void addSlopeCut (Registry&);
void addTwinMid (Registry&);
void addWideGraphicTen (Registry&);
} // namespace filter

void registerFilterSweeps (Registry& r)
{
    filter::addResonatorBank (r);
    filter::addTouchSweep (r);
    filter::addFollowFilter (r);
    filter::addRackFollower (r);
    filter::addBloomFilter (r);
    filter::addCycleSweep (r);
    filter::addPulseFilter (r);
    filter::addSevenOrbits (r);
    filter::addParkedFilter (r);
    filter::addGyratorTen (r);
    filter::addCoilFive (r);
    filter::addBassTone (r);
    filter::addBassGraphicSix (r);
    filter::addOctaveSeven (r);
    filter::addBassGraphicSeven (r);
    filter::addSixStage (r);
    filter::addSlopeCut (r);
    filter::addTwinMid (r);
    filter::addWideGraphicTen (r);
}
} // namespace mr
