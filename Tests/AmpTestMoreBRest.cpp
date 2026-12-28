// Blocks 61 to 77 without signal: stages, switch positions, output stage and supply, see AmpTestMoreB.h.
#include "AmpTestMoreBData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkStages (moreB::stages);
    checkSwitchedRest (moreB::rests);
    checkOutputs (moreB::outputs);
    return finish();
}
