// Three echo pedals that were asked for by name: Dispatch Master, the Echorec for the pedalboard, the Flashback. Every one has a file and an engine of its own.
#include "EchoBlock.h"

namespace mr::delay
{
void addFarCall (Registry&);
void addGiltHeads (Registry&);
void addQuickReturn (Registry&);

void addWantedRoom (Registry& r) { addFarCall (r); addGiltHeads (r); addQuickReturn (r); }
} // namespace mr::delay
