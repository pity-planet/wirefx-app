// Blocks 84 to 89 driven into distortion: clipping of every stage and harmonics.
#include "AmpTestMoreCDrivenB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreC::driven, moreC::kDrivenHz);
    return finish();
}
