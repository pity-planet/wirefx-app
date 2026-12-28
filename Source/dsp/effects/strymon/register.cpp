#include "register.h"

namespace mr
{
namespace strymon
{
void addTideAndTank (Registry&);
void addTwelveWinds (Registry&);
void addFourWeirs (Registry&);
void addTwoSuns (Registry&);
void addThreeAndRoom (Registry&);
} // namespace strymon

void registerStrymon (Registry& r)
{
    using namespace strymon;
    addTideAndTank (r);
    addTwelveWinds (r);
    addFourWeirs (r);
    addTwoSuns (r);
    addThreeAndRoom (r);
}
} // namespace mr
