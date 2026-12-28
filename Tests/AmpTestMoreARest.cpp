// Blocks 44 to 60: limits of each stage, output stage on its load line, ripple, and the
// differences to the relatives that the specification names, see AmpTestMoreA.h.
#include "AmpTestData2.h"
#include "AmpTestMoreAData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    moreA::checkTubes (moreA::stages);
    moreA::checkLoadLines (moreA::outputs, part2::outputs);
    moreA::checkRelatives (moreA::relatives);
    return finish();
}
