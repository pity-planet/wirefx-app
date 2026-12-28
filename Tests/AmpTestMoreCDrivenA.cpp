// Blocks 78 to 83 driven into distortion: clipping of every stage and harmonics.
#include "AmpTestMoreCDrivenA.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreC::driven, moreC::kDrivenHz);
    return finish();
}
