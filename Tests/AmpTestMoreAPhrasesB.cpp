// Blocks 53 to 60: a phrase and a note at three levels and three gains, see AmpTestMoreASound.h.
#include "AmpTestMoreASound.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    const moreA::Catalogue catalogue;
    moreA::checkPhrases (catalogue, 9, moreA::kNumBlocks);
    return finish();
}
