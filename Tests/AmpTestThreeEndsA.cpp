// Blocks 86 to 94 at both ends of every control, see AmpTestEnds.h.
#include "AmpTestEnds.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkEnds (mr::amp::tableThree(), 0, 9);
    return finish();
}
