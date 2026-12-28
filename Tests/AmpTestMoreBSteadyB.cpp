// Loud notes through blocks 65 to 67 have to stay steady, see AmpTestMoreB.h.
#include "AmpTestMoreB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSteady (4, 7);
    return finish();
}
