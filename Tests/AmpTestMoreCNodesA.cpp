// Blocks 78 to 83: small-signal gain to every node, and with every control at both ends.
#include "AmpTestMoreCData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkNodes (moreC::runs, moreC::gains, moreC::kHz, 0, 6);
    return finish();
}
