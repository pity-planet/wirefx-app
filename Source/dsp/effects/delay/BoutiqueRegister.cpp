// The boutique echoes. Every one has an engine of its own in its own file.
#include "../../core/Effect.h"

namespace mr
{
namespace delay
{
void addMagneticQuartet (Registry&);
void addArpeggioBucket (Registry&);
void addTwelveWayLoop (Registry&);
void addEchoExpanse (Registry&);
void addMurkBucket (Registry&);
void addHotReel (Registry&);
void addFuzzTide (Registry&);
void addCrumbleChip (Registry&);
void addTwinGrains (Registry&);
void addBackwardRoom (Registry&);
void addWarmHall (Registry&);
} // namespace delay

void addBoutiqueDelays (Registry& r)
{
    delay::addMagneticQuartet (r);
    delay::addArpeggioBucket (r);
    delay::addTwelveWayLoop (r);
    delay::addEchoExpanse (r);
    delay::addMurkBucket (r);
    delay::addHotReel (r);
    delay::addFuzzTide (r);
    delay::addCrumbleChip (r);
    delay::addTwinGrains (r);
    delay::addBackwardRoom (r);
    delay::addWarmHall (r);
}
} // namespace mr
