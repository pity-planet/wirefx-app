// Two reverbs of one maker, each with a file and an engine of its own: the R1 and the Descent. Kit/evidence/33-f09-walrus.md.
#include "Block.h"

namespace mr::reverb
{
void addTidalRooms (Registry&);
void addTwentyCorners (Registry&);

void addWalrus (Registry& r) { addTidalRooms (r); addTwentyCorners (r); }
} // namespace mr::reverb
