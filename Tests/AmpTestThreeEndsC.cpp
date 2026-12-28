// Blocks 103 to 110 at both ends of every control, see AmpTestEnds.h.
#include "AmpTestEnds.h"

int main()
{
    using namespace amptest;
    FlushDenormals quiet;
    checkEnds (mr::amp::tableThree(), 17, 25);
    return finish();
}
