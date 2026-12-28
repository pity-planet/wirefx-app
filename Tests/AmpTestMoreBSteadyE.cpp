// Loud notes through blocks 75 to 77 have to stay steady, see AmpTestMoreB.h.
#include "AmpTestMoreB.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkSteady (14, 17);
    return finish();
}
