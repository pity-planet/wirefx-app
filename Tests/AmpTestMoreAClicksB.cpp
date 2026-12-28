// Blocks 50 to 53: every control and switch moved in silence and beside a note, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkClicks (catalogue, 6, 10);
    return finish();
}
