// Blocks 44 to 60: distance to the blocks that resemble them, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkDistances (catalogue);
    return finish();
}
