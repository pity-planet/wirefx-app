// Blocks 44 to 49: every control and switch moved in silence and beside a note, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkClicks (catalogue, 0, 6);
    return finish();
}
