// Loud notes through blocks 61 to 64 have to stay steady, see AmpTestMoreB.h.
#include "AmpTestMoreB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSteady (0, 4);
    return finish();
}
