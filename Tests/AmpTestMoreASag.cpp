// Blocks 44 to 60: folded harmonics, and how the supply gives way, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkFolding (catalogue);
    moreA::checkSag (catalogue);
    return finish();
}
