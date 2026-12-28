// Blocks 44 to 60 while they clip, against the solver in the time domain, see AmpTestMoreA.h.
#include "AmpTestMoreAData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    moreA::checkDriven (moreA::driven, 0, moreA::kNumBlocks);
    return finish();
}
