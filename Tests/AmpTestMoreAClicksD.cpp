// Blocks 57 to 60: every control and switch moved in silence and beside a note, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkClicks (catalogue, 13, moreA::kNumBlocks);
    return finish();
}
