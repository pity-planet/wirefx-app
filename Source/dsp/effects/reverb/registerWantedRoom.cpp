// Three reverb pedals that were asked for by name: Hall of Fame, M300, Wet. Every one has a file and an engine of its own.
#include "Block.h"

namespace mr::reverb
{
void addGrandFoyer (Registry&);
void addSixLamps (Registry&);
void addStillLake (Registry&);

void addWantedRoom (Registry& r) { addGrandFoyer (r); addSixLamps (r); addStillLake (r); }
} // namespace mr::reverb
