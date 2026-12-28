// Four devices that are gain first of all: a small amplifier in a box, a British one, the way into a tape echo, a console channel. Kit/evidence/33-f06-gain.md.
#include "../../core/Effect.h"

namespace mr::drive
{
void addLevanterPreamp (Registry&);
void addGorseDrive (Registry&);
void addIronstoneChannel (Registry&);

void addGain06 (Registry& r)
{
    addLevanterPreamp (r);
    addGorseDrive (r);
    addIronstoneChannel (r);
}
} // namespace mr::drive
