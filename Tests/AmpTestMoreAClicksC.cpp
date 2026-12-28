// Blocks 54 to 56: every control and switch moved in silence and beside a note, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkClicks (catalogue, 10, 13);
    return finish();
}
