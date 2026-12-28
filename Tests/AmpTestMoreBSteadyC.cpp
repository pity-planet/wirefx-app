// Loud notes through blocks 68 to 70 have to stay steady, see AmpTestMoreB.h.
#include "AmpTestMoreB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSteady (7, 10);
    return finish();
}
