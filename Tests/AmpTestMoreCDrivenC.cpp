// Blocks 90 to 94 driven into distortion: clipping of every stage and harmonics.
#include "AmpTestMoreCDrivenC.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkDriven (moreC::driven, moreC::kDrivenHz);
    return finish();
}
