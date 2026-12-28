// Blocks 44 to 50: gain to every node with every switch and control turned, see AmpTestMoreA.h.
#include "AmpTestMoreAData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    moreA::checkNodes (moreA::runs, moreA::gains, moreA::kHz, 0, 7);
    return finish();
}
