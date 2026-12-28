#include "StudioSpaces.h"

namespace mr::reverb
{
void addStudioSpaces (Registry& r)
{
    addStudioEra (r);
    addStudioMassive (r);
    addStudioShimmer (r);
    addSheetMetal (r);
    addStudioRoom (r);
    addStudioFuture (r);
}
} // namespace mr::reverb
