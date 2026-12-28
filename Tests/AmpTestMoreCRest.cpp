// Blocks 78 to 94 without signal or with little: slopes and limits of every stage, the output
// stage on its load line, ripple, and the differences to their relatives. See AmpTestMoreC.h.
#include "AmpTestMoreCData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkStages (moreC::stages);
    checkOutputs (moreC::clips);
    checkRipple (moreC::clips);
    checkRelatives (moreC::relatives);
    return finish();
}
