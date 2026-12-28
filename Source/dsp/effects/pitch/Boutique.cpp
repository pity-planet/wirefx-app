#include "Boutique.h"

namespace mr::pitch
{
void addBoutique (Registry& r)
{
    addNightOperator (r);
    addCandySpiral (r);
    addThreeLadders (r);
    addLiftedDampers (r);
    addCourtStrings (r);
}
} // namespace mr::pitch
