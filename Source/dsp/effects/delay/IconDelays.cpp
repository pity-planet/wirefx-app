// Echoes that everybody asks for by name. Every one has an engine of its own in its own file.
#include "../../core/Effect.h"

namespace mr
{
namespace delay
{
void addSixteenWays (Registry&);
void addButtonLoop (Registry&);
void addSixChains (Registry&);
void addRoseBucket (Registry&);
void addEightBuckets (Registry&);
void addWalnutBucket (Registry&);
void addElasticBucket (Registry&);
void addSmearedRepeats (Registry&);
void addSweptClock (Registry&);
void addEightModes (Registry&);
void addTenDials (Registry&);
void addTwoEngines (Registry&);
} // namespace delay

void addIconDelays (Registry& r)
{
    delay::addSixteenWays (r);
    delay::addButtonLoop (r);
    delay::addSixChains (r);
    delay::addRoseBucket (r);
    delay::addEightBuckets (r);
    delay::addWalnutBucket (r);
    delay::addElasticBucket (r);
    delay::addSmearedRepeats (r);
    delay::addSweptClock (r);
    delay::addEightModes (r);
    delay::addTenDials (r);
    delay::addTwoEngines (r);
}
} // namespace mr
