// Blocks 84 to 89: small-signal gain to every node, and with every control at both ends.
#include "AmpTestMoreCData.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkNodes (moreC::runs, moreC::gains, moreC::kHz, 6, 12);
    return finish();
}
