// Six compact pedals of one maker: the two with bucket brigades and the phaser stand here, see also ../delay and ../pitch.
#include "register.h"

namespace mr::modulation
{
void addClearwaterChorus (Registry&);
void addLilacFlanger (Registry&);
void addJuniperPhaser (Registry&);

void addCompacts (Registry& r)
{
    addClearwaterChorus (r);
    addLilacFlanger (r);
    addJuniperPhaser (r);
}
} // namespace mr::modulation
