#include "register.h"

#include "Model.h"
#include "Path.h"
#include "LaneAmp.h"
#include "TwoCone.h"
#include "TwoTen.h"
#include "RedIron.h"

namespace mr
{
// In the order of research/specs/amp.json.
void registerAmp (Registry& registry)
{
    amp::addBlocks (registry, amp::tableOne());
    amp::addBlocks (registry, amp::tableTwo());
    amp::addBlocks (registry, amp::tableThree());
    amp::path::addPathBlocks (registry);
    amp::lane::registerLanes (registry);
    amp::cone::registerTwoCone (registry);
    amp::ten::registerTwoTen (registry);
    amp::iron::registerRedIron (registry);
}
} // namespace mr
