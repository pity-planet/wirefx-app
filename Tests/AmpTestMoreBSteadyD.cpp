// Loud notes through blocks 71 to 74 have to stay steady, see AmpTestMoreB.h.
#include "AmpTestMoreB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSteady (10, 14);
    return finish();
}
