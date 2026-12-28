// More drives and distortions of the maker of registerWamplerA.cpp. Kit/evidence/33-b01-wampler-c.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addTopsailDrive (Registry&);
void addFireboxDistortion (Registry&);
void addWindlassDistortion (Registry&);

void addWamplerC (Registry& r)
{
    addTopsailDrive (r);
    addFireboxDistortion (r);
    addWindlassDistortion (r);
}
} // namespace mr::drive
